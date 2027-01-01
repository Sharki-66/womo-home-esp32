/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#include "womo_sensorboard.h"
#include "espnow/womo_espnow.h"
#include "womo_config.h"
#include "womo_cfg_sync.h"
#include "nvs.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_heap_caps.h"
#include "cJSON.h"
#include <string.h>
#include <inttypes.h>
#include <strings.h>
#include <stdlib.h>
#include <math.h>
#include <sys/time.h>
#include "network/womo_wifi.h"
#include "esp_wifi.h"
#include "time/womo_time.h"
#include "hardware/buzzer.h"

static const char *TAG = "sensorboard";

#define SB_LINE_MAX      4096

#define SB_HEARTBEAT_INTERVAL_MS   WOMO_SENSOR_HEARTBEAT_INTERVAL_MS
#define SB_COMMAND_TIMEOUT_MS         WOMO_SENSOR_COMMAND_TIMEOUT_MS

// State
static bool s_initialized = false;
static womo_sensor_data_t s_latest_data = {0};
static SemaphoreHandle_t s_data_mutex = NULL;
static womo_sensorboard_data_cb_t s_data_callback = NULL;
static void *s_callback_user_data = NULL;
static womo_sensorboard_event_cb_t s_event_callback = NULL;
static void *s_event_user_data = NULL;
static womo_ruuvi_scan_cb_t s_ruuvi_scan_callback = NULL;
static void *s_ruuvi_scan_user_data = NULL;
static womo_gasbee_scan_cb_t s_gasbee_scan_callback = NULL;
static void *s_gasbee_scan_user_data = NULL;
static womo_gasbee_cal_result_cb_t s_gasbee_cal_callback = NULL;
static void *s_gasbee_cal_user_data = NULL;
static TaskHandle_t s_heartbeat_task = NULL;

typedef struct {
    bool in_use;
    bool warned;
    uint32_t seq;
    char label[32];
    int64_t sent_us;
} sb_pending_cmd_t;

static sb_pending_cmd_t s_pending_cmds[WOMO_SENSOR_MAX_PENDING_CMDS] = {0};
static portMUX_TYPE s_pending_cmd_lock = portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE s_seq_lock = portMUX_INITIALIZER_UNLOCKED;
static uint32_t s_tx_seq_counter = 1;
static uint32_t s_last_rx_seq = 0;
static volatile bool s_eco_requested = false;   // hb-Feld "eco": Hintergrundlicht aus → Sensorboard spart
static volatile bool s_eco_blocked   = false;   // Firmware-Update: Sensorboard bleibt im Normalbetrieb
static uint32_t s_last_ack_seq = 0;
static int64_t s_last_ack_time_us = 0;
static int64_t s_last_heartbeat_tx_us = 0;

// Warten auf das ACK von wifi_config (womo_sensorboard_send_wifi_credentials_wait)
static bool s_wifi_cfg_waiting = false;
static int  s_wifi_cfg_ack     = 0;   // 0 = keins, 1 = ok, -1 = Fehler

static void sb_emit_event(womo_sensorboard_event_t event)
{
    if (s_event_callback) {
        s_event_callback(event, s_event_user_data);
    }
}

// Forward declarations
static void espnow_frame_received_cb(const char *json_str);
static void sb_heartbeat_task(void *arg);
static void parse_json_packet(const char *json_str, size_t raw_line_len, bool truncated_before_parse);
static esp_err_t sb_send_simple_command(const char *cmd);
static uint32_t sb_next_seq(void);
static esp_err_t sb_send_frame(cJSON *root, const char *pending_cmd);
static esp_err_t sb_send_ack(uint32_t rx_seq, bool ok, const char *cmd, const char *err_msg);
static void sb_handle_ack_packet(const cJSON *root);
static void sb_record_rx_seq(uint32_t seq);
static void sb_add_pending(uint32_t seq, const char *label);
static void sb_remove_pending(uint32_t seq);
static void sb_resolve_pending(uint32_t seq, bool success, const char *label_from_packet, const char *err_text);
static void sb_check_command_timeouts(void);
static esp_err_t sb_send_heartbeat(void);

static uint32_t sb_next_seq(void)
{
    uint32_t seq = 0;
    taskENTER_CRITICAL(&s_seq_lock);
    seq = s_tx_seq_counter++;
    if (s_tx_seq_counter == 0) {
        s_tx_seq_counter = 1;
    }
    taskEXIT_CRITICAL(&s_seq_lock);
    if (seq == 0) {
        return sb_next_seq();
    }
    return seq;
}

static void sb_record_rx_seq(uint32_t seq)
{
    if (seq == 0) {
        return;
    }
    taskENTER_CRITICAL(&s_seq_lock);
    s_last_rx_seq = seq;
    taskEXIT_CRITICAL(&s_seq_lock);
}

static void sb_add_pending(uint32_t seq, const char *label)
{
    if (!seq || !label || label[0] == '\0') {
        return;
    }

    sb_pending_cmd_t entry = {
        .in_use = true,
        .warned = false,
        .seq = seq,
        .sent_us = esp_timer_get_time(),
    };
    strncpy(entry.label, label, sizeof(entry.label) - 1);
    entry.label[sizeof(entry.label) - 1] = '\0';

    bool stored = false;
    taskENTER_CRITICAL(&s_pending_cmd_lock);
    for (size_t i = 0; i < WOMO_SENSOR_MAX_PENDING_CMDS; ++i) {
        if (s_pending_cmds[i].in_use && strncmp(s_pending_cmds[i].label, label, sizeof(s_pending_cmds[i].label)) == 0) {
            /* Bereits ausstehend: seq + Zeitstempel aktualisieren, damit das ACK
             * der erneut gesendeten Nachricht den Eintrag korrekt auflöst. */
            s_pending_cmds[i].seq     = seq;
            s_pending_cmds[i].sent_us = entry.sent_us;
            s_pending_cmds[i].warned  = false;
            stored = true;
            break;
        }
        if (!s_pending_cmds[i].in_use && !stored) {
            s_pending_cmds[i] = entry;
            stored = true;
        }
    }
    taskEXIT_CRITICAL(&s_pending_cmd_lock);

    if (!stored) {
        ESP_LOGW(TAG, "Pending command buffer full, dropping tracking for %s (seq=%lu)",
                 label, (unsigned long)seq);
    }
}

static void sb_remove_pending(uint32_t seq)
{
    if (!seq) return;
    taskENTER_CRITICAL(&s_pending_cmd_lock);
    for (size_t i = 0; i < WOMO_SENSOR_MAX_PENDING_CMDS; ++i) {
        if (s_pending_cmds[i].in_use && s_pending_cmds[i].seq == seq) {
            s_pending_cmds[i].in_use = false;
            break;
        }
    }
    taskEXIT_CRITICAL(&s_pending_cmd_lock);
}

static void sb_resolve_pending(uint32_t seq,
                                  bool success,
                                  const char *label_from_packet,
                                  const char *err_text)
{
    if (seq == 0) {
        return;
    }

    sb_pending_cmd_t resolved = {0};
    bool found = false;

    taskENTER_CRITICAL(&s_pending_cmd_lock);
    for (size_t i = 0; i < WOMO_SENSOR_MAX_PENDING_CMDS; ++i) {
        if (s_pending_cmds[i].in_use && s_pending_cmds[i].seq == seq) {
            resolved = s_pending_cmds[i];
            s_pending_cmds[i].in_use = false;
            s_pending_cmds[i].warned = false;
            found = true;
            break;
        }
    }
    taskEXIT_CRITICAL(&s_pending_cmd_lock);

    const char *label = label_from_packet;
    if ((!label || label[0] == '\0') && resolved.label[0] != '\0') {
        label = resolved.label;
    }
    if (!label || label[0] == '\0') {
        label = "unknown";
    }

    if (strcmp(label, "wifi_config") == 0) {
        taskENTER_CRITICAL(&s_pending_cmd_lock);
        if (s_wifi_cfg_waiting) {
            s_wifi_cfg_ack = success ? 1 : -1;
        }
        taskEXIT_CRITICAL(&s_pending_cmd_lock);
    }

    if (found) {
        ESP_LOGI(TAG,
                 "Sensor ACK für %s (seq=%lu) status=%s",
                 label,
                 (unsigned long)seq,
                 success ? "ok" : "err");
    } else {
        ESP_LOGW(TAG,
                 "Unexpected Sensor ACK für seq=%lu (label=%s)",
                 (unsigned long)seq,
                 label);
    }

    if (!success && err_text && err_text[0] != '\0') {
        ESP_LOGW(TAG, "Sensor ACK error: %s", err_text);
    }
}

static void sb_check_command_timeouts(void)
{
    typedef struct {
        uint32_t seq;
        char label[32];
        int64_t age_us;
    } timeout_log_t;

    timeout_log_t expired[WOMO_SENSOR_MAX_PENDING_CMDS];
    size_t expired_count = 0;
    const int64_t now_us = esp_timer_get_time();
    const int64_t timeout_us = (int64_t)SB_COMMAND_TIMEOUT_MS * 1000;

    taskENTER_CRITICAL(&s_pending_cmd_lock);
    for (size_t i = 0; i < WOMO_SENSOR_MAX_PENDING_CMDS; ++i) {
        if (!s_pending_cmds[i].in_use || s_pending_cmds[i].warned) {
            continue;
        }
        int64_t age_us = now_us - s_pending_cmds[i].sent_us;
        if (age_us >= timeout_us) {
            s_pending_cmds[i].in_use = false;   /* Slot freigeben, nicht nur warnen */
            s_pending_cmds[i].warned = false;
            if (expired_count < WOMO_SENSOR_MAX_PENDING_CMDS) {
                expired[expired_count].seq = s_pending_cmds[i].seq;
                expired[expired_count].age_us = age_us;
                strncpy(expired[expired_count].label,
                        s_pending_cmds[i].label,
                        sizeof(expired[expired_count].label) - 1);
                expired[expired_count].label[sizeof(expired[expired_count].label) - 1] = '\0';
                expired_count++;
            }
        }
    }
    taskEXIT_CRITICAL(&s_pending_cmd_lock);

    for (size_t i = 0; i < expired_count; ++i) {
        double age_ms = (double)expired[i].age_us / 1000.0;
        ESP_LOGW(TAG,
                 "Sensor-Kommando %s (seq=%lu) waiting for ACK for %.0f ms",
                 expired[i].label[0] ? expired[i].label : "unknown",
                 (unsigned long)expired[i].seq,
                 age_ms);
    }
}

static esp_err_t sb_send_frame(cJSON *root, const char *pending_cmd)
{
    if (!root) return ESP_ERR_INVALID_ARG;

    uint32_t seq = sb_next_seq();
    cJSON_AddNumberToObject(root, "seq", (double)seq);
    if (!cJSON_GetObjectItemCaseSensitive(root, "need_ack")) {
        cJSON_AddBoolToObject(root, "need_ack", (pending_cmd && pending_cmd[0] != '\0'));
    }

    char *json_str = cJSON_PrintUnformatted(root);
    if (!json_str) return ESP_ERR_NO_MEM;

    size_t len = strlen(json_str);

    if (pending_cmd && pending_cmd[0] != '\0') {
        sb_add_pending(seq, pending_cmd);
    }

    esp_err_t err = womo_espnow_send(json_str, len);
    cJSON_free(json_str);

    if (err != ESP_OK && pending_cmd && pending_cmd[0] != '\0') {
        /* Senden fehlgeschlagen → Pending-Slot wieder freigeben */
        sb_remove_pending(seq);
    }
    return err;
}

static esp_err_t sb_send_ack(uint32_t rx_seq, bool ok, const char *cmd, const char *err_msg)
{
    if (rx_seq == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    cJSON *root = cJSON_CreateObject();
    if (!root) {
        return ESP_ERR_NO_MEM;
    }

    cJSON_AddStringToObject(root, "type", "ack");
    cJSON_AddNumberToObject(root, "ack_seq", (double)rx_seq);
    cJSON_AddStringToObject(root, "status", ok ? "ok" : "err");
    cJSON_AddBoolToObject(root, "need_ack", false);
    if (cmd && cmd[0] != '\0') {
        cJSON_AddStringToObject(root, "cmd", cmd);
    }
    if (!ok && err_msg && err_msg[0] != '\0') {
        cJSON_AddStringToObject(root, "err", err_msg);
    }

    esp_err_t err = sb_send_frame(root, NULL);
    cJSON_Delete(root);
    return err;
}

static esp_err_t sb_send_heartbeat(void)
{
    cJSON *hb = cJSON_CreateObject();
    if (!hb) return ESP_ERR_NO_MEM;

    cJSON_AddStringToObject(hb, "type", "hb");
    cJSON_AddBoolToObject(hb, "need_ack", false);
    cJSON_AddBoolToObject(hb, "eco", s_eco_requested && !s_eco_blocked);
    cJSON_AddNumberToObject(hb, "uptime", (double)esp_timer_get_time() / 1000000.0);
    if (s_last_rx_seq != 0) {
        cJSON_AddNumberToObject(hb, "rx_seq", (double)s_last_rx_seq);
    }
    /* Netz + Funkkanal des Displays: Das Sensorboard folgt dem Display (gleicher
     * Kanal für ESP-NOW, gleiches Netz). ssid "" = Display ohne WLAN. */
    {
        uint8_t ch = 0;
        wifi_second_chan_t second;
        if (esp_wifi_get_channel(&ch, &second) == ESP_OK && ch != 0) {
            cJSON_AddNumberToObject(hb, "ch", ch);
        }
        char ssid[33] = "";
        if (womo_wifi_is_connected()) {
            womo_wifi_get_ssid(ssid, sizeof(ssid));
        }
        cJSON_AddStringToObject(hb, "ssid", ssid);
    }

    esp_err_t err = sb_send_frame(hb, NULL);
    if (err == ESP_OK) {
        s_last_heartbeat_tx_us = esp_timer_get_time();
    }
    cJSON_Delete(hb);
    return err;
}

static void sb_heartbeat_task(void *arg)
{
    (void)arg;
    while (true) {
        if (s_initialized) {
            esp_err_t hb_err = sb_send_heartbeat();
            if (hb_err != ESP_OK) {
                ESP_LOGW(TAG, "Heartbeat send failed: %s", esp_err_to_name(hb_err));
            }
            sb_check_command_timeouts();
        }
        vTaskDelay(pdMS_TO_TICKS(SB_HEARTBEAT_INTERVAL_MS));
    }
}

static void sb_handle_ack_packet(const cJSON *root)
{
    if (!root) {
        return;
    }

    const cJSON *ack_val = cJSON_GetObjectItem(root, "ack_seq");
    if (!cJSON_IsNumber(ack_val)) {
        ack_val = cJSON_GetObjectItem(root, "ack");   /* Fallback */
    }
    if (!cJSON_IsNumber(ack_val)) {
        ESP_LOGW(TAG, "ACK packet missing numeric ack_seq/ack");
        return;
    }

    uint32_t ack_seq = (uint32_t)ack_val->valuedouble;
    const cJSON *status = cJSON_GetObjectItem(root, "status");
    const char *status_str = (cJSON_IsString(status) && status->valuestring)
                                 ? status->valuestring
                                 : "ok";
    bool success = (strcmp(status_str, "ok") == 0);
    const cJSON *cmd = cJSON_GetObjectItem(root, "cmd");
    const char *cmd_str = (cJSON_IsString(cmd) && cmd->valuestring)
                              ? cmd->valuestring
                              : NULL;
    const cJSON *err = cJSON_GetObjectItem(root, "err");
    const char *err_str = (cJSON_IsString(err) && err->valuestring)
                              ? err->valuestring
                              : NULL;

    sb_resolve_pending(ack_seq, success, cmd_str, err_str);

    taskENTER_CRITICAL(&s_seq_lock);
    s_last_ack_seq = ack_seq;
    s_last_ack_time_us = esp_timer_get_time();
    taskEXIT_CRITICAL(&s_seq_lock);
}

static esp_err_t sb_send_simple_command(const char *cmd)
{
    if (!cmd) {
        return ESP_ERR_INVALID_ARG;
    }

    cJSON *root = cJSON_CreateObject();
    if (!root) {
        return ESP_ERR_NO_MEM;
    }

    cJSON_AddStringToObject(root, "cmd", cmd);
    esp_err_t err = sb_send_frame(root, cmd);
    cJSON_Delete(root);
    return err;
}

// ── Scan-Listen zusammensetzen ──────────────────────────────────────────
// Das Sensorboard sendet ruuvi_scan / gasbee_scan als einen Frame pro Gerät
// (sid = Scan-Nummer, idx, cnt; cnt 0 = nichts gefunden). Ausgeliefert wird, sobald
// alle cnt Einträge da sind, spätestens SCAN_ASM_TIMEOUT_US nach dem letzten Frame
// mit dem, was angekommen ist.
#define SCAN_ASM_TIMEOUT_US (1000 * 1000)

typedef struct {
    int64_t            sid;    // -1 = keine Sammlung
    uint8_t            cnt;
    uint16_t           have;   // Bitmaske der empfangenen idx
    bool               done;   // bereits ausgeliefert
    esp_timer_handle_t timer;
} scan_asm_t;

static portMUX_TYPE s_scan_asm_lock = portMUX_INITIALIZER_UNLOCKED;
static scan_asm_t s_ruuvi_asm  = { .sid = -1 };
static scan_asm_t s_gasbee_asm = { .sid = -1 };
static womo_ruuvi_scan_entry_t  s_ruuvi_asm_entries[WOMO_RUUVI_SCAN_MAX_TAGS];
static womo_gasbee_scan_entry_t s_gasbee_asm_entries[WOMO_GASBEE_SCAN_MAX_TAGS];

// Eintrag ablegen (entry = NULL bei cnt 0). Gibt true zurück, wenn die Liste jetzt vollständig ist.
static bool scan_asm_store(scan_asm_t *a, void *entries, size_t entry_size, size_t max_entries,
                           int64_t sid, int idx, int cnt, const void *entry)
{
    if (cnt < 0) cnt = 0;
    if ((size_t)cnt > max_entries) cnt = (int)max_entries;

    taskENTER_CRITICAL(&s_scan_asm_lock);
    if (sid != a->sid) {
        a->sid  = sid;
        a->cnt  = (uint8_t)cnt;
        a->have = 0;
        a->done = false;
    }
    if (!a->done && entry && idx >= 0 && idx < a->cnt) {
        memcpy((uint8_t *)entries + (size_t)idx * entry_size, entry, entry_size);
        a->have |= (uint16_t)(1u << idx);
    }
    bool complete = !a->done && a->have == (uint16_t)((1u << a->cnt) - 1u);
    taskEXIT_CRITICAL(&s_scan_asm_lock);
    return complete;
}

// Empfangene Einträge in idx-Reihenfolge nach out kopieren und Sammlung abschließen.
// false = nichts zu liefern (schon ausgeliefert oder keine Sammlung).
static bool scan_asm_take(scan_asm_t *a, const void *entries, size_t entry_size,
                          void *out, size_t *count)
{
    bool ok = false;
    size_t n = 0;
    taskENTER_CRITICAL(&s_scan_asm_lock);
    if (a->sid >= 0 && !a->done) {
        for (uint8_t i = 0; i < a->cnt; i++) {
            if (a->have & (1u << i)) {
                memcpy((uint8_t *)out + n * entry_size, (const uint8_t *)entries + i * entry_size, entry_size);
                n++;
            }
        }
        a->done = true;
        ok = true;
    }
    taskEXIT_CRITICAL(&s_scan_asm_lock);
    *count = n;
    return ok;
}

static void ruuvi_scan_deliver(void)
{
    womo_ruuvi_scan_entry_t out[WOMO_RUUVI_SCAN_MAX_TAGS];
    size_t n = 0;
    if (scan_asm_take(&s_ruuvi_asm, s_ruuvi_asm_entries, sizeof(out[0]), out, &n) && s_ruuvi_scan_callback) {
        s_ruuvi_scan_callback(out, n, s_ruuvi_scan_user_data);
    }
}

static void gasbee_scan_deliver(void)
{
    womo_gasbee_scan_entry_t out[WOMO_GASBEE_SCAN_MAX_TAGS];
    size_t n = 0;
    if (scan_asm_take(&s_gasbee_asm, s_gasbee_asm_entries, sizeof(out[0]), out, &n) && s_gasbee_scan_callback) {
        s_gasbee_scan_callback(out, n, s_gasbee_scan_user_data);
    }
}

static void ruuvi_scan_timer_cb(void *arg)  { (void)arg; ruuvi_scan_deliver(); }
static void gasbee_scan_timer_cb(void *arg) { (void)arg; gasbee_scan_deliver(); }

// Nach dem Ablegen: vollständig → sofort ausliefern, sonst Timeout neu starten
static void scan_asm_after_store(scan_asm_t *a, bool complete, void (*deliver)(void))
{
    if (a->timer) esp_timer_stop(a->timer);   // ESP_ERR_INVALID_STATE, wenn nicht aktiv – egal
    if (complete) {
        deliver();
    } else if (a->timer) {
        esp_timer_start_once(a->timer, SCAN_ASM_TIMEOUT_US);
    }
}

static esp_err_t scan_asm_init(void)
{
    const esp_timer_create_args_t ruuvi_args  = { .callback = ruuvi_scan_timer_cb,  .name = "ruuvi_scan_asm" };
    const esp_timer_create_args_t gasbee_args = { .callback = gasbee_scan_timer_cb, .name = "gasbee_scan_asm" };
    esp_err_t err = esp_timer_create(&ruuvi_args, &s_ruuvi_asm.timer);
    if (err == ESP_OK) err = esp_timer_create(&gasbee_args, &s_gasbee_asm.timer);
    return err;
}

esp_err_t womo_sensorboard_init(void)
{
    if (s_initialized) {
        return ESP_OK;
    }

    s_data_mutex = xSemaphoreCreateMutex();
    if (!s_data_mutex) {
        ESP_LOGE(TAG, "Failed to create data mutex");
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = womo_espnow_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "womo_espnow_init: %s", esp_err_to_name(err));
        vSemaphoreDelete(s_data_mutex);
        s_data_mutex = NULL;
        return err;
    }
    womo_espnow_set_recv_cb(espnow_frame_received_cb);

    err = scan_asm_init();
    if (err != ESP_OK) {
        // Ohne Timer werden nur vollständige Scan-Listen ausgeliefert
        ESP_LOGW(TAG, "Scan-Timer: %s", esp_err_to_name(err));
    }

    s_initialized = true;
    if (!s_heartbeat_task) {
        BaseType_t hb_created = xTaskCreateWithCaps(sb_heartbeat_task,
                                                    "espnow_hb", 4096, NULL, 4,
                                                    &s_heartbeat_task,
                                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (hb_created != pdPASS) {
            ESP_LOGW(TAG, "Failed to create heartbeat task");
        }
    }
    ESP_LOGI(TAG, "ESP-NOW Display Transport initialisiert");
    return ESP_OK;
}

void womo_sensorboard_set_data_callback(womo_sensorboard_data_cb_t callback, void *user_data)
{
    s_data_callback = callback;
    s_callback_user_data = user_data;
}

void womo_sensorboard_set_event_callback(womo_sensorboard_event_cb_t callback, void *user_data)
{
    s_event_callback = callback;
    s_event_user_data = user_data;
}

void womo_sensorboard_set_ruuvi_scan_callback(womo_ruuvi_scan_cb_t callback, void *user_data)
{
    s_ruuvi_scan_callback = callback;
    s_ruuvi_scan_user_data = user_data;
}

void womo_sensorboard_set_gasbee_scan_callback(womo_gasbee_scan_cb_t callback, void *user_data)
{
    s_gasbee_scan_callback = callback;
    s_gasbee_scan_user_data = user_data;
}

void womo_sensorboard_set_gasbee_cal_result_callback(womo_gasbee_cal_result_cb_t callback, void *user_data)
{
    s_gasbee_cal_callback = callback;
    s_gasbee_cal_user_data = user_data;
}

bool womo_sensorboard_get_latest_data(womo_sensor_data_t *data)
{
    if (!data || !s_initialized) {
        return false;
    }
    
    if (xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        memcpy(data, &s_latest_data, sizeof(womo_sensor_data_t));
        xSemaphoreGive(s_data_mutex);
        return true;
    }
    
    return false;
}

esp_err_t womo_sensorboard_send_tare_a(void)
{
    esp_err_t err = sb_send_simple_command("tare_a");
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Sent tare_a command");
    }
    return err;
}

esp_err_t womo_sensorboard_send_tare_b(void)
{
    esp_err_t err = sb_send_simple_command("tare_b");
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Sent tare_b command");
    }
    return err;
}


esp_err_t womo_sensorboard_send_wifi_control(bool enable, const char *ssid, const char *password)
{
    if (enable) {
        bool have_ssid = (ssid && ssid[0] != '\0');
        if (have_ssid) {
            cJSON *root = cJSON_CreateObject();
            if (!root) {
                return ESP_ERR_NO_MEM;
            }

            cJSON_AddStringToObject(root, "cmd", "wifi_set_credentials");
            cJSON_AddStringToObject(root, "ssid", ssid);
            cJSON_AddStringToObject(root, "password", password ? password : "");

            esp_err_t cred_err = sb_send_frame(root, "wifi_set_credentials");
            cJSON_Delete(root);
            if (cred_err != ESP_OK) {
                ESP_LOGW(TAG, "Failed to send WiFi credentials: %s", esp_err_to_name(cred_err));
                return cred_err;
            }
            ESP_LOGI(TAG, "WiFi credentials sent for SSID '%s'", ssid);
        } else {
            ESP_LOGW(TAG, "WiFi enable requested without SSID - skipping credential update");
        }

        esp_err_t enable_err = sb_send_simple_command("wifi_enable_sta");
        if (enable_err == ESP_OK) {
            ESP_LOGI(TAG, "Sent wifi_enable_sta command");
        } else {
            ESP_LOGW(TAG, "wifi_enable_sta command failed: %s", esp_err_to_name(enable_err));
        }
        return enable_err;
    }

    esp_err_t disable_err = sb_send_simple_command("wifi_disable_sta");
    if (disable_err == ESP_OK) {
        ESP_LOGI(TAG, "Sent wifi_disable_sta command");
    } else {
        ESP_LOGW(TAG, "wifi_disable_sta command failed: %s", esp_err_to_name(disable_err));
    }
    return disable_err;
}

esp_err_t womo_sensorboard_send_wifi_credentials(const char *ssid, const char *pass)
{
    if (!ssid || ssid[0] == '\0') {
        ESP_LOGW(TAG, "wifi_credentials: kein SSID angegeben");
        return ESP_ERR_INVALID_ARG;
    }

    cJSON *root = cJSON_CreateObject();
    if (!root) return ESP_ERR_NO_MEM;

    cJSON_AddStringToObject(root, "cmd", "wifi_config");
    cJSON_AddStringToObject(root, "ssid", ssid);
    cJSON_AddStringToObject(root, "pass", pass ? pass : "");

    esp_err_t err = sb_send_frame(root, "wifi_config");
    cJSON_Delete(root);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "WiFi-Credentials an Sensor gesendet: SSID='%s'", ssid);
    } else {
        ESP_LOGW(TAG, "WiFi-Credentials senden fehlgeschlagen: %s", esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_sensorboard_send_wifi_credentials_wait(const char *ssid, const char *pass, int attempts)
{
    if (!ssid || ssid[0] == '\0') return ESP_ERR_INVALID_ARG;

    taskENTER_CRITICAL(&s_pending_cmd_lock);
    s_wifi_cfg_ack     = 0;
    s_wifi_cfg_waiting = true;
    taskEXIT_CRITICAL(&s_pending_cmd_lock);

    int ack = 0;
    for (int i = 0; i < attempts && ack == 0; i++) {
        if (i > 0) {
            ESP_LOGW(TAG, "wifi_config ohne ACK, Versuch %d/%d", i + 1, attempts);
        }
        womo_sensorboard_send_wifi_credentials(ssid, pass);
        for (int t = 0; t < SB_COMMAND_TIMEOUT_MS / 50 && ack == 0; t++) {
            vTaskDelay(pdMS_TO_TICKS(50));
            taskENTER_CRITICAL(&s_pending_cmd_lock);
            ack = s_wifi_cfg_ack;
            taskEXIT_CRITICAL(&s_pending_cmd_lock);
        }
    }

    taskENTER_CRITICAL(&s_pending_cmd_lock);
    s_wifi_cfg_waiting = false;
    taskEXIT_CRITICAL(&s_pending_cmd_lock);

    if (ack == 1) return ESP_OK;
    if (ack < 0)  return ESP_FAIL;
    ESP_LOGW(TAG, "wifi_config: kein ACK nach %d Versuchen", attempts);
    return ESP_ERR_TIMEOUT;
}


esp_err_t womo_sensorboard_send_ruuvi_config(const char *indoor_mac, const char *outdoor_mac)
{
    cJSON *root = cJSON_CreateObject();
    if (!root) return ESP_ERR_NO_MEM;

    cJSON_AddStringToObject(root, "cmd", "ruuvi_config");
    cJSON_AddStringToObject(root, "indoor_mac", indoor_mac ? indoor_mac : "");
    cJSON_AddStringToObject(root, "outdoor_mac", outdoor_mac ? outdoor_mac : "");

    esp_err_t err = sb_send_frame(root, "ruuvi_config");
    cJSON_Delete(root);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Ruuvi-Config an Sensor gesendet: Innen='%s' Aussen='%s'",
                 indoor_mac ? indoor_mac : "", outdoor_mac ? outdoor_mac : "");
    } else {
        ESP_LOGW(TAG, "Ruuvi-Config senden fehlgeschlagen: %s", esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_sensorboard_send_ruuvi_scan_request(void)
{
    esp_err_t err = sb_send_simple_command("ruuvi_scan_request");
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "ruuvi_scan_request senden fehlgeschlagen: %s", esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_sensorboard_send_gasbee_config(const char *bottle_a_mac, const char *bottle_b_mac)
{
    cJSON *root = cJSON_CreateObject();
    if (!root) return ESP_ERR_NO_MEM;

    cJSON_AddStringToObject(root, "cmd", "gasbee_config");
    cJSON_AddStringToObject(root, "bottle_a_mac", bottle_a_mac ? bottle_a_mac : "");
    cJSON_AddStringToObject(root, "bottle_b_mac", bottle_b_mac ? bottle_b_mac : "");

    esp_err_t err = sb_send_frame(root, "gasbee_config");
    cJSON_Delete(root);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "GasBee-Config an Sensor gesendet: A='%s' B='%s'",
                 bottle_a_mac ? bottle_a_mac : "", bottle_b_mac ? bottle_b_mac : "");
    } else {
        ESP_LOGW(TAG, "GasBee-Config senden fehlgeschlagen: %s", esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_sensorboard_send_gasbee_scan_request(void)
{
    esp_err_t err = sb_send_simple_command("gasbee_scan_request");
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "gasbee_scan_request senden fehlgeschlagen: %s", esp_err_to_name(err));
    }
    return err;
}

static esp_err_t sb_send_setup_scan(const char *cmd)
{
    cJSON *root = cJSON_CreateObject();
    if (!root) return ESP_ERR_NO_MEM;
    cJSON_AddStringToObject(root, "cmd", cmd);
    cJSON_AddBoolToObject(root, "cfg_only", true);
    esp_err_t err = sb_send_frame(root, cmd);
    cJSON_Delete(root);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "%s (cfg_only) senden fehlgeschlagen: %s", cmd, esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_sensorboard_send_gasbee_setup_scan(void)  { return sb_send_setup_scan("gasbee_scan_request"); }
esp_err_t womo_sensorboard_send_tankbee_setup_scan(void) { return sb_send_setup_scan("tankbee_scan_request"); }

esp_err_t womo_sensorboard_send_tankbee_config(const char *fresh_mac, const char *grey_mac, const char *black_mac)
{
    cJSON *root = cJSON_CreateObject();
    if (!root) return ESP_ERR_NO_MEM;
    cJSON_AddStringToObject(root, "cmd", "tankbee_config");
    cJSON_AddStringToObject(root, "fresh_mac", fresh_mac ? fresh_mac : "");
    cJSON_AddStringToObject(root, "grey_mac",  grey_mac  ? grey_mac  : "");
    cJSON_AddStringToObject(root, "black_mac", black_mac ? black_mac : "");
    esp_err_t err = sb_send_frame(root, "tankbee_config");
    cJSON_Delete(root);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "TankBee-Config senden fehlgeschlagen: %s", esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_sensorboard_send_gasbee_cal_session(int slot, bool start)
{
    if (slot != 0 && slot != 1) return ESP_ERR_INVALID_ARG;
    cJSON *root = cJSON_CreateObject();
    if (!root) return ESP_ERR_NO_MEM;
    const char *cmd = start ? "gasbee_cal_start" : "gasbee_cal_end";
    cJSON_AddStringToObject(root, "cmd", cmd);
    cJSON_AddNumberToObject(root, "slot", slot);
    esp_err_t err = sb_send_frame(root, cmd);
    cJSON_Delete(root);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "%s senden fehlgeschlagen: %s", cmd, esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_sensorboard_send_gasbee_cal(const char *mac, bool zero, uint32_t grams)
{
    if (!mac || mac[0] == '\0') return ESP_ERR_INVALID_ARG;
    cJSON *root = cJSON_CreateObject();
    if (!root) return ESP_ERR_NO_MEM;
    cJSON_AddStringToObject(root, "cmd", "gasbee_cal");
    cJSON_AddStringToObject(root, "mac", mac);
    cJSON_AddStringToObject(root, "step", zero ? "zero" : "ref");
    if (!zero) cJSON_AddNumberToObject(root, "g", (double)grams);
    esp_err_t err = sb_send_frame(root, "gasbee_cal");
    cJSON_Delete(root);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "GasBee-Kalibrierung %s an %s gesendet (%lu g)", zero ? "Nullpunkt" : "Referenz",
                 mac, (unsigned long)(zero ? 0 : grams));
    } else {
        ESP_LOGW(TAG, "gasbee_cal senden fehlgeschlagen: %s", esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_sensorboard_send_lte_control(bool enable)
{
    const char *cmd = enable ? "lte_enable" : "lte_disable";
    esp_err_t err = sb_send_simple_command(cmd);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Sent %s command", cmd);
    } else {
        ESP_LOGW(TAG, "Failed to send %s command: %s", cmd, esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_sensorboard_send_gas_select(uint8_t slot)
{
    if (slot > 1) return ESP_ERR_INVALID_ARG;

    cJSON *root = cJSON_CreateObject();
    if (!root) return ESP_ERR_NO_MEM;
    cJSON_AddStringToObject(root, "cmd", "gas_select");
    cJSON_AddNumberToObject(root, "slot", (double)slot);
    esp_err_t err = sb_send_frame(root, "gas_select");
    cJSON_Delete(root);

    if (err == ESP_OK) ESP_LOGI(TAG, "Sent gas_select (slot=%u)", (unsigned)slot);
    else               ESP_LOGW(TAG, "Failed to send gas_select (slot=%u): %s", (unsigned)slot, esp_err_to_name(err));
    return err;
}

esp_err_t womo_sensorboard_send_gas_bottle_replace(uint8_t slot, const char *channel)
{
    if (slot > 1) {
        return ESP_ERR_INVALID_ARG;
    }

    const char *channel_value = channel;
    if (!channel_value || channel_value[0] == '\0') {
        channel_value = (slot == 0) ? "front" : "back";
    }

    cJSON *root = cJSON_CreateObject();
    if (!root) {
        return ESP_ERR_NO_MEM;
    }

    cJSON_AddStringToObject(root, "cmd", "gas_bottle_replace");
    cJSON_AddNumberToObject(root, "slot", (double)slot);
    cJSON_AddStringToObject(root, "channel", channel_value);

    const char *label = (slot == 0) ? "gas_bottle_replace_front" : "gas_bottle_replace_rear";
    esp_err_t err = sb_send_frame(root, label);
    cJSON_Delete(root);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Sent gas_bottle_replace (%s/slot=%u)", channel_value, (unsigned)slot);
    } else {
        ESP_LOGW(TAG, "Failed to send gas_bottle_replace (%s/slot=%u): %s", channel_value, (unsigned)slot, esp_err_to_name(err));
    }

    return err;
}

void womo_sensorboard_set_eco(bool eco)
{
    if (s_eco_requested == eco) return;
    s_eco_requested = eco;
    ESP_LOGI(TAG, "Eco-Wunsch ans Sensorboard: %s", eco ? "ein" : "aus");
    // Sofort melden statt bis zum nächsten Heartbeat (max. 2 s) zu warten
    if (s_initialized) {
        esp_err_t err = sb_send_heartbeat();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Eco-Heartbeat send failed: %s", esp_err_to_name(err));
        }
    }
}

void womo_sensorboard_block_eco(bool block)
{
    if (s_eco_blocked == block) return;
    s_eco_blocked = block;
    ESP_LOGI(TAG, "Eco-Wunsch ans Sensorboard %s", block ? "gesperrt (Firmware-Update)" : "wieder frei");
    if (s_initialized && s_eco_requested) {
        esp_err_t err = sb_send_heartbeat();   // geänderten Wert sofort melden
        if (err != ESP_OK) ESP_LOGW(TAG, "Eco-Heartbeat send failed: %s", esp_err_to_name(err));
    }
}

esp_err_t womo_sensorboard_send_pwr_12v(bool enable)
{
    const char *cmd = enable ? "pwr_12v_on" : "pwr_12v_off";
    esp_err_t err = sb_send_simple_command(cmd);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Sent %s command", cmd);
    } else {
        ESP_LOGW(TAG, "Failed to send %s: %s", cmd, esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_sensorboard_send_radio(bool enable)
{
    const char *cmd = enable ? "radio_on" : "radio_off";
    esp_err_t err = sb_send_simple_command(cmd);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Sent %s command", cmd);
    } else {
        ESP_LOGW(TAG, "Failed to send %s: %s", cmd, esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_sensorboard_send_imu_zero(void)
{
    esp_err_t err = sb_send_simple_command("imu_zero");
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Sent imu_zero command (Pitch/Roll nullen)");
    } else {
        ESP_LOGW(TAG, "Failed to send imu_zero: %s", esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_sensorboard_send_buzzer(bool enable)
{
    const char *cmd = enable ? "buzzer_on" : "buzzer_off";
    esp_err_t err = sb_send_simple_command(cmd);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Sent %s command", cmd);
    } else {
        ESP_LOGW(TAG, "Failed to send %s: %s", cmd, esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_sensorboard_send_touch_click(bool enable)
{
    const char *cmd = enable ? "touch_click_on" : "touch_click_off";
    esp_err_t err = sb_send_simple_command(cmd);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Sent %s command", cmd);
    } else {
        ESP_LOGW(TAG, "Failed to send %s: %s", cmd, esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_sensorboard_send_buzzer_alert(bool is_alarm)
{
    const char *cmd = is_alarm ? "buzzer_alarm" : "buzzer_warn";
    esp_err_t err = sb_send_simple_command(cmd);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Sent %s command", cmd);
    } else {
        ESP_LOGW(TAG, "Failed to send %s: %s", cmd, esp_err_to_name(err));
    }
    return err;
}

// ── ESP-NOW RX Callback ──────────────────────────────────────────────────
// Wird vom womo_espnow rx-Task aufgerufen – kein Zeilenassembler nötig,
// ESP-NOW liefert vollständige null-terminierte JSON-Frames.

// ── Firmware-Version und OTA-Stand des Sensorboards ───────────────────

static portMUX_TYPE  s_ota_lock = portMUX_INITIALIZER_UNLOCKED;
static char          s_sb_fw[WOMO_OTA_VERSION_MAX_LEN] = "";
static char          s_sb_rst[12] = "";
static int64_t       s_sb_fw_us = 0;
static womo_sb_ota_t s_sb_ota = { .state = WOMO_SB_OTA_NONE };

bool womo_sensorboard_get_fw(char *out, size_t out_len, uint32_t max_age_ms)
{
    if (!out || out_len == 0) return false;
    taskENTER_CRITICAL(&s_ota_lock);
    bool ok = s_sb_fw[0] != '\0' && s_sb_fw_us != 0 &&
              (esp_timer_get_time() - s_sb_fw_us) <= (int64_t)max_age_ms * 1000;
    strlcpy(out, ok ? s_sb_fw : "", out_len);
    taskEXIT_CRITICAL(&s_ota_lock);
    return ok;
}

void womo_sensorboard_get_reset_reason(char *out, size_t out_len)
{
    if (!out || out_len == 0) return;
    taskENTER_CRITICAL(&s_ota_lock);
    strlcpy(out, s_sb_rst, out_len);
    taskEXIT_CRITICAL(&s_ota_lock);
}

void womo_sensorboard_get_ota(womo_sb_ota_t *out)
{
    if (!out) return;
    taskENTER_CRITICAL(&s_ota_lock);
    *out = s_sb_ota;
    taskEXIT_CRITICAL(&s_ota_lock);
}

static void sb_ota_frame(const cJSON *root)
{
    const cJSON *j_state = cJSON_GetObjectItem(root, "state");
    const cJSON *j_pct   = cJSON_GetObjectItem(root, "pct");
    const cJSON *j_err   = cJSON_GetObjectItem(root, "err");
    const char *st = cJSON_IsString(j_state) ? j_state->valuestring : "";
    womo_sb_ota_state_t state = strcmp(st, "run")   == 0 ? WOMO_SB_OTA_RUN  :
                                strcmp(st, "done")  == 0 ? WOMO_SB_OTA_DONE :
                                strcmp(st, "error") == 0 ? WOMO_SB_OTA_ERROR : WOMO_SB_OTA_NONE;
    taskENTER_CRITICAL(&s_ota_lock);
    s_sb_ota.state = state;
    s_sb_ota.pct   = cJSON_IsNumber(j_pct) ? j_pct->valueint : -1;
    strlcpy(s_sb_ota.err, cJSON_IsString(j_err) ? j_err->valuestring : "", sizeof(s_sb_ota.err));
    s_sb_ota.count++;
    taskEXIT_CRITICAL(&s_ota_lock);
    ESP_LOGI(TAG, "Sensorboard-Update: %s %d%% %s", st, s_sb_ota.pct, s_sb_ota.err);
}

esp_err_t womo_sensorboard_send_ota_start(const char *version)
{
    cJSON *root = cJSON_CreateObject();
    if (!root) return ESP_ERR_NO_MEM;
    cJSON_AddStringToObject(root, "cmd", "ota_start");
    cJSON_AddStringToObject(root, "version", version ? version : "");
    esp_err_t err = sb_send_frame(root, "ota_start");
    cJSON_Delete(root);
    ESP_LOGI(TAG, "ota_start %s an Sensorboard: %s", version ? version : "", esp_err_to_name(err));
    return err;
}

// ── Abgleich der Gerätezuordnung mit dem Sensorboard ──────────────────
// Das Display ist die Quelle der Wahrheit (NVS, Einstellungsdialog). Das
// Sensorboard meldet im Topic "cfg" die Prüfsumme seiner Zuordnung; weicht sie
// ab, werden gasbee_config, ruuvi_config und tankbee_config erneut gesendet. Läuft im ESP-NOW-
// Empfangstask (interner Stack, NVS-Zugriff erlaubt).

static char             s_cfg_mac[WOMO_CFG_SLOT_COUNT][18];
static uint32_t         s_cfg_crc = 0;
static volatile bool    s_cfg_dirty = true;     // NVS beim nächsten "cfg" neu lesen
static int64_t          s_cfg_last_send_us = 0; // 0 = noch nie gesendet

static void sb_cfg_nvs_get(const char *ns, const char *key, char *out, size_t out_sz)
{
    out[0] = '\0';
    nvs_handle_t h;
    if (nvs_open(ns, NVS_READONLY, &h) != ESP_OK) return;
    size_t len = out_sz;
    if (nvs_get_str(h, key, out, &len) != ESP_OK) out[0] = '\0';
    nvs_close(h);
}

static void sb_cfg_load(void)
{
    sb_cfg_nvs_get(WOMO_NVS_GASBEE_NS, "bottle_a_mac", s_cfg_mac[WOMO_CFG_GASBEE_A],      sizeof(s_cfg_mac[0]));
    sb_cfg_nvs_get(WOMO_NVS_GASBEE_NS, "bottle_b_mac", s_cfg_mac[WOMO_CFG_GASBEE_B],      sizeof(s_cfg_mac[0]));
    sb_cfg_nvs_get(WOMO_NVS_RUUVI_NS,  "indoor_mac",   s_cfg_mac[WOMO_CFG_RUUVI_INDOOR],  sizeof(s_cfg_mac[0]));
    sb_cfg_nvs_get(WOMO_NVS_RUUVI_NS,  "outdoor_mac",  s_cfg_mac[WOMO_CFG_RUUVI_OUTDOOR], sizeof(s_cfg_mac[0]));
    sb_cfg_nvs_get(WOMO_NVS_TANKBEE_NS, "fresh_mac",   s_cfg_mac[WOMO_CFG_TANKBEE_FRESH], sizeof(s_cfg_mac[0]));
    sb_cfg_nvs_get(WOMO_NVS_TANKBEE_NS, "grey_mac",    s_cfg_mac[WOMO_CFG_TANKBEE_GREY],  sizeof(s_cfg_mac[0]));
    sb_cfg_nvs_get(WOMO_NVS_TANKBEE_NS, "black_mac",   s_cfg_mac[WOMO_CFG_TANKBEE_BLACK], sizeof(s_cfg_mac[0]));

    womo_cfg_mac_t slots[WOMO_CFG_SLOT_COUNT];
    for (int i = 0; i < WOMO_CFG_SLOT_COUNT; i++) {
        womo_cfg_parse_mac(s_cfg_mac[i], &slots[i]);
    }
    s_cfg_crc = womo_cfg_crc(slots);
}

void womo_sensorboard_cfg_sync_reload(void)
{
    s_cfg_dirty = true;
}

static void sb_cfg_sync_check(uint32_t remote_crc)
{
    if (s_cfg_dirty) {
        s_cfg_dirty = false;
        sb_cfg_load();
    }
    if (remote_crc == s_cfg_crc) return;

    int64_t now_us = esp_timer_get_time();
    if (s_cfg_last_send_us != 0 &&
        (now_us - s_cfg_last_send_us) < (int64_t)WOMO_CFG_SYNC_RETRY_MS * 1000) {
        return;   // letzter Versuch zu frisch – Bestätigung abwarten
    }
    s_cfg_last_send_us = now_us;

    ESP_LOGW(TAG, "Zuordnung Sensorboard weicht ab (crc %08" PRIx32 " statt %08" PRIx32 ") – sende neu",
             remote_crc, s_cfg_crc);
    womo_sensorboard_send_gasbee_config(s_cfg_mac[WOMO_CFG_GASBEE_A], s_cfg_mac[WOMO_CFG_GASBEE_B]);
    womo_sensorboard_send_ruuvi_config(s_cfg_mac[WOMO_CFG_RUUVI_INDOOR], s_cfg_mac[WOMO_CFG_RUUVI_OUTDOOR]);
    womo_sensorboard_send_tankbee_config(s_cfg_mac[WOMO_CFG_TANKBEE_FRESH], s_cfg_mac[WOMO_CFG_TANKBEE_GREY],
                                         s_cfg_mac[WOMO_CFG_TANKBEE_BLACK]);
}

static void espnow_frame_received_cb(const char *json_str)
{
    if (!json_str || json_str[0] == '\0') return;
    parse_json_packet(json_str, strlen(json_str), false);
}

static void parse_json_packet(const char *json_str, size_t raw_line_len, bool truncated_before_parse)
{
    if (!json_str) {
        return;
    }

    size_t segment_len = strlen(json_str);
    ESP_LOGI(TAG,
             "parse_json: start (segment_len=%zu, raw_len=%zu, truncated=%s)",
             segment_len,
             raw_line_len,
             truncated_before_parse ? "yes" : "no");
    
    cJSON *root = cJSON_Parse(json_str);
    if (!root) {
        ESP_LOGW(TAG,
                 "JSON parse failed (segment_len=%zu, raw_len=%zu, truncated=%s)",
                 segment_len,
                 raw_line_len,
                 truncated_before_parse ? "yes" : "no");
        ESP_LOGW(TAG, "Offending JSON snippet: %s", json_str);
        sb_emit_event(WOMO_SENSORBOARD_EVENT_INVALID_JSON);
        return;
    }
    
    ESP_LOGI(TAG, "JSON parsed OK");
    
    const cJSON *seq_obj = cJSON_GetObjectItem(root, "seq");
    uint32_t seq_value = 0;
    bool have_seq = false;
    if (cJSON_IsNumber(seq_obj)) {
        seq_value = (uint32_t)seq_obj->valuedouble;
        have_seq = true;
        sb_record_rx_seq(seq_value);
    }

    // Systemzeit vom Sensor übernehmen, wenn unsere Zeit ungültig ist (vor NTP-Sync)
    const cJSON *ts_obj = cJSON_GetObjectItem(root, "ts");
    if (cJSON_IsNumber(ts_obj)) {
        time_t now;
        time(&now);
        struct tm timeinfo;
        localtime_r(&now, &timeinfo);
        // Wenn Systemzeit < 2024 (ungültig), vom Sensor übernehmen
        if (timeinfo.tm_year < (2024 - 1900)) {
            int64_t sensor_ts_ms = (int64_t)ts_obj->valuedouble;
            struct timeval tv = {
                .tv_sec = sensor_ts_ms / 1000,
                .tv_usec = (sensor_ts_ms % 1000) * 1000
            };
            if (settimeofday(&tv, NULL) == 0) {
                ESP_LOGI(TAG, "Systemzeit vom Sensor übernommen: %lld ms", sensor_ts_ms);
                // Zeit als synced markieren damit Weather-Task starten kann
                womo_time_mark_synced_sensor();
            } else {
                ESP_LOGW(TAG, "settimeofday fehlgeschlagen");
            }
        }
    }

    bool need_ack = false;
    const cJSON *need_ack_obj = cJSON_GetObjectItem(root, "need_ack");
    if (cJSON_IsBool(need_ack_obj)) {
        need_ack = cJSON_IsTrue(need_ack_obj);
    }

    const cJSON *cmd_obj = cJSON_GetObjectItem(root, "cmd");
    cJSON *type_obj = cJSON_GetObjectItem(root, "type");
    const char *type = (cJSON_IsString(type_obj) && type_obj->valuestring)
                           ? type_obj->valuestring
                           : NULL;
    const char *cmd = (cJSON_IsString(cmd_obj) && cmd_obj->valuestring)
                          ? cmd_obj->valuestring
                          : NULL;
    const char *frame_kind = type ? type : cmd;
    const char *fallback_label = frame_kind ? frame_kind : "frame";

    bool ack_needed = have_seq && need_ack;
    bool ack_success = false;
    char ack_error_buf[96] = "";
    const char *ack_error = NULL;
    const char *ack_label = fallback_label;

    if (!frame_kind) {
        ESP_LOGW(TAG, "No type/cmd field");
        ack_error = "missing type/cmd";
        if (ack_needed) {
            sb_send_ack(seq_value, false, ack_label, ack_error);
        }
        cJSON_Delete(root);
        sb_emit_event(WOMO_SENSORBOARD_EVENT_INVALID_JSON);
        return;
    }

    ESP_LOGI(TAG, "Frame: %s", frame_kind);

    if (strcmp(frame_kind, "ack") == 0 || strcmp(frame_kind, "cmd_ack") == 0) {
        sb_handle_ack_packet(root);
        cJSON_Delete(root);
        return;
    }

    // ── Abgleich der Gerätezuordnung (womo_cfg_sync.h) ─────────────────
    if (strcmp(frame_kind, "cfg") == 0) {
        const cJSON *crc_obj = cJSON_GetObjectItem(root, "crc");
        if (cJSON_IsNumber(crc_obj)) {
            sb_cfg_sync_check((uint32_t)crc_obj->valuedouble);
        }
        const cJSON *fw_obj  = cJSON_GetObjectItem(root, "fw");
        const cJSON *rst_obj = cJSON_GetObjectItem(root, "rst");
        taskENTER_CRITICAL(&s_ota_lock);
        strlcpy(s_sb_fw, cJSON_IsString(fw_obj) ? fw_obj->valuestring : "", sizeof(s_sb_fw));
        strlcpy(s_sb_rst, cJSON_IsString(rst_obj) ? rst_obj->valuestring : "", sizeof(s_sb_rst));
        s_sb_fw_us = esp_timer_get_time();
        taskEXIT_CRITICAL(&s_ota_lock);
        cJSON_Delete(root);
        return;
    }

    // ── Stand des Sensorboard-Updates ─────────────────────────────────
    if (strcmp(frame_kind, "ota") == 0) {
        sb_ota_frame(root);
        cJSON_Delete(root);
        return;
    }

    // ── WiFi Passwort-Anfrage vom Sensor ──────────────────────────────
    if (strcmp(frame_kind, "wifi_pass_request") == 0) {
        ESP_LOGI(TAG, "Sensor fragt nach WiFi-Passwort");
        // Aktuell verbundene SSID holen
        char ssid[33] = "";
        esp_err_t ssid_err = womo_wifi_get_ssid(ssid, sizeof(ssid));
        if (ssid_err == ESP_OK && ssid[0] != '\0') {
            // Passwort aus NVS Known-List holen
            char pwd[64] = "";
            esp_err_t pwd_err = womo_wifi_get_known_credentials(ssid, pwd, sizeof(pwd));
            if (pwd_err == ESP_OK && pwd[0] != '\0') {
                ESP_LOGI(TAG, "Sende Credentials an Sensor: SSID='%s'", ssid);
                womo_sensorboard_send_wifi_credentials(ssid, pwd);
                ack_success = true;
            } else {
                ESP_LOGW(TAG, "Kein Passwort für SSID '%s' im NVS gefunden", ssid);
                ack_error = "no password stored";
            }
        } else {
            ESP_LOGW(TAG, "Display nicht mit WiFi verbunden – kann kein Passwort liefern");
            ack_error = "display not connected";
        }
        if (ack_needed) {
            sb_send_ack(seq_value, ack_success, "wifi_pass_request", ack_error);
        }
        cJSON_Delete(root);
        return;
    }


    // ── Topic-basierte Verarbeitung (Merge in s_latest_data) ──
    // Jedes Topic aktualisiert nur seinen Teil; der Rest bleibt erhalten.

    bool topic_handled = false;
    womo_sensor_data_t notify_snapshot = {0};

    if (strcmp(frame_kind, "ctrl") == 0) {
        if (xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            s_latest_data.power.valid = true;
            cJSON *pwr_on    = cJSON_GetObjectItem(root, "pwr_on");
            cJSON *radio     = cJSON_GetObjectItem(root, "radio_on");
            cJSON *ac        = cJSON_GetObjectItem(root, "ac_present");
            cJSON *rtc_bat   = cJSON_GetObjectItem(root, "rtc_bat_low");
            cJSON *rtc_bsf   = cJSON_GetObjectItem(root, "rtc_bat_switched");
            cJSON *buzzer    = cJSON_GetObjectItem(root, "buzzer_on");
            cJSON *touch_clk = cJSON_GetObjectItem(root, "touch_click_on");
            if (cJSON_IsBool(pwr_on))   s_latest_data.power.pwr_12v_on       = cJSON_IsTrue(pwr_on);
            if (cJSON_IsBool(radio))    s_latest_data.power.radio_on          = cJSON_IsTrue(radio);
            if (cJSON_IsBool(ac))       s_latest_data.power.ac_present        = cJSON_IsTrue(ac);
            s_latest_data.power.sb_eco = cJSON_IsTrue(cJSON_GetObjectItem(root, "eco"));
            if (cJSON_IsBool(rtc_bat))  s_latest_data.power.rtc_bat_low       = cJSON_IsTrue(rtc_bat);
            if (cJSON_IsBool(rtc_bsf))  s_latest_data.power.rtc_bat_switched  = cJSON_IsTrue(rtc_bsf);
            cJSON *sb_ssid = cJSON_GetObjectItem(root, "ssid");
            if (cJSON_IsString(sb_ssid) && sb_ssid->valuestring) {
                cJSON *sb_rssi = cJSON_GetObjectItem(root, "rssi");
                s_latest_data.sb_wifi.valid     = true;
                s_latest_data.sb_wifi.connected = (sb_ssid->valuestring[0] != '\0');
                s_latest_data.sb_wifi.trial     = cJSON_IsTrue(cJSON_GetObjectItem(root, "wifi_trial"));
                s_latest_data.sb_wifi.rssi      = cJSON_IsNumber(sb_rssi) ? (int8_t)sb_rssi->valueint : 0;
                s_latest_data.sb_wifi.rx_us     = esp_timer_get_time();
                snprintf(s_latest_data.sb_wifi.ssid, sizeof(s_latest_data.sb_wifi.ssid),
                         "%s", sb_ssid->valuestring);
            }
            if (cJSON_IsBool(buzzer)) {
                s_latest_data.power.buzzer_on = cJSON_IsTrue(buzzer);
                display_buzzer_set_enabled(s_latest_data.power.buzzer_on);
            }
            if (cJSON_IsBool(touch_clk)) {
                s_latest_data.power.touch_click_on = cJSON_IsTrue(touch_clk);
                display_buzzer_set_click_enabled(s_latest_data.power.touch_click_on);
            }
            notify_snapshot = s_latest_data;
            xSemaphoreGive(s_data_mutex);
            topic_handled = true;
            ack_success = true;
        }
    }
    else if (strcmp(frame_kind, "imu") == 0) {
        if (xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            cJSON *yaw = cJSON_GetObjectItem(root, "yaw_deg");
            cJSON *pitch = cJSON_GetObjectItem(root, "pitch_deg");
            cJSON *roll = cJSON_GetObjectItem(root, "roll_deg");
            cJSON *hdg = cJSON_GetObjectItem(root, "hdg");
            cJSON *cal = cJSON_GetObjectItem(root, "cal");
            if (yaw || pitch || roll || (hdg && cJSON_IsString(hdg))) {
                s_latest_data.bno.valid = true;
                if (yaw) s_latest_data.bno.heading_deg = (float)yaw->valuedouble;
                if (pitch) s_latest_data.bno.pitch_deg = (float)pitch->valuedouble;
                if (roll) s_latest_data.bno.roll_deg = (float)roll->valuedouble;
                if (hdg && cJSON_IsString(hdg))
                    snprintf(s_latest_data.bno.direction, sizeof(s_latest_data.bno.direction), "%s", hdg->valuestring);
                if (cal && cJSON_IsObject(cal)) {
                    cJSON *cs = cJSON_GetObjectItem(cal, "sys");
                    cJSON *cg = cJSON_GetObjectItem(cal, "gyro");
                    cJSON *ca = cJSON_GetObjectItem(cal, "acc");
                    cJSON *cm = cJSON_GetObjectItem(cal, "mag");
                    if (cs) s_latest_data.bno.cal_sys   = (uint8_t)cs->valueint;
                    if (cg) s_latest_data.bno.cal_gyro  = (uint8_t)cg->valueint;
                    if (ca) s_latest_data.bno.cal_accel = (uint8_t)ca->valueint;
                    if (cm) s_latest_data.bno.cal_mag   = (uint8_t)cm->valueint;
                }
            }
            notify_snapshot = s_latest_data;
            xSemaphoreGive(s_data_mutex);
            topic_handled = true;
            ack_success = true;
        }
    }
    else if (strcmp(frame_kind, "bme_in") == 0) {
        if (xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            cJSON *temp_c    = cJSON_GetObjectItem(root, "temp_c");
            cJSON *rh_pct    = cJSON_GetObjectItem(root, "rh_pct");
            cJSON *press_hpa = cJSON_GetObjectItem(root, "press_hpa");
            cJSON *gas_kohm  = cJSON_GetObjectItem(root, "gas_kohm");
            cJSON *iaq_val   = cJSON_GetObjectItem(root, "iaq");
            cJSON *iaq_acc   = cJSON_GetObjectItem(root, "iaq_acc");
            cJSON *eco2      = cJSON_GetObjectItem(root, "eco2_ppm");
            cJSON *bvoc      = cJSON_GetObjectItem(root, "bvoc_ppm");
            cJSON *trend_st  = cJSON_GetObjectItem(root, "press_trend_state");
            cJSON *trend_hpa = cJSON_GetObjectItem(root, "press_trend_hpa_h");
            cJSON *chip      = cJSON_GetObjectItem(root, "chip");
            cJSON *batt_mv   = cJSON_GetObjectItem(root, "batt_mv");
            bool is_ruuvi = (cJSON_IsString(chip) && chip->valuestring &&
                              strcmp(chip->valuestring, "ruuvi") == 0);
            if (cJSON_IsString(chip)) {
                s_latest_data.bme680_indoor.valid     = true;
                s_latest_data.bme680_indoor.iaq_valid = (iaq_val != NULL);
                s_latest_data.bme680_indoor.is_ruuvi  = is_ruuvi;
                s_latest_data.bme680_indoor.ruuvi_press =
                    is_ruuvi && cJSON_IsTrue(cJSON_GetObjectItem(root, "press"));
                if (is_ruuvi && batt_mv) {
                    s_latest_data.bme680_indoor.batt_valid = true;
                    s_latest_data.bme680_indoor.batt_mv    = (uint16_t)batt_mv->valueint;
                } else if (!is_ruuvi) {
                    s_latest_data.bme680_indoor.batt_valid = false;
                }
                if (temp_c)    s_latest_data.bme680_indoor.temperature_c   = (float)temp_c->valuedouble;
                if (rh_pct)    s_latest_data.bme680_indoor.humidity_percent = (float)rh_pct->valuedouble;
                if (press_hpa) s_latest_data.bme680_indoor.pressure_hpa    = (float)press_hpa->valuedouble;
                if (gas_kohm)  s_latest_data.bme680_indoor.gas_kohm        = (float)gas_kohm->valuedouble;
                if (iaq_val)   s_latest_data.bme680_indoor.iaq             = (uint16_t)iaq_val->valueint;
                if (iaq_acc)   s_latest_data.bme680_indoor.iaq_accuracy    = (uint8_t)iaq_acc->valueint;
                if (eco2)      s_latest_data.bme680_indoor.eco2_ppm        = (float)eco2->valuedouble;
                if (bvoc)      s_latest_data.bme680_indoor.bvoc_ppm        = (float)bvoc->valuedouble;
                if (cJSON_IsString(trend_st) && trend_st->valuestring)
                    strncpy(s_latest_data.bme680_indoor.press_trend_state, trend_st->valuestring,
                            sizeof(s_latest_data.bme680_indoor.press_trend_state) - 1);
                if (trend_hpa) s_latest_data.bme680_indoor.press_trend_slope_hpa_h = (float)trend_hpa->valuedouble;
            } else {
                // Frame ohne "chip" = kein Sensor bzw. Ruuvi zu lange nicht empfangen → "--"
                memset(&s_latest_data.bme680_indoor, 0, sizeof(s_latest_data.bme680_indoor));
            }
            s_latest_data.bme_topic_rx_us = esp_timer_get_time();
            notify_snapshot = s_latest_data;
            xSemaphoreGive(s_data_mutex);
            topic_handled = true;
            ack_success = true;
        }
    }
    else if (strcmp(frame_kind, "bme_out") == 0) {
        if (xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            cJSON *temp_c    = cJSON_GetObjectItem(root, "temp_c");
            cJSON *rh_pct    = cJSON_GetObjectItem(root, "rh_pct");
            cJSON *press_hpa = cJSON_GetObjectItem(root, "press_hpa");
            cJSON *gas_kohm  = cJSON_GetObjectItem(root, "gas_kohm");
            cJSON *trend_st  = cJSON_GetObjectItem(root, "press_trend_state");
            cJSON *trend_hpa = cJSON_GetObjectItem(root, "press_trend_hpa_h");
            cJSON *chip      = cJSON_GetObjectItem(root, "chip");
            cJSON *batt_mv   = cJSON_GetObjectItem(root, "batt_mv");
            bool is_ruuvi = (cJSON_IsString(chip) && chip->valuestring &&
                              strcmp(chip->valuestring, "ruuvi") == 0);
            if (cJSON_IsString(chip)) {
                s_latest_data.bme680.valid    = true;
                s_latest_data.bme680.is_ruuvi = is_ruuvi;
                s_latest_data.bme680.ruuvi_press =
                    is_ruuvi && cJSON_IsTrue(cJSON_GetObjectItem(root, "press"));
                if (is_ruuvi && batt_mv) {
                    s_latest_data.bme680.batt_valid = true;
                    s_latest_data.bme680.batt_mv    = (uint16_t)batt_mv->valueint;
                } else if (!is_ruuvi) {
                    s_latest_data.bme680.batt_valid = false;
                }
                if (temp_c)    s_latest_data.bme680.temperature_c   = (float)temp_c->valuedouble;
                if (rh_pct)    s_latest_data.bme680.humidity_percent = (float)rh_pct->valuedouble;
                if (press_hpa) s_latest_data.bme680.pressure_hpa    = (float)press_hpa->valuedouble;
                if (gas_kohm)  s_latest_data.bme680.gas_kohm        = (float)gas_kohm->valuedouble;
                if (cJSON_IsString(trend_st) && trend_st->valuestring)
                    strncpy(s_latest_data.bme680.press_trend_state, trend_st->valuestring,
                            sizeof(s_latest_data.bme680.press_trend_state) - 1);
                if (trend_hpa) s_latest_data.bme680.press_trend_slope_hpa_h = (float)trend_hpa->valuedouble;
            } else {
                // Frame ohne "chip" = kein Sensor bzw. Ruuvi zu lange nicht empfangen → "--"
                memset(&s_latest_data.bme680, 0, sizeof(s_latest_data.bme680));
            }
            s_latest_data.bme_topic_rx_us = esp_timer_get_time();
            notify_snapshot = s_latest_data;
            xSemaphoreGive(s_data_mutex);
            topic_handled = true;
            ack_success = true;
        }
    }
    else if (strcmp(frame_kind, "bat") == 0) {
        if (xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            s_latest_data.battery.valid = true;
            cJSON *b1 = cJSON_GetObjectItem(root, "b1");
            cJSON *b2 = cJSON_GetObjectItem(root, "b2");
            cJSON *nc1 = cJSON_GetObjectItem(root, "nc1");
            cJSON *nc2 = cJSON_GetObjectItem(root, "nc2");
            if (b1)  s_latest_data.battery.battery1_v = (float)b1->valuedouble;
            if (b2)  s_latest_data.battery.battery2_v = (float)b2->valuedouble;
            if (cJSON_IsBool(nc1)) s_latest_data.battery.nc1 = cJSON_IsTrue(nc1);
            if (cJSON_IsBool(nc2)) s_latest_data.battery.nc2 = cJSON_IsTrue(nc2);
            s_latest_data.bat_topic_rx_us = esp_timer_get_time();
            notify_snapshot = s_latest_data;
            xSemaphoreGive(s_data_mutex);
            topic_handled = true;
            ack_success = true;
        }
    }
    else if (strcmp(frame_kind, "elec") == 0) {
        if (xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            cJSON *nc = cJSON_GetObjectItem(root, "nc");
            if (cJSON_IsBool(nc) && cJSON_IsTrue(nc)) {
                s_latest_data.elec.valid = true;
                s_latest_data.elec.nc    = true;
            } else {
                cJSON *v_bus  = cJSON_GetObjectItem(root, "v_bus");
                cJSON *i_a    = cJSON_GetObjectItem(root, "i_a");
                cJSON *p_w    = cJSON_GetObjectItem(root, "p_w");
                s_latest_data.elec.valid = true;
                s_latest_data.elec.nc    = false;
                if (v_bus) s_latest_data.elec.v_bus_v = (float)v_bus->valuedouble;
                if (i_a)   s_latest_data.elec.i_a     = (float)i_a->valuedouble;
                if (p_w)   s_latest_data.elec.p_w     = (float)p_w->valuedouble;
            }
            s_latest_data.elec_topic_rx_us = esp_timer_get_time();
            notify_snapshot = s_latest_data;
            xSemaphoreGive(s_data_mutex);
            topic_handled = true;
            ack_success   = true;
        }
    }
    else if (strcmp(frame_kind, "hx") == 0) {
        if (xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            s_latest_data.hx711.valid = true;
            cJSON *a = cJSON_GetObjectItem(root, "a");
            cJSON *b = cJSON_GetObjectItem(root, "b");
            cJSON *sum = cJSON_GetObjectItem(root, "sum");
            cJSON *nc = cJSON_GetObjectItem(root, "nc");
            if (a) s_latest_data.hx711.weight_a_kg = (float)a->valuedouble;
            if (b) s_latest_data.hx711.weight_b_kg = (float)b->valuedouble;
            if (sum) s_latest_data.hx711.weight_sum_kg = (float)sum->valuedouble;
            s_latest_data.hx711.nc = cJSON_IsTrue(nc);   // fehlt das Feld, sind Gewichte da
            cJSON *src = cJSON_GetObjectItem(root, "src");
            const char *src_str = (cJSON_IsString(src) && src->valuestring) ? src->valuestring : "";
            s_latest_data.hx711.is_wired  = (strcmp(src_str, "hx") == 0);
            s_latest_data.hx711.is_gasbee = (strcmp(src_str, "ble") == 0);
            // GasBee-Statusfelder je Flasche (batt_a_mv, batt_a_pct, chg_a, cal_a, …)
            for (int i = 0; i < 2; i++) {
                char key[16];
                const char sfx = (i == 0) ? 'a' : 'b';
                memset(&s_latest_data.hx711.bee[i], 0, sizeof(s_latest_data.hx711.bee[i]));
                snprintf(key, sizeof(key), "cal_%c", sfx);
                cJSON *cal = cJSON_GetObjectItem(root, key);
                if (!s_latest_data.hx711.is_gasbee || !cJSON_IsBool(cal)) continue;
                s_latest_data.hx711.bee[i].present    = true;
                s_latest_data.hx711.bee[i].calibrated = cJSON_IsTrue(cal);
                snprintf(key, sizeof(key), "chg_%c", sfx);
                s_latest_data.hx711.bee[i].charging = cJSON_IsTrue(cJSON_GetObjectItem(root, key));
                snprintf(key, sizeof(key), "cfg_%c", sfx);
                s_latest_data.hx711.bee[i].config_mode = cJSON_IsTrue(cJSON_GetObjectItem(root, key));
                snprintf(key, sizeof(key), "batt_%c_mv", sfx);
                cJSON *mv = cJSON_GetObjectItem(root, key);
                snprintf(key, sizeof(key), "batt_%c_pct", sfx);
                cJSON *pct = cJSON_GetObjectItem(root, key);
                if (cJSON_IsNumber(mv)) {
                    s_latest_data.hx711.bee[i].batt_valid = true;
                    s_latest_data.hx711.bee[i].batt_mv    = (uint16_t)mv->valueint;
                    s_latest_data.hx711.bee[i].batt_pct   = cJSON_IsNumber(pct) ? (uint8_t)pct->valueint : 0;
                }
            }
            notify_snapshot = s_latest_data;
            xSemaphoreGive(s_data_mutex);
            topic_handled = true;
            ack_success = true;
        }
    }
    else if (strcmp(frame_kind, "gas") == 0) {
        if (xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            s_latest_data.gas.valid = true;
            cJSON *active = cJSON_GetObjectItem(root, "active");
            cJSON *net = cJSON_GetObjectItem(root, "net");
            cJSON *rate1h = cJSON_GetObjectItem(root, "rate1h");
            cJSON *rate2h = cJSON_GetObjectItem(root, "rate2h");
            cJSON *rest_h = cJSON_GetObjectItem(root, "rest_h");
            cJSON *net_a = cJSON_GetObjectItem(root, "net_a");
            cJSON *net_b = cJSON_GetObjectItem(root, "net_b");
            cJSON *cap_kg = cJSON_GetObjectItem(root, "cap_kg");
            cJSON *pct = cJSON_GetObjectItem(root, "pct");
            cJSON *pct_a = cJSON_GetObjectItem(root, "pct_a");
            cJSON *pct_b = cJSON_GetObjectItem(root, "pct_b");
            cJSON *nc_a  = cJSON_GetObjectItem(root, "nc_a");
            cJSON *nc_b  = cJSON_GetObjectItem(root, "nc_b");
            if (cJSON_IsNumber(active)) s_latest_data.gas.active_idx = (int8_t)active->valueint;
            s_latest_data.gas.nc_a = cJSON_IsTrue(nc_a);
            s_latest_data.gas.nc_b = cJSON_IsTrue(nc_b);
            if (cJSON_IsNumber(net))    s_latest_data.gas.net_kg = (float)net->valuedouble;
            if (cJSON_IsNumber(rate1h)) s_latest_data.gas.rate_kgph_1h = (float)rate1h->valuedouble;
            if (cJSON_IsNumber(rate2h)) s_latest_data.gas.rate_kgph_2h = (float)rate2h->valuedouble;
            if (cJSON_IsNumber(rest_h)) s_latest_data.gas.rest_hours = (float)rest_h->valuedouble;
            if (cJSON_IsNumber(net_a))  s_latest_data.gas.net_a_kg = (float)net_a->valuedouble;
            if (cJSON_IsNumber(net_b))  s_latest_data.gas.net_b_kg = (float)net_b->valuedouble;
            if (cJSON_IsNumber(cap_kg)) s_latest_data.gas.cap_kg = (float)cap_kg->valuedouble;
            if (cJSON_IsNumber(pct)) {
                float v = (float)pct->valuedouble;
                if (v < 0) v = 0;
                if (v > 100) v = 100;
                s_latest_data.gas.pct = v;
            }
            if (cJSON_IsNumber(pct_a)) {
                float v = (float)pct_a->valuedouble;
                if (v < 0) v = 0;
                if (v > 100) v = 100;
                s_latest_data.gas.pct_a = v;
            }
            if (cJSON_IsNumber(pct_b)) {
                float v = (float)pct_b->valuedouble;
                if (v < 0) v = 0;
                if (v > 100) v = 100;
                s_latest_data.gas.pct_b = v;
            }
            s_latest_data.gas_topic_rx_us = esp_timer_get_time();
            notify_snapshot = s_latest_data;
            xSemaphoreGive(s_data_mutex);
            topic_handled = true;
            ack_success = true;
        }
    }
    else if (strcmp(frame_kind, "ruuvi_scan") == 0) {
        // Ein Frame pro Tag: sid, idx, cnt + Felder des Eintrags
        cJSON *sid = cJSON_GetObjectItem(root, "sid");
        cJSON *idx = cJSON_GetObjectItem(root, "idx");
        cJSON *cnt = cJSON_GetObjectItem(root, "cnt");
        if (cJSON_IsNumber(sid) && cJSON_IsNumber(idx) && cJSON_IsNumber(cnt)) {
            womo_ruuvi_scan_entry_t e = {0};
            bool have_entry = false;
            cJSON *mac = cJSON_GetObjectItem(root, "mac");
            if (cJSON_IsString(mac) && mac->valuestring) {
                cJSON *rssi      = cJSON_GetObjectItem(root, "rssi");
                cJSON *temp_c    = cJSON_GetObjectItem(root, "temp_c");
                cJSON *has_press = cJSON_GetObjectItem(root, "has_pressure");
                cJSON *age_s     = cJSON_GetObjectItem(root, "age_s");
                snprintf(e.mac, sizeof(e.mac), "%s", mac->valuestring);
                e.rssi         = cJSON_IsNumber(rssi)   ? (int8_t)rssi->valueint     : 0;
                e.temp_c       = cJSON_IsNumber(temp_c) ? (float)temp_c->valuedouble : 0.0f;
                e.has_pressure = cJSON_IsTrue(has_press);
                e.age_s        = cJSON_IsNumber(age_s)  ? (uint32_t)age_s->valueint  : 0;
                have_entry = true;
            }
            bool complete = scan_asm_store(&s_ruuvi_asm, s_ruuvi_asm_entries, sizeof(e),
                                           WOMO_RUUVI_SCAN_MAX_TAGS, (int64_t)sid->valuedouble,
                                           idx->valueint, cnt->valueint, have_entry ? &e : NULL);
            scan_asm_after_store(&s_ruuvi_asm, complete, ruuvi_scan_deliver);
        }
        if (xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            notify_snapshot = s_latest_data;
            xSemaphoreGive(s_data_mutex);
        }
        topic_handled = true;
        ack_success = true;
    }
    else if (strcmp(frame_kind, "gasbee_scan") == 0 || strcmp(frame_kind, "tankbee_scan") == 0) {
        // Ein Frame pro Bee: sid, idx, cnt + Felder des Eintrags
        cJSON *sid = cJSON_GetObjectItem(root, "sid");
        cJSON *idx = cJSON_GetObjectItem(root, "idx");
        cJSON *cnt = cJSON_GetObjectItem(root, "cnt");
        if (cJSON_IsNumber(sid) && cJSON_IsNumber(idx) && cJSON_IsNumber(cnt)) {
            womo_gasbee_scan_entry_t e = {0};
            bool have_entry = false;
            cJSON *mac = cJSON_GetObjectItem(root, "mac");
            if (cJSON_IsString(mac) && mac->valuestring) {
                cJSON *rssi     = cJSON_GetObjectItem(root, "rssi");
                cJSON *weight   = cJSON_GetObjectItem(root, "weight_kg");
                cJSON *batt_mv  = cJSON_GetObjectItem(root, "batt_mv");
                cJSON *batt_pct = cJSON_GetObjectItem(root, "batt_pct");
                cJSON *age_s    = cJSON_GetObjectItem(root, "age_s");
                snprintf(e.mac, sizeof(e.mac), "%s", mac->valuestring);
                e.rssi         = cJSON_IsNumber(rssi) ? (int8_t)rssi->valueint : 0;
                cJSON *lvl     = cJSON_GetObjectItem(root, "lvl");
                e.is_tank      = (frame_kind[0] == 't');
                e.level_valid  = cJSON_IsNumber(lvl);
                e.level_pct    = e.level_valid ? (float)lvl->valuedouble : 0.0f;
                e.weight_valid = cJSON_IsNumber(weight);
                e.weight_kg    = e.weight_valid ? (float)weight->valuedouble : 0.0f;
                e.batt_valid   = cJSON_IsNumber(batt_mv);
                e.batt_mv      = e.batt_valid ? (uint16_t)batt_mv->valueint : 0;
                e.batt_pct     = cJSON_IsNumber(batt_pct) ? (uint8_t)batt_pct->valueint : 0;
                e.charging     = cJSON_IsTrue(cJSON_GetObjectItem(root, "chg"));
                e.calibrated   = cJSON_IsTrue(cJSON_GetObjectItem(root, "cal"));
                e.config_mode  = cJSON_IsTrue(cJSON_GetObjectItem(root, "cfg"));
                cJSON *bee_seq = cJSON_GetObjectItem(root, "bee_seq");
                e.seq          = cJSON_IsNumber(bee_seq) ? (uint8_t)bee_seq->valueint : 0;
                e.age_s        = cJSON_IsNumber(age_s) ? (uint32_t)age_s->valueint : 0;
                have_entry = true;
            }
            bool complete = scan_asm_store(&s_gasbee_asm, s_gasbee_asm_entries, sizeof(e),
                                           WOMO_GASBEE_SCAN_MAX_TAGS, (int64_t)sid->valuedouble,
                                           idx->valueint, cnt->valueint, have_entry ? &e : NULL);
            scan_asm_after_store(&s_gasbee_asm, complete, gasbee_scan_deliver);
        }
        if (xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            notify_snapshot = s_latest_data;
            xSemaphoreGive(s_data_mutex);
        }
        topic_handled = true;
        ack_success = true;
    }
    else if (strcmp(frame_kind, "gasbee_cal_result") == 0) {
        cJSON *step = cJSON_GetObjectItem(root, "step");
        cJSON *err  = cJSON_GetObjectItem(root, "err");
        cJSON *msg  = cJSON_GetObjectItem(root, "msg");
        bool zero_step = cJSON_IsString(step) && step->valuestring && strcmp(step->valuestring, "zero") == 0;
        bool ok = cJSON_IsTrue(cJSON_GetObjectItem(root, "ok"));
        int code = cJSON_IsNumber(err) ? err->valueint : -100;
        const char *text = (cJSON_IsString(msg) && msg->valuestring) ? msg->valuestring : "";
        ESP_LOGI(TAG, "GasBee-Kalibrierung %s: %s (%d)", zero_step ? "Nullpunkt" : "Referenz",
                 ok ? "ok" : text, code);
        if (xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            notify_snapshot = s_latest_data;
            xSemaphoreGive(s_data_mutex);
        }
        topic_handled = true;
        ack_success = true;
        if (s_gasbee_cal_callback) {
            s_gasbee_cal_callback(zero_step, ok, code, text, s_gasbee_cal_user_data);
        }
    }
    else if (strcmp(frame_kind, "tankbee") == 0) {
        static const char *const keys[WOMO_TANKBEE_COUNT] = { "fresh", "grey", "black" };
        if (xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            memset(s_latest_data.tankbee, 0, sizeof(s_latest_data.tankbee));
            for (int i = 0; i < WOMO_TANKBEE_COUNT; i++) {
                const cJSON *o = cJSON_GetObjectItem(root, keys[i]);
                if (!cJSON_IsObject(o)) continue;   // nicht zugeordnet
                __typeof__(s_latest_data.tankbee[0]) *b = &s_latest_data.tankbee[i];
                const cJSON *fl  = cJSON_GetObjectItem(o, "fl");
                const cJSON *lvl = cJSON_GetObjectItem(o, "lvl");
                const cJSON *mv  = cJSON_GetObjectItem(o, "mv");
                const cJSON *bat = cJSON_GetObjectItem(o, "bat");
                const int f = cJSON_IsNumber(fl) ? fl->valueint : 0;
                b->assigned    = true;
                b->present     = (f & WOMO_TANKBEE_FL_PRESENT) != 0;
                b->calibrated  = (f & WOMO_TANKBEE_FL_CALIBRATED) != 0;
                b->charging    = (f & WOMO_TANKBEE_FL_CHARGING) != 0;
                b->config_mode = (f & WOMO_TANKBEE_FL_USB) != 0;
                b->sensor_ok   = (f & WOMO_TANKBEE_FL_SENSOR_OK) != 0;
                b->level_valid = cJSON_IsNumber(lvl);
                b->level_pct   = b->level_valid ? (float)lvl->valuedouble : 0.0f;
                b->batt_valid  = cJSON_IsNumber(mv) && cJSON_IsNumber(bat);
                b->batt_mv     = b->batt_valid ? (uint16_t)mv->valueint : 0;
                b->batt_pct    = b->batt_valid ? (uint8_t)bat->valueint : 0;
            }
            s_latest_data.tankbee_topic_rx_us = esp_timer_get_time();
            notify_snapshot = s_latest_data;
            xSemaphoreGive(s_data_mutex);
        }
        topic_handled = true;
        ack_success = true;
    }
    else if (strcmp(frame_kind, "tank") == 0) {
        if (xSemaphoreTake(s_data_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            s_latest_data.tank.valid = true;
            cJSON *t1 = cJSON_GetObjectItem(root, "t1");
            cJSON *t2 = cJSON_GetObjectItem(root, "t2");
            cJSON *nc1 = cJSON_GetObjectItem(root, "nc1");
            cJSON *nc2 = cJSON_GetObjectItem(root, "nc2");
            cJSON *t1_l = cJSON_GetObjectItem(root, "t1_l");
            cJSON *t2_l = cJSON_GetObjectItem(root, "t2_l");
            cJSON *t1_rate1h = cJSON_GetObjectItem(root, "t1_rate1h");
            cJSON *t1_rate2h = cJSON_GetObjectItem(root, "t1_rate2h");
            cJSON *t1_rest_h = cJSON_GetObjectItem(root, "t1_rest_h");
            cJSON *t2_rate1h = cJSON_GetObjectItem(root, "t2_rate1h");
            cJSON *t2_rate2h = cJSON_GetObjectItem(root, "t2_rate2h");
            cJSON *t2_rest_h = cJSON_GetObjectItem(root, "t2_rest_h");
            
            if (t1) s_latest_data.tank.tank1_percent = (uint8_t)t1->valueint;
            if (t2) s_latest_data.tank.tank2_percent = (uint8_t)t2->valueint;
            if (nc1 && cJSON_IsBool(nc1)) s_latest_data.tank.nc1 = cJSON_IsTrue(nc1);
            if (nc2 && cJSON_IsBool(nc2)) s_latest_data.tank.nc2 = cJSON_IsTrue(nc2);
            if (t1_l && cJSON_IsNumber(t1_l)) s_latest_data.tank.tank1_liters = (float)t1_l->valuedouble;
            if (t2_l && cJSON_IsNumber(t2_l)) s_latest_data.tank.tank2_liters = (float)t2_l->valuedouble;
            if (t1_rate1h && cJSON_IsNumber(t1_rate1h)) s_latest_data.tank.tank1_rate1h = (float)t1_rate1h->valuedouble;
            if (t1_rate2h && cJSON_IsNumber(t1_rate2h)) s_latest_data.tank.tank1_rate2h = (float)t1_rate2h->valuedouble;
            if (t1_rest_h && cJSON_IsNumber(t1_rest_h)) s_latest_data.tank.tank1_rest_h = (float)t1_rest_h->valuedouble;
            if (t2_rate1h && cJSON_IsNumber(t2_rate1h)) s_latest_data.tank.tank2_rate1h = (float)t2_rate1h->valuedouble;
            if (t2_rate2h && cJSON_IsNumber(t2_rate2h)) s_latest_data.tank.tank2_rate2h = (float)t2_rate2h->valuedouble;
            if (t2_rest_h && cJSON_IsNumber(t2_rest_h)) s_latest_data.tank.tank2_rest_h = (float)t2_rest_h->valuedouble;
            // Aktive Tank-Quelle ("V"/"B"/"S"), fehlt bei älterer Sensorboard-Firmware
            cJSON *s1 = cJSON_GetObjectItem(root, "s1");
            cJSON *s2 = cJSON_GetObjectItem(root, "s2");
            s_latest_data.tank.tank1_src = (cJSON_IsString(s1) && s1->valuestring) ? s1->valuestring[0] : 0;
            s_latest_data.tank.tank2_src = (cJSON_IsString(s2) && s2->valuestring) ? s2->valuestring[0] : 0;
            s_latest_data.tank_topic_rx_us = esp_timer_get_time();
            notify_snapshot = s_latest_data;
            xSemaphoreGive(s_data_mutex);
            topic_handled = true;
            ack_success = true;
        }
    }
    else {
        ESP_LOGW(TAG, "Unbekannter Sensor-Frame: %s", frame_kind);
        sb_emit_event(WOMO_SENSORBOARD_EVENT_INVALID_JSON);
        snprintf(ack_error_buf, sizeof(ack_error_buf), "frame %s not supported", frame_kind);
        ack_error = ack_error_buf;
    }

    // Callback mit dem kompletten Merge-Snapshot
    if (topic_handled && s_data_callback) {
        s_data_callback(&notify_snapshot, s_callback_user_data);
    }

    if (ack_needed) {
        esp_err_t ack_err = sb_send_ack(seq_value, ack_success, ack_label, ack_error);
        if (ack_err != ESP_OK) {
            ESP_LOGW(TAG,
                     "Failed to send ACK for %s (seq=%lu): %s",
                     ack_label,
                     (unsigned long)seq_value,
                     esp_err_to_name(ack_err));
        }
    }

    cJSON_Delete(root);
}

/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * ESP-NOW Sensor-Link – Topic-basierte Kommunikation zum Display
 *
 * Basiert auf archive/firmware-modem modem_modem.c (Stand Feb 2026).
 * Modem-spezifischer Code (LTE, WiFi-AP, USB-CDC, PPP, AT-Kommandos)
 * wurde entfernt.  Alle Sensor-Publisher (bme, hx, gas, bat, tank, imu, ctrl)
 * und die Gas-Verbrauchslogik sind vollständig portiert.
 */

#include "network/espnow_modem.h"

#include "network/espnow_transport.h"
#include "network/ruuvi_ble_scanner.h"
#include "network/bee_ble_scanner.h"
#include "network/gasbee_gatt_cal.h"
#include "network/ota_update.h"
#include "sensors/bno055_sensor.h"
#include "network/wifi/sensor_wifi.h"

#include "cJSON.h"
#include "womo_cfg_sync.h"
#include "driver/gpio.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sensor_config.h"
#include "hal/deep_sleep.h"
#include "hal/power_mode.h"
#include "sensors/bme680_sensor.h"
#include "sensors/gas_source.h"
#include "sensors/ina226_sensor.h"
#include "sensors/analog_sensor.h"
#include "time/time_sync.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

#define TAG "espnow_modem"

// ── Protokollparameter ──────────────────────────────────────────────────
#define MODEM_LINE_MAX                4096
#define MODEM_MAX_PENDING_CMDS        WOMO_SENSOR_MAX_PENDING_CMDS
#define MODEM_COMMAND_TIMEOUT_MS      WOMO_SENSOR_COMMAND_TIMEOUT_MS

// Heartbeat / Handshake Intervalle

// ── Pending Command Tracking ────────────────────────────────────────────
typedef struct {
    bool in_use;
    bool warned;
    uint32_t seq;
    int64_t sent_us;
    char label[32];
} modem_pending_cmd_t;

static modem_pending_cmd_t s_pending[MODEM_MAX_PENDING_CMDS];
static portMUX_TYPE s_pending_lock = portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE s_seq_lock     = portMUX_INITIALIZER_UNLOCKED;
static uint32_t s_tx_seq            = 1;
static uint32_t s_last_rx_seq       = 0;
static uint32_t s_last_ack_seq      = 0;
static int64_t  s_last_ack_time_us  = 0;
static bool     s_display_ready     = false;
static uint32_t s_display_ready_seen = 0;
static TaskHandle_t s_tx_task       = NULL;

// ── Forward-Deklarationen ───────────────────────────────────────────────

static void modem_publish_ctrl(void);
static void modem_publish_imu(void);
static void modem_publish_bat(void);
static void modem_publish_tank(void);
static void modem_publish_tankbee(void);
static void modem_publish_hx(void);
static void modem_publish_gas(void);
static void modem_publish_bme_in(void);
static void modem_publish_bme_out(void);
static void modem_publish_elec(void);
static void modem_publish_cfg(void);
static void modem_publish_all(void);

// ── Hilfsfunktionen ─────────────────────────────────────────────────────

static const char *heading_to_compass(float heading_deg)
{
    static const char *dirs[] = {
        "N", "NNO", "NO", "ONO", "O", "OSO", "SO", "SSO",
        "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
    while (heading_deg < 0.0f) heading_deg += 360.0f;
    while (heading_deg >= 360.0f) heading_deg -= 360.0f;
    int index = (int)((heading_deg + 11.25f) / 22.5f) % 16;
    return dirs[index];
}

static inline int adc_mv_to_percent_cal(int mv, int empty_mv, int full_mv)
{
    // Kanalbezogene Tank-Kalibrierung: EMPTY_MV..FULL_MV => 0..100%
    if (full_mv <= empty_mv) {
        return 0;
    }
    if (mv <= empty_mv) {
        return 0;
    }
    if (mv >= full_mv) {
        return 100;
    }
    return ((mv - empty_mv) * 100) / (full_mv - empty_mv);
}

// Original-Tanksonde (Schaudt LT 45x, 4 Elektroden): mV am ADC -> 0/25/50/75/100 %.
// Je mehr Elektroden eingetaucht sind, desto niedriger die Spannung (s. sensor_config.h).
static int tank_stage_mv_to_percent(int mv, int thr25, int thr50, int thr75, int thr100)
{
    if (mv < thr100) return 100;
    if (mv < thr75)  return 75;
    if (mv < thr50)  return 50;
    if (mv < thr25)  return 25;
    return 0;
}

static bool tank_read_stage(int tank, int *pct_out)
{
    int mv = 0;
    int ch = (tank == 1) ? SENSOR_TANK1_STAGE_ADC_CHANNEL : SENSOR_TANK2_STAGE_ADC_CHANNEL;
    if (analog_read_mv_avg(ch, &mv, 3) != ESP_OK) return false;
    *pct_out = (tank == 1)
        ? tank_stage_mv_to_percent(mv, SENSOR_TANK1_STAGE_25_MV, SENSOR_TANK1_STAGE_50_MV,
                                   SENSOR_TANK1_STAGE_75_MV, SENSOR_TANK1_STAGE_100_MV)
        : tank_stage_mv_to_percent(mv, SENSOR_TANK2_STAGE_25_MV, SENSOR_TANK2_STAGE_50_MV,
                                   SENSOR_TANK2_STAGE_75_MV, SENSOR_TANK2_STAGE_100_MV);
    // Info-Log zum Einmessen der Schwellen (TODO(messung) in sensor_config.h)
    ESP_LOGI(TAG, "TANK-STUFE %s: %d mV -> %d %%", (tank == 1) ? "Frisch" : "Grau", mv, *pct_out);
    return true;
}

typedef struct {
    bool    ok;
    double  pct;     // 0–100
    char    src;     // 'V' Votronic, 'B' TankBee, 'S' Stufensonde
    int64_t ts_us;   // Zeitpunkt der Messung (Basis der Verbrauchsrate)
} tank_reading_t;

// Liest einen Tank (1 = Frisch, 2 = Grau) je nach konfigurierter Quelle (SENSOR_TANKx_SRC).
// AUTO: Votronic → TankBee (zugeordnet, kalibriert, aktuell) → Stufensonde.
// Verbrauchsrate nicht bei 'S': 25-%-Sprünge ergeben keine sinnvolle Rate.
static tank_reading_t tank_read(int tank)
{
    const int src = (tank == 1) ? SENSOR_TANK1_SRC : SENSOR_TANK2_SRC;
    const char *name = (tank == 1) ? "Frisch" : "Grau";
    tank_reading_t r = { .src = 'V', .ts_us = esp_timer_get_time() };
    int mv = 0, pct = 0;
    bool vot_ok = false;

    if (src != SENSOR_TANK_SRC_STAGES) {
        int ch = (tank == 1) ? SENSOR_TANK1_ADC_CHANNEL : SENSOR_TANK2_ADC_CHANNEL;
        int min_mv = (tank == 1) ? SENSOR_TANK1_VOTRONIC_MIN_MV : SENSOR_TANK2_VOTRONIC_MIN_MV;
        vot_ok = (analog_read_mv_avg(ch, &mv, 3) == ESP_OK);

        if (src == SENSOR_TANK_SRC_VOTRONIC || (vot_ok && mv >= min_mv)) {
            r.ok = vot_ok;
            if (vot_ok) {
                r.pct = (tank == 1)
                    ? adc_mv_to_percent_cal(mv, SENSOR_TANK1_EMPTY_MV, SENSOR_TANK1_FULL_MV)
                    : adc_mv_to_percent_cal(mv, SENSOR_TANK2_EMPTY_MV, SENSOR_TANK2_FULL_MV);
                ESP_LOGI(TAG, "TANK-QUELLE %s: Votronic %d mV -> %.0f %%", name, mv, r.pct);
            }
            return r;
        }

        // Votronic fehlt oder Tank leer -> TankBee
        bee_data_t bee;
        if (bee_ble_scanner_get_fresh(tank == 1 ? BEE_SLOT_TANK_FRESH : BEE_SLOT_TANK_GREY, &bee) &&
            bee.level_valid) {
            r.ok    = true;
            r.src   = 'B';
            r.pct   = bee.level_permille / 10.0;
            r.ts_us = bee.timestamp_us;   // neuer Messpunkt nur alle 5 min
            ESP_LOGI(TAG, "TANK-QUELLE %s: TankBee %.1f %%", name, r.pct);
            return r;
        }
        ESP_LOGI(TAG, "TANK-QUELLE %s: Votronic %d mV < %d, keine TankBee -> Stufensonde",
                 name, vot_ok ? mv : -1, min_mv);
    }

    r.src = 'S';
    r.ok  = tank_read_stage(tank, &pct);
    r.pct = pct;
    return r;
}

static int64_t modem_epoch_ms(void)
{
    struct timeval tv;
    if (gettimeofday(&tv, NULL) == 0) {
        return ((int64_t)tv.tv_sec * 1000) + (tv.tv_usec / 1000);
    }
    return esp_timer_get_time() / 1000;
}

static double round2(double v)
{
    return nearbyint(v * 100.0) / 100.0;
}

static double ts_us_to_epoch_ms(int64_t ts_us)
{
    if (ts_us <= 0) {
        return 0.0;
    }
    int64_t now_us = esp_timer_get_time();
    double now_ms  = (double)modem_epoch_ms();
    double delta_ms = (double)(now_us - ts_us) / 1000.0;
    if (delta_ms < 0.0) {
        delta_ms = 0.0;
    }
    return round2(now_ms - delta_ms);
}

// ── Sequence Tracking ───────────────────────────────────────────────────

static uint32_t modem_next_seq(void)
{
    taskENTER_CRITICAL(&s_seq_lock);
    uint32_t seq = s_tx_seq++;
    if (s_tx_seq == 0) {
        s_tx_seq = 1;
    }
    taskEXIT_CRITICAL(&s_seq_lock);
    return seq == 0 ? modem_next_seq() : seq;
}

static void modem_record_rx_seq(uint32_t seq)
{
    if (seq == 0) return;
    taskENTER_CRITICAL(&s_seq_lock);
    s_last_rx_seq = seq;
    taskEXIT_CRITICAL(&s_seq_lock);
}

// ── Pending Command Management ──────────────────────────────────────────

static bool modem_register_pending(uint32_t seq, const char *label)
{
    taskENTER_CRITICAL(&s_pending_lock);
    for (size_t i = 0; i < MODEM_MAX_PENDING_CMDS; ++i) {
        if (!s_pending[i].in_use) {
            s_pending[i].in_use  = true;
            s_pending[i].warned  = false;
            s_pending[i].seq     = seq;
            s_pending[i].sent_us = esp_timer_get_time();
            strlcpy(s_pending[i].label, label ? label : "?", sizeof(s_pending[i].label));
            taskEXIT_CRITICAL(&s_pending_lock);
            return true;
        }
    }
    taskEXIT_CRITICAL(&s_pending_lock);
    ESP_LOGW(TAG, "No pending slot for seq=%u label=%s", (unsigned)seq, label ? label : "?");
    return false;
}

static void modem_resolve_pending(uint32_t seq, bool success, const char *cmd, const char *err_str)
{
    taskENTER_CRITICAL(&s_pending_lock);
    for (size_t i = 0; i < MODEM_MAX_PENDING_CMDS; ++i) {
        if (s_pending[i].in_use && s_pending[i].seq == seq) {
            s_pending[i].in_use = false;
            taskEXIT_CRITICAL(&s_pending_lock);
            if (success) {
                ESP_LOGI(TAG, "ACK OK seq=%u cmd=%s", (unsigned)seq, cmd ? cmd : s_pending[i].label);
            } else {
                ESP_LOGW(TAG, "ACK FAIL seq=%u cmd=%s err=%s", (unsigned)seq, cmd ? cmd : "?", err_str ? err_str : "?");
            }
            return;
        }
    }
    taskEXIT_CRITICAL(&s_pending_lock);
}

static void modem_check_command_timeouts(void)
{
    int64_t now = esp_timer_get_time();
    taskENTER_CRITICAL(&s_pending_lock);
    for (size_t i = 0; i < MODEM_MAX_PENDING_CMDS; ++i) {
        if (s_pending[i].in_use) {
            int64_t age_ms = (now - s_pending[i].sent_us) / 1000;
            if (age_ms > MODEM_COMMAND_TIMEOUT_MS) {
                if (!s_pending[i].warned) {
                    s_pending[i].warned = true;
                    taskEXIT_CRITICAL(&s_pending_lock);
                    ESP_LOGW(TAG, "CMD timeout seq=%u label=%s (%lld ms)",
                             (unsigned)s_pending[i].seq, s_pending[i].label, (long long)age_ms);
                    taskENTER_CRITICAL(&s_pending_lock);
                }
                if (age_ms > MODEM_COMMAND_TIMEOUT_MS * 3) {
                    s_pending[i].in_use = false;
                }
            }
        }
    }
    taskEXIT_CRITICAL(&s_pending_lock);
}

// ── Frame Senden ────────────────────────────────────────────────────────

static esp_err_t modem_send_frame(const char *label, cJSON *payload, bool need_ack)
{
    if (!payload) return ESP_ERR_INVALID_STATE;

    uint32_t seq = modem_next_seq();
    cJSON_AddNumberToObject(payload, "seq", seq);
    if (need_ack) {
        cJSON_AddBoolToObject(payload, "need_ack", true);
    }

    char *json = cJSON_PrintUnformatted(payload);
    if (!json) return ESP_ERR_NO_MEM;

    size_t len = strlen(json);
    esp_err_t err = espnow_transport_send(json, len);
    cJSON_free(json);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "TX %s seq=%u fehlgeschlagen: %s", label, (unsigned)seq, esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "TX %s seq=%u len=%u", label, (unsigned)seq, (unsigned)len);

    if (need_ack) {
        modem_register_pending(seq, label);
    }
    return ESP_OK;
}

static esp_err_t modem_send_ack(uint32_t ack_seq, bool success, const char *label, const char *error)
{
    cJSON *root = cJSON_CreateObject();
    if (!root) return ESP_ERR_NO_MEM;
    cJSON_AddStringToObject(root, "type", "cmd_ack");
    cJSON_AddNumberToObject(root, "ack_seq", ack_seq);
    cJSON_AddStringToObject(root, "status", success ? "ok" : "error");
    if (label && label[0]) cJSON_AddStringToObject(root, "cmd", label);
    if (!success && error && error[0]) cJSON_AddStringToObject(root, "err", error);
    esp_err_t err = modem_send_frame("ack", root, false);
    cJSON_Delete(root);
    return err;
}

// ── WiFi Passwort-Anfrage ans Display ─────────────────────────────────
esp_err_t espnow_modem_request_wifi_pass(void)
{
    ESP_LOGI(TAG, "→ Frage Display nach WiFi-Passwort...");
    cJSON *root = cJSON_CreateObject();
    if (!root) return ESP_ERR_NO_MEM;
    cJSON_AddStringToObject(root, "type", "wifi_pass_request");
    cJSON_AddStringToObject(root, "cmd", "wifi_pass_request");
    esp_err_t err = modem_send_frame("wifi_pass_request", root, true);
    cJSON_Delete(root);
    return err;
}

// Void-Wrapper für den Auth-Failure-Callback (erwartet void(void))
static void modem_wifi_auth_fail_cb(void)
{
    espnow_modem_request_wifi_pass();
}


// ── ACK Handling ────────────────────────────────────────────────────────

static void modem_handle_ack_packet(const cJSON *root)
{
    const cJSON *ack_seq_obj = cJSON_GetObjectItem(root, "ack_seq");
    if (!cJSON_IsNumber(ack_seq_obj)) return;
    uint32_t ack_seq = (uint32_t)ack_seq_obj->valuedouble;

    const cJSON *status = cJSON_GetObjectItem(root, "status");
    const char *status_str = (cJSON_IsString(status) && status->valuestring) ? status->valuestring : "ok";
    bool success = (strcmp(status_str, "ok") == 0);
    const cJSON *cmd = cJSON_GetObjectItem(root, "cmd");
    const char *cmd_str = (cJSON_IsString(cmd) && cmd->valuestring) ? cmd->valuestring : NULL;
    const cJSON *err = cJSON_GetObjectItem(root, "err");
    const char *err_str = (cJSON_IsString(err) && err->valuestring) ? err->valuestring : NULL;

    modem_resolve_pending(ack_seq, success, cmd_str, err_str);

    taskENTER_CRITICAL(&s_seq_lock);
    s_last_ack_seq     = ack_seq;
    s_last_ack_time_us = esp_timer_get_time();
    taskEXIT_CRITICAL(&s_seq_lock);
}

static void modem_handle_display_ready(void)
{
    s_display_ready = true;
    s_display_ready_seen++;
    ESP_LOGI(TAG, "Display bereit (count=%u)", (unsigned)s_display_ready_seen);
    ota_update_confirm();   // frisch per OTA installiert → Image gilt als gut (kein Rollback)
    modem_publish_all();
}

// Alle Topics sofort einmal senden (Display bereit, Ende des Eco-Modus)
static void modem_publish_all(void)
{
    ESP_LOGI(TAG, "Sende alle Sensor-Daten...");
    modem_publish_ctrl();
    vTaskDelay(pdMS_TO_TICKS(20));
    modem_publish_imu();
    vTaskDelay(pdMS_TO_TICKS(20));
    modem_publish_bat();
    vTaskDelay(pdMS_TO_TICKS(20));
    modem_publish_tank();
    vTaskDelay(pdMS_TO_TICKS(20));
    modem_publish_tankbee();
    vTaskDelay(pdMS_TO_TICKS(20));
    modem_publish_hx();
    vTaskDelay(pdMS_TO_TICKS(20));
    modem_publish_gas();
    vTaskDelay(pdMS_TO_TICKS(20));
    modem_publish_bme_in();
    vTaskDelay(pdMS_TO_TICKS(20));
    modem_publish_bme_out();
    vTaskDelay(pdMS_TO_TICKS(20));
    modem_publish_elec();
    vTaskDelay(pdMS_TO_TICKS(20));
    modem_publish_cfg();
    ESP_LOGI(TAG, "Alle Sensor-Daten gesendet");
}

// ── Power / GPIO ────────────────────────────────────────────────────────

static bool s_radio_on = false;
static bool s_pwr_on_state = true;   /* kommandierter 12V-Zustand; Boot=EIN (pwr_12v_on_early) */
static int64_t s_pwr_pulse_us = 0;  /* Zeitpunkt des letzten Relais-Pulses (Grace für 12V-Sense) */
static bool s_power_gpio_inited = false;
static volatile bool s_shutdown_pending = false;

// Gas-Verbrauchsstate (mit NVS-Persistenz)
typedef struct {
    double last_net_a;
    double last_net_b;
    int64_t last_ts_us;     // Laufzeit (esp_timer) – nur innerhalb eines Boots gültig
    double rate1h;
    double rate2h;
    float ref_full_a;   // Gewicht bei Flaschenwechsel Kanal A (0 = nicht gesetzt → Fallback auf TARE)
    float ref_full_b;   // Gewicht bei Flaschenwechsel Kanal B (0 = nicht gesetzt → Fallback auf TARE)
    int64_t last_epoch_s;   // Uhrzeit (UTC) von last_net_a/b, 0 = unbekannt – für Lücken über Neustarts
    int32_t last_src;       // gas_src_t von last_net_a/b
} gas_state_t;

// Altes NVS-Layout (bis 2026-10) – wird beim Laden migriert
typedef struct {
    double last_net_a;
    double last_net_b;
    int64_t last_ts_us;
    double rate1h;
    double rate2h;
    float ref_full_a;
    float ref_full_b;
} gas_state_v1_t;

static gas_state_t s_gas_state = {0};
static bool s_gas_gap_pending = false;  // erster Messwert nach Boot → Lücke seit NVS-Stand auswerten
static int s_gas_active_override = SENSOR_GAS_ACTIVE_DEFAULT; // -1 = auto
static bool s_ref_pending_a = false;  // nächste HX711-Messung als Voll-Referenz A speichern
static bool s_ref_pending_b = false;  // nächste HX711-Messung als Voll-Referenz B speichern

#define GAS_NVS_NAMESPACE "gas_state"
#define GAS_NVS_KEY       "gas"

static void gas_state_load_from_nvs(void)
{
    nvs_handle_t handle;
    if (nvs_open(GAS_NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) return;
    size_t size = 0;
    if (nvs_get_blob(handle, GAS_NVS_KEY, NULL, &size) == ESP_OK) {
        if (size == sizeof(gas_state_t)) {
            nvs_get_blob(handle, GAS_NVS_KEY, &s_gas_state, &size);
        } else if (size == sizeof(gas_state_v1_t)) {
            // Altes Layout ohne Uhrzeit: Raten + Voll-Referenzen übernehmen
            gas_state_v1_t v1 = {0};
            if (nvs_get_blob(handle, GAS_NVS_KEY, &v1, &size) == ESP_OK) {
                s_gas_state = (gas_state_t){
                    .last_net_a = v1.last_net_a, .last_net_b = v1.last_net_b,
                    .rate1h = v1.rate1h, .rate2h = v1.rate2h,
                    .ref_full_a = v1.ref_full_a, .ref_full_b = v1.ref_full_b,
                };
                ESP_LOGI(TAG, "Gas-State aus altem NVS-Layout migriert");
            }
        }
    }
    nvs_close(handle);
    // Laufzeit-Zeitstempel stammt aus dem vorigen Boot → unbrauchbar
    s_gas_state.last_ts_us = 0;
    s_gas_gap_pending = true;
}

static void gas_state_save_to_nvs(void)
{
    nvs_handle_t handle;
    if (nvs_open(GAS_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return;
    nvs_set_blob(handle, GAS_NVS_KEY, &s_gas_state, sizeof(gas_state_t));
    nvs_commit(handle);
    nvs_close(handle);
}

// Laufzeit-Zeitstempel → Uhrzeit (UTC, s); 0 wenn die Systemzeit (RTC/NTP) nicht gültig ist
static int64_t gas_ts_to_epoch_s(int64_t ts_us)
{
    time_sync_status_t st;
    if (ts_us <= 0 || time_sync_get_status(&st) != ESP_OK || !st.system_time_valid) return 0;
    return (int64_t)(ts_us_to_epoch_ms(ts_us) / 1000.0);
}

// Erster Messwert nach dem Boot: mittleren Verbrauch über die Ausschalt-Lücke bilden.
// Setzt in jedem Fall die neue Basis und speichert den State.
static void gas_bridge_gap(gas_src_t src, int active, double net_a, double net_b,
                           int64_t ts_us, int64_t epoch_s)
{
    const int64_t dt = epoch_s - s_gas_state.last_epoch_s;
    const double d_a = net_a - s_gas_state.last_net_a;
    const double d_b = net_b - s_gas_state.last_net_b;
    const double d_active = (active == 0) ? d_a : (active == 1) ? d_b : (d_a + d_b);

    const char *why = NULL;
    if (s_gas_state.last_epoch_s <= 0)              why = "kein gespeicherter Zeitstempel";
    else if (epoch_s <= 0)                          why = "Uhrzeit ungültig";
    else if (s_gas_state.last_src != (int32_t)src)  why = "andere Gas-Quelle";
    else if (dt < 0)                                why = "Uhrzeit inkonsistent";
    else if (dt < SENSOR_GAS_RATE_MIN_DT_SEC)       why = NULL;  // kurzer Neustart: Raten behalten
    else if (dt > SENSOR_GAS_GAP_MAX_S)             why = "Lücke zu lang";
    else if (d_active > -SENSOR_GAS_ACTIVE_EPS_KG)  why = "kein Verbrauch / Gewicht gestiegen";

    if (why) {
        ESP_LOGI(TAG, "Gas-Lücke nicht überbrückt (%s, dt=%lld s): Raten zurückgesetzt",
                 why, (long long)dt);
        s_gas_state.rate1h = 0.0;
        s_gas_state.rate2h = 0.0;
    } else if (dt >= SENSOR_GAS_RATE_MIN_DT_SEC) {
        // Mittelwert über Stunden → direkt als Rate übernehmen, nicht per EMA verdünnen
        double rate = (-d_active) / (double)dt * 3600.0;
        s_gas_state.rate1h = rate;
        s_gas_state.rate2h = rate;
        ESP_LOGI(TAG, "Gas-Lücke %.1f h überbrückt: %.2f kg → %.3f kg/h",
                 (double)dt / 3600.0, -d_active, rate);
    }

    s_gas_state.last_net_a   = net_a;
    s_gas_state.last_net_b   = net_b;
    s_gas_state.last_ts_us   = ts_us;
    s_gas_state.last_epoch_s = epoch_s;
    s_gas_state.last_src     = (int32_t)src;
    gas_state_save_to_nvs();
}

// Tank-Verbrauchsstate (mit NVS-Persistenz)
// Frischwasser: Verbrauch → rest_h = wie lange hält der Vorrat
// Grauwasser: Füllrate → rest_h = wie lange bis voll
typedef struct {
    double last_liters;      // Letzter Füllstand in Litern
    int64_t last_ts_us;      // Zeitstempel der letzten Messung
    double rate1h;           // L/h über 1h Fenster (negativ=Verbrauch, positiv=Füllung)
    double rate2h;           // L/h über 2h Fenster
} tank_state_t;

static tank_state_t s_tank1_state = {0}; // Frischwasser (100L)
static tank_state_t s_tank2_state = {0}; // Grauwasser (92L)

#define TANK_NVS_NAMESPACE "tank_state"
#define TANK1_NVS_KEY "tank1"
#define TANK2_NVS_KEY "tank2"

static void tank_state_load_from_nvs(void)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(TANK_NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return;
    }

    size_t size = sizeof(tank_state_t);
    nvs_get_blob(handle, TANK1_NVS_KEY, &s_tank1_state, &size);
    size = sizeof(tank_state_t);
    nvs_get_blob(handle, TANK2_NVS_KEY, &s_tank2_state, &size);
    nvs_close(handle);
    // Laufzeit-Zeitstempel stammt aus dem vorigen Boot → erster Messwert wird neue Basis,
    // sonst bleibt die Rate eingefroren, bis die Laufzeit den alten Wert überholt
    s_tank1_state.last_ts_us = 0;
    s_tank2_state.last_ts_us = 0;
}

static void tank_state_save_to_nvs(void)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(TANK_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return;
    }

    nvs_set_blob(handle, TANK1_NVS_KEY, &s_tank1_state, sizeof(tank_state_t));
    nvs_set_blob(handle, TANK2_NVS_KEY, &s_tank2_state, sizeof(tank_state_t));
    nvs_commit(handle);
    nvs_close(handle);
}

static void modem_power_gpio_init(void)
{
    if (s_power_gpio_inited) return;

    gpio_config_t out_cfg = {
        .pin_bit_mask = BIT64(SENSOR_PWR_12V_ON_GPIO) | BIT64(SENSOR_PWR_12V_OFF_GPIO),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&out_cfg);
    gpio_set_level(SENSOR_PWR_12V_ON_GPIO, 0);
    gpio_set_level(SENSOR_PWR_12V_OFF_GPIO, 0);

    gpio_config_t in_cfg = {
        .pin_bit_mask = BIT64(SENSOR_PWR_12V_SENSE_GPIO) | BIT64(SENSOR_AC_SENSE_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&in_cfg);

    s_power_gpio_inited = true;
}

static bool modem_read_gpio_level(gpio_num_t gpio, bool fallback)
{
    if (!s_power_gpio_inited) modem_power_gpio_init();
    int level = gpio_get_level(gpio);
    return (level < 0) ? fallback : (level != 0);
}

// 12V-Sense (GPIO14) lesen und Polarität anwenden.
static bool modem_read_12v_sense(void)
{
    bool pin_high = modem_read_gpio_level(SENSOR_PWR_12V_SENSE_GPIO, false);
#if SENSOR_PWR_12V_SENSE_ACTIVE_HIGH
    return pin_high;
#else
    return !pin_high;
#endif
}

// Quelle für das ctrl-Feld `pwr_on`:
//  - 12V-Sense aktiv: meldet den an GPIO14 GEMESSENEN Bordnetzzustand, damit der
//    Display-Button die Realität zeigt. In der Grace-Zeit direkt nach einem
//    Relais-Puls wird noch der kommandierte Zustand gemeldet, bis die 12V-Schiene
//    eingeschwungen ist.
//  - 12V-Sense deaktiviert: reines Soft-Flag (nur der zuletzt kommandierte Zustand).
static bool modem_board_power_on(void)
{
#if SENSOR_PWR_12V_SENSE_ENABLE
    int64_t since_pulse = esp_timer_get_time() - s_pwr_pulse_us;
    if (s_pwr_pulse_us != 0 && since_pulse < (int64_t)SENSOR_PWR_12V_SENSE_GRACE_MS * 1000) {
        return s_pwr_on_state;
    }
    bool sense = modem_read_12v_sense();
    if (sense != s_pwr_on_state) {
        ESP_LOGW(TAG, "12V-Sense: kommandiert=%d, gemessen=%d (GPIO%d) -> uebernehme Messung",
                 (int)s_pwr_on_state, (int)sense, SENSOR_PWR_12V_SENSE_GPIO);
        s_pwr_on_state = sense;  // Realität übernehmen (auch für Radio-Gate)
    }
    return sense;
#else
    return s_pwr_on_state;
#endif
}

static bool modem_ac_present(void)
{
    return modem_read_gpio_level(SENSOR_AC_SENSE_GPIO, false);
}

// 12V Bordnetz ein-/ausschalten per GPIO-Puls (bistabiles Relais)
static esp_err_t modem_set_12v_power(bool enable)
{
    if (!s_power_gpio_inited) modem_power_gpio_init();
    gpio_num_t pin = enable ? SENSOR_PWR_12V_ON_GPIO : SENSOR_PWR_12V_OFF_GPIO;
    gpio_set_level(pin, 1);
    vTaskDelay(pdMS_TO_TICKS(SENSOR_PWR_12V_PULSE_MS));  // Puls für bistabiles Relais
    gpio_set_level(pin, 0);
    s_pwr_pulse_us = esp_timer_get_time();  // Grace-Zeit für 12V-Sense beginnt jetzt

    // Bei 12V AUS wird Radio zwangsläufig abgeschaltet
    if (!enable && s_radio_on) {
        s_radio_on = false;
        ESP_LOGI(TAG, "Radio forced off (12V disabled)");
    }

    ESP_LOGI(TAG, "12V power %s (GPIO%d pulsed)", enable ? "ON" : "OFF", (int)pin);
    return ESP_OK;
}

// Radio/Multimedia ein-/ausschalten (nur wenn 12V aktiv)
static esp_err_t modem_set_radio(bool enable)
{
    if (enable && !modem_board_power_on()) {
        ESP_LOGW(TAG, "Radio ON rejected: 12V not active");
        return ESP_ERR_INVALID_STATE;
    }
    s_radio_on = enable;
    gpio_set_level(SENSOR_MULTIMEDIA_PWR_GPIO, enable ? 1 : 0); /* N-MOSFET: HIGH=EIN, LOW=AUS */
    ESP_LOGI(TAG, "Radio %s (GPIO%d=%d)", enable ? "ON" : "OFF", SENSOR_MULTIMEDIA_PWR_GPIO, enable ? 1 : 0);
    return ESP_OK;
}

// ── Topic Publishers ────────────────────────────────────────────────────

static volatile bool s_ctrl_immediate = false;
/* Erst nach dem Einrichten aller Sensoren (Ende app_main) Topics senden. Nach dem OTA-Neustart
 * läuft das Display schon und sein hb kommt sofort – vorher stürzte modem_publish_all() ab,
 * weil der Ruuvi-Scanner noch keinen Mutex hatte (Core Dump 1.1.6, 2026-12-08). */
static volatile bool s_sensors_ready = false;
static volatile bool s_ruuvi_scan_requested = false;
static volatile bool s_bee_scan_requested[BEE_KIND_COUNT] = {false};
static volatile bool s_bee_scan_cfg_only[BEE_KIND_COUNT] = {false};   // nur Bees im Konfigurationsmodus (Einrichten)

// Kalibrier-Sitzung je Flasche (Display-Assistent): solange aktiv gilt die Flasche als nc
// (kein Alarm durch leere Waage / Referenzgewicht) und die Verbrauchsrate ruht.
// 0 = keine Sitzung, sonst Ablaufzeitpunkt (esp_timer, µs) als Sicherheitsgrenze.
static int64_t s_gas_cal_until_us[2] = {0, 0};

static bool gas_cal_active(int slot)
{
    int64_t until = s_gas_cal_until_us[slot];
    return until != 0 && esp_timer_get_time() < until;
}

// Ergebnis eines GATT-Kalibrierschritts → Frame gasbee_cal_result (Versand im TX-Task)
static portMUX_TYPE s_cal_res_lock = portMUX_INITIALIZER_UNLOCKED;
static bool s_cal_res_pending = false;
static gasbee_cal_step_t s_cal_res_step;
static int s_cal_res_code;

static void gasbee_cal_report(gasbee_cal_step_t step, int result, void *arg)
{
    (void)arg;
    taskENTER_CRITICAL(&s_cal_res_lock);
    s_cal_res_step    = step;
    s_cal_res_code    = result;
    s_cal_res_pending = true;
    taskEXIT_CRITICAL(&s_cal_res_lock);
}

static void modem_publish_ctrl(void)
{
    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    cJSON_AddStringToObject(root, "type", "ctrl");
    cJSON_AddBoolToObject(root, "pwr_on", modem_board_power_on());
    cJSON_AddBoolToObject(root, "radio_on", s_radio_on);
    cJSON_AddBoolToObject(root, "ac_present", modem_ac_present());
    if (power_mode_is_eco()) {
        cJSON_AddBoolToObject(root, "eco", true);   // nur wenn aktiv (Frame-Größe, s. wifi_trial)
    }

    // RTC-Batteriestatus
    time_sync_status_t ts_status = {0};
    if (time_sync_get_status(&ts_status) == ESP_OK) {
        cJSON_AddBoolToObject(root, "rtc_bat_low",      ts_status.rtc_battery_low);
        cJSON_AddBoolToObject(root, "rtc_bat_switched", ts_status.rtc_bat_switched);
    }

    // WLAN-Verbindung des Sensorboards (Anzeige im Display, Einstellungen > AP)
    char ssid[33] = "";
    int8_t rssi = 0;
    if (sensor_wifi_get_ap_info(ssid, sizeof(ssid), &rssi)) {
        cJSON_AddNumberToObject(root, "rssi", rssi);
    }
    cJSON_AddStringToObject(root, "ssid", ssid);
    if (sensor_wifi_is_trial_active()) {
        cJSON_AddBoolToObject(root, "wifi_trial", true);
    }

    // Diagnose-Felder (ehemals hb-Topic)
    int64_t now_us = esp_timer_get_time();
    cJSON_AddNumberToObject(root, "uptime", round2((double)now_us / 1000000.0));
    uint32_t heap_free = esp_get_free_heap_size();
    cJSON_AddNumberToObject(root, "heap",   (double)heap_free);

    // TODO(debug, Ruuvi-Fehlersuche 2026-08): Nach Abschluss entfernen.
    // Prüft ob "irgendwann gar keine RUUVIs mehr" auf ein Speicherleck
    // zurückgeht (min_free_heap fällt nur, zeigt ein Leck sofort).
    ESP_LOGI(TAG, "Heap: frei=%lu Byte  min_je_frei=%lu Byte",
             (unsigned long)heap_free, (unsigned long)esp_get_minimum_free_heap_size());

    modem_send_frame("ctrl", root, false);
    cJSON_Delete(root);
}

// Prüfsumme der tatsächlich genutzten GasBee-/TankBee-/Ruuvi-Zuordnung (womo_cfg_sync.h).
// Das Display vergleicht mit seiner Zuordnung und sendet bei Abweichung neu.
static void modem_publish_cfg(void)
{
    womo_cfg_mac_t slots[WOMO_CFG_SLOT_COUNT] = {0};
    slots[WOMO_CFG_GASBEE_A].active      = bee_ble_scanner_get_filter(BEE_SLOT_GAS_A, slots[WOMO_CFG_GASBEE_A].mac);
    slots[WOMO_CFG_GASBEE_B].active      = bee_ble_scanner_get_filter(BEE_SLOT_GAS_B, slots[WOMO_CFG_GASBEE_B].mac);
    for (int i = 0; i < BEE_TANK_SLOTS; i++) {
        womo_cfg_mac_t *t = &slots[WOMO_CFG_TANKBEE_FRESH + i];
        t->active = bee_ble_scanner_get_filter((bee_slot_t)(BEE_SLOT_TANK_FRESH + i), t->mac);
    }
    slots[WOMO_CFG_RUUVI_INDOOR].active  = ruuvi_ble_scanner_get_filter(false, slots[WOMO_CFG_RUUVI_INDOOR].mac);
    slots[WOMO_CFG_RUUVI_OUTDOOR].active = ruuvi_ble_scanner_get_filter(true, slots[WOMO_CFG_RUUVI_OUTDOOR].mac);
    // Inaktive Slots: Getter hat mac nicht beschrieben, Nullen bleiben (CRC ignoriert sie ohnehin)

    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    cJSON_AddStringToObject(root, "type", "cfg");
    cJSON_AddNumberToObject(root, "crc", (double)womo_cfg_crc(slots));
    cJSON_AddStringToObject(root, "fw", ota_update_running_version());   // OTA-Vergleich im Display
    cJSON_AddStringToObject(root, "rst", deep_sleep_reset_reason_code()); // Startgrund (Diagnose im Display)
    modem_send_frame("cfg", root, false);
    cJSON_Delete(root);
}

static void modem_publish_imu(void)
{
    bno055_imu_snapshot_t imu = {0};
    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    cJSON_AddStringToObject(root, "type", "imu");

    if (bno055_imu_get_snapshot(&imu) && imu.valid) {
        cJSON_AddNumberToObject(root, "yaw_deg", round2(imu.yaw_deg));
        cJSON_AddNumberToObject(root, "pitch_deg", round2(imu.pitch_deg));
        cJSON_AddNumberToObject(root, "roll_deg", round2(imu.roll_deg));
        cJSON_AddStringToObject(root, "hdg", heading_to_compass(imu.yaw_deg));
        cJSON *cal = cJSON_CreateObject();
        cJSON_AddNumberToObject(cal, "sys", imu.cal_sys);
        cJSON_AddNumberToObject(cal, "gyro", imu.cal_gyro);
        cJSON_AddNumberToObject(cal, "acc", imu.cal_accel);
        cJSON_AddNumberToObject(cal, "mag", imu.cal_mag);
        cJSON_AddItemToObject(root, "cal", cal);
        cJSON_AddBoolToObject(root, "calibrated", imu.calibrated);
        cJSON_AddNumberToObject(root, "ts", ts_us_to_epoch_ms(imu.timestamp_us));
    } else {
        cJSON_AddNumberToObject(root, "yaw_deg", 0.0);
        cJSON_AddNumberToObject(root, "pitch_deg", 0.0);
        cJSON_AddNumberToObject(root, "roll_deg", 0.0);
        cJSON_AddStringToObject(root, "hdg", "N");
        cJSON *cal = cJSON_CreateObject();
        cJSON_AddNumberToObject(cal, "sys", 0);
        cJSON_AddNumberToObject(cal, "gyro", 0);
        cJSON_AddNumberToObject(cal, "acc", 0);
        cJSON_AddNumberToObject(cal, "mag", 0);
        cJSON_AddItemToObject(root, "cal", cal);
        cJSON_AddBoolToObject(root, "calibrated", false);
    }
    modem_send_frame("imu", root, false);
    cJSON_Delete(root);
}

static void modem_publish_bme_in(void)
{
    bme680_snapshot_t bme = {0};
    bme680_app_get_snapshot(&bme);
    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    cJSON_AddStringToObject(root, "type", "bme_in");
    if (bme.indoor.valid) {
        const char *chip = bme.indoor.chip == BME_CHIP_BME680 ? "bme680" :
                           bme.indoor.chip == BME_CHIP_BME280 ? "bme280" :
                           bme.indoor.chip == BME_CHIP_BME260 ? "bme260" : "unknown";
        cJSON_AddStringToObject(root, "chip", chip);
        cJSON_AddNumberToObject(root, "addr", bme.indoor_addr);
        cJSON_AddNumberToObject(root, "temp_c", round2(bme.indoor.temperature_c));
        cJSON_AddNumberToObject(root, "rh_pct", round2(bme.indoor.humidity_pct));
        cJSON_AddNumberToObject(root, "press_hpa", round2(bme.indoor.pressure_hpa));
        if (bme.indoor.gas_valid)
            cJSON_AddNumberToObject(root, "gas_kohm", round2(bme.indoor.gas_kohm));
        if (bme.indoor.iaq_valid) {
            cJSON_AddNumberToObject(root, "iaq", round2(bme.indoor.iaq));
            cJSON_AddNumberToObject(root, "iaq_acc", bme.indoor.iaq_accuracy);
            cJSON_AddNumberToObject(root, "eco2_ppm", round2(bme.indoor.eco2_ppm));
            cJSON_AddNumberToObject(root, "bvoc_ppm", round2(bme.indoor.bvoc_ppm));
        }
        cJSON_AddNumberToObject(root, "ts", ts_us_to_epoch_ms(bme.indoor.timestamp_us));
    } else {
        // Kein Kabel-Sensor → Ruuvi Innen-Tag als Fallback
        ruuvi_snapshot_t ruuvi = {0};
        ruuvi_ble_scanner_get_indoor(&ruuvi);
        if (ruuvi.valid) {
            cJSON_AddStringToObject(root, "chip", "ruuvi");
            cJSON_AddNumberToObject(root, "temp_c",    round2(ruuvi.temp_c));
            cJSON_AddNumberToObject(root, "rh_pct",    round2(ruuvi.humidity_pct));
            cJSON_AddNumberToObject(root, "press_hpa", round2(ruuvi.pressure_hpa));
            cJSON_AddBoolToObject(root, "press", ruuvi.has_pressure);   /* misst der Tag selbst Druck? */
            if (ruuvi.battery_valid)
                cJSON_AddNumberToObject(root, "batt_mv", ruuvi.battery_mv);
            cJSON_AddNumberToObject(root, "ts",        ts_us_to_epoch_ms(ruuvi.timestamp_us));
        } else {
            cJSON_AddNumberToObject(root, "temp_c",    0.0);
            cJSON_AddNumberToObject(root, "rh_pct",    0.0);
            cJSON_AddNumberToObject(root, "press_hpa", 0.0);
        }
    }
    modem_send_frame("bme_in", root, false);
    cJSON_Delete(root);
}

static void modem_publish_bme_out(void)
{
    bme680_snapshot_t bme = {0};
    bme680_app_get_snapshot(&bme);
    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    cJSON_AddStringToObject(root, "type", "bme_out");
    if (bme.outdoor.valid) {
        const char *chip = bme.outdoor.chip == BME_CHIP_BME680 ? "bme680" :
                           bme.outdoor.chip == BME_CHIP_BME280 ? "bme280" :
                           bme.outdoor.chip == BME_CHIP_BME260 ? "bme260" : "unknown";
        cJSON_AddStringToObject(root, "chip", chip);
        cJSON_AddNumberToObject(root, "addr", bme.outdoor_addr);
        cJSON_AddNumberToObject(root, "temp_c", round2(bme.outdoor.temperature_c));
        cJSON_AddNumberToObject(root, "rh_pct", round2(bme.outdoor.humidity_pct));
        cJSON_AddNumberToObject(root, "press_hpa", round2(bme.outdoor.pressure_hpa));

        // Luftdruck-Trend: bevorzugt 3h, Fallback 1h
        bool have_trend = false;
        bme680_pressure_trend_t trend_state = BME680_TREND_STEADY;
        float trend_hpa_h = 0.0f;
        if (bme.outdoor.press_trend_3h_valid) {
            trend_state = bme.outdoor.press_trend_3h_state;
            trend_hpa_h = bme.outdoor.press_trend_3h_hpa_h;
            have_trend = true;
            if (bme.outdoor.press_trend_1h_valid) {
                bool t3_rising  = (trend_state == BME680_TREND_RISING || trend_state == BME680_TREND_RISING_FAST);
                bool t3_falling = (trend_state == BME680_TREND_FALLING || trend_state == BME680_TREND_FALLING_FAST);
                bme680_pressure_trend_t s1h = bme.outdoor.press_trend_1h_state;
                bool t1_rising  = (s1h == BME680_TREND_RISING || s1h == BME680_TREND_RISING_FAST);
                bool t1_falling = (s1h == BME680_TREND_FALLING || s1h == BME680_TREND_FALLING_FAST);
                if ((t3_rising && !t1_rising) || (t3_falling && !t1_falling)) {
                    trend_state = s1h;
                    trend_hpa_h = bme.outdoor.press_trend_1h_hpa_h;
                }
            }
        } else if (bme.outdoor.press_trend_1h_valid) {
            trend_state = bme.outdoor.press_trend_1h_state;
            trend_hpa_h = bme.outdoor.press_trend_1h_hpa_h;
            have_trend = true;
        }
        if (have_trend) {
            const char *s = "steady";
            switch (trend_state) {
                case BME680_TREND_FALLING_FAST: s = "fall_fast"; break;
                case BME680_TREND_FALLING:      s = "fall_slow"; break;
                case BME680_TREND_STEADY:       s = "steady";    break;
                case BME680_TREND_RISING:       s = "rise_slow"; break;
                case BME680_TREND_RISING_FAST:  s = "rise_fast"; break;
            }
            cJSON_AddStringToObject(root, "press_trend_state", s);
            cJSON_AddNumberToObject(root, "press_trend_hpa_h", round2(trend_hpa_h));
        }
        if (bme.outdoor.gas_valid)
            cJSON_AddNumberToObject(root, "gas_kohm", round2(bme.outdoor.gas_kohm));
        cJSON_AddNumberToObject(root, "ts", ts_us_to_epoch_ms(bme.outdoor.timestamp_us));
    } else {
        // Kein Kabel-Sensor → Ruuvi Außen-Tag als Fallback
        ruuvi_snapshot_t ruuvi = {0};
        ruuvi_ble_scanner_get_outdoor(&ruuvi);
        if (ruuvi.valid) {
            cJSON_AddStringToObject(root, "chip", "ruuvi");
            cJSON_AddNumberToObject(root, "temp_c", round2(ruuvi.temp_c));
            cJSON_AddNumberToObject(root, "rh_pct", round2(ruuvi.humidity_pct));
            /* Misst der Tag selbst Druck? Sonst ist press_hpa unten der Innendruck */
            cJSON_AddBoolToObject(root, "press", ruuvi.has_pressure);
            if (ruuvi.has_pressure) {
                cJSON_AddNumberToObject(root, "press_hpa", round2(ruuvi.pressure_hpa));
            } else {
                // Außen-Tag ohne Drucksensor (z. B. Pro 3in1) → Druck vom Innensensor
                if (bme.indoor.valid) {
                    cJSON_AddNumberToObject(root, "press_hpa", round2(bme.indoor.pressure_hpa));
                } else {
                    ruuvi_snapshot_t ruuvi_in = {0};
                    ruuvi_ble_scanner_get_indoor(&ruuvi_in);
                    if (ruuvi_in.valid && ruuvi_in.has_pressure)
                        cJSON_AddNumberToObject(root, "press_hpa", round2(ruuvi_in.pressure_hpa));
                }
            }
            if (ruuvi.battery_valid)
                cJSON_AddNumberToObject(root, "batt_mv", ruuvi.battery_mv);
            cJSON_AddNumberToObject(root, "ts", ts_us_to_epoch_ms(ruuvi.timestamp_us));
        } else {
            cJSON_AddNumberToObject(root, "temp_c",    0.0);
            cJSON_AddNumberToObject(root, "rh_pct",    0.0);
            cJSON_AddNumberToObject(root, "press_hpa", 0.0);
        }
    }
    modem_send_frame("bme_out", root, false);
    cJSON_Delete(root);
}

static void modem_publish_bat(void)
{
    int mv = 0;
    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    cJSON_AddStringToObject(root, "type", "bat");

    // Batterie 1 (Kfz): <1V = nicht angeschlossen → nc=true
    bool batt1_ok = (analog_read_mv_avg(SENSOR_BATT1_ADC_CHANNEL, &mv, 3) == ESP_OK);
    bool batt1_connected = batt1_ok && (mv > 1000);  // > 1V = verbunden
    cJSON_AddNumberToObject(root, "b1", round2(batt1_connected ? (double)mv / 1000.0 : 0.0));
    cJSON_AddBoolToObject(root, "nc1", !batt1_connected);

    // Batterie 2 (Board): <1V = nicht angeschlossen → nc=true
    bool batt2_ok = (analog_read_mv_avg(SENSOR_BATT2_ADC_CHANNEL, &mv, 3) == ESP_OK);
    bool batt2_connected = batt2_ok && (mv > 1000);  // > 1V = verbunden
    cJSON_AddNumberToObject(root, "b2", round2(batt2_connected ? (double)mv / 1000.0 : 0.0));
    cJSON_AddBoolToObject(root, "nc2", !batt2_connected);

    modem_send_frame("bat", root, false);
    cJSON_Delete(root);
}

// GasBee-Zusatzinfos (Akku, Lade-/Kalibrierstatus) je Flasche – nur bei src "ble"
static void add_gas_bee_info(cJSON *obj, const gas_source_snapshot_t *gs)
{
    if (gs->src != GAS_SRC_GASBEE) return;
    const gas_bee_info_t *bee[2] = { &gs->bee_a, &gs->bee_b };
    const char suffix[2] = { 'a', 'b' };
    char key[16];
    for (int i = 0; i < 2; i++) {
        if (!bee[i]->present) continue;
        if (bee[i]->battery_valid) {
            snprintf(key, sizeof(key), "batt_%c_mv", suffix[i]);
            cJSON_AddNumberToObject(obj, key, bee[i]->battery_mv);
            snprintf(key, sizeof(key), "batt_%c_pct", suffix[i]);
            cJSON_AddNumberToObject(obj, key, bee[i]->battery_pct);
        }
        snprintf(key, sizeof(key), "chg_%c", suffix[i]);
        cJSON_AddBoolToObject(obj, key, bee[i]->charging);
        snprintf(key, sizeof(key), "cal_%c", suffix[i]);
        cJSON_AddBoolToObject(obj, key, bee[i]->calibrated);
        if (bee[i]->config_mode) {
            snprintf(key, sizeof(key), "cfg_%c", suffix[i]);
            cJSON_AddBoolToObject(obj, key, true);
        }
    }
}

static void modem_publish_hx(void)
{
    gas_source_snapshot_t gs;
    gas_source_get_snapshot(&gs);
    const hx711_snapshot_t hx = gs.w;

    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    cJSON_AddStringToObject(root, "type", "hx");
    cJSON_AddStringToObject(root, "src", gas_source_name(gs.src));

    if (hx.valid_a || hx.valid_b) {
        if (hx.valid_a) cJSON_AddNumberToObject(root, "a", round2(hx.kg_a));
        if (hx.valid_b) cJSON_AddNumberToObject(root, "b", round2(hx.kg_b));
        if (hx.valid_a && hx.valid_b)
            cJSON_AddNumberToObject(root, "sum", round2(hx.kg_a + hx.kg_b));
        cJSON_AddNumberToObject(root, "ts", ts_us_to_epoch_ms(hx.timestamp_us));
    } else {
        cJSON_AddBoolToObject(root, "nc", true);
    }
    add_gas_bee_info(root, &gs);
    modem_send_frame("hx", root, false);
    cJSON_Delete(root);
}

static void modem_publish_gas(void)
{
    static bool s_gas_nvs_loaded = false;
    if (!s_gas_nvs_loaded) {
        gas_state_load_from_nvs();
        s_gas_nvs_loaded = true;
    }

    gas_source_snapshot_t gs;
    gas_source_get_snapshot(&gs);
    const hx711_snapshot_t hx = gs.w;

    // Quellenwechsel HX711 <-> GasBee: Rate-Basis neu aufsetzen, sonst entsteht
    // aus dem Sprung zwischen zwei Waagen ein falscher Verbrauch. Voll-Referenzen bleiben.
    static gas_src_t s_rate_src = GAS_SRC_NONE;
    if (gs.src != GAS_SRC_NONE) {
        if (s_rate_src != GAS_SRC_NONE && s_rate_src != gs.src) {
            ESP_LOGI(TAG, "Gas-Quelle gewechselt (%s → %s): Rate-Basis zurückgesetzt",
                     gas_source_name(s_rate_src), gas_source_name(gs.src));
            s_gas_state.last_ts_us = 0;
        }
        s_rate_src = gs.src;
    }

    const double fill_kg = SENSOR_GAS_FILL_KG;
    const double tare_kg = SENSOR_GAS_TARE_KG;  // Fallback wenn keine Voll-Referenz gesetzt
    const double no_bottle_thr = SENSOR_GAS_NO_BOTTLE_THRESHOLD_KG;

    double net_a = hx.valid_a ? hx.kg_a : 0.0;
    double net_b = hx.valid_b ? hx.kg_b : 0.0;

    // Unter Schwellwert = keine Flasche auf der Waage. GasBee: gültiger Wert → „leer“ (0 %),
    // nc nur ohne Werte. HX711: fehlende Wägezelle nicht erkennbar → unter Schwelle = nc.
    const bool bee = (gs.src == GAS_SRC_GASBEE);
    bool empty_a = hx.valid_a && net_a < no_bottle_thr;
    bool empty_b = hx.valid_b && net_b < no_bottle_thr;
    // Kalibrier-Sitzung: Flasche als nc melden (leere Waage/Referenzgewicht ≠ Gasstand)
    const bool cal_a = gas_cal_active(0);
    const bool cal_b = gas_cal_active(1);
    bool nc_a = !hx.valid_a || (!bee && empty_a) || cal_a;
    bool nc_b = !hx.valid_b || (!bee && empty_b) || cal_b;

    // Voll-Referenz erfassen (erste Messung nach Flaschenwechsel)
    bool nvs_dirty = false;
    if (s_ref_pending_a && !nc_a && !empty_a) {
        s_gas_state.ref_full_a = (float)net_a;
        s_ref_pending_a = false;
        nvs_dirty = true;
        ESP_LOGI(TAG, "Voll-Referenz A gesetzt: %.2f kg", net_a);
    }
    if (s_ref_pending_b && !nc_b && !empty_b) {
        s_gas_state.ref_full_b = (float)net_b;
        s_ref_pending_b = false;
        nvs_dirty = true;
        ESP_LOGI(TAG, "Voll-Referenz B gesetzt: %.2f kg", net_b);
    }
    if (nvs_dirty) gas_state_save_to_nvs();

    int active = (s_gas_active_override >= 0) ? s_gas_active_override : SENSOR_GAS_ACTIVE_DEFAULT;
    if (active < 0) {
        if (!nc_a && !empty_a) active = 0;
        else if (!nc_b && !empty_b) active = 1;
    }

    double net = (active == 0) ? net_a : (active == 1) ? net_b : 0.0;

    // Füllstandsberechnung: referenzbasiert wenn Voll-Referenz gesetzt, sonst Fallback auf Tara
    double pct = 0.0, pct_a = 0.0, pct_b = 0.0;
    if (fill_kg > 0.0) {
        double leer_a = (s_gas_state.ref_full_a > 0.0f) ? s_gas_state.ref_full_a - fill_kg : tare_kg;
        double leer_b = (s_gas_state.ref_full_b > 0.0f) ? s_gas_state.ref_full_b - fill_kg : tare_kg;
        pct_a = nc_a ? 0.0 : ((net_a - leer_a) / fill_kg) * 100.0;
        pct_b = nc_b ? 0.0 : ((net_b - leer_b) / fill_kg) * 100.0;
        if (active == 0) pct = pct_a;
        else if (active == 1) pct = pct_b;
    }
    if (pct_a < 0.0) pct_a = 0.0; else if (pct_a > 100.0) pct_a = 100.0;
    if (pct_b < 0.0) pct_b = 0.0; else if (pct_b > 100.0) pct_b = 100.0;
    if (pct < 0.0) pct = 0.0; else if (pct > 100.0) pct = 100.0;

    // Verbrauchsraten berechnen (EMA-geglättet)
    const int64_t epoch_s = gas_ts_to_epoch_s(hx.timestamp_us);
    if (s_gas_gap_pending && gs.src != GAS_SRC_NONE && hx.timestamp_us > 0) {
        s_gas_gap_pending = false;
        gas_bridge_gap(gs.src, active, net_a, net_b, hx.timestamp_us, epoch_s);
    }
    double rate1h = s_gas_state.rate1h;
    double rate2h = s_gas_state.rate2h;
    if (cal_a || cal_b) {
        // Gewichtssprünge der Kalibrierung sind kein Verbrauch → nach Ende neue Basis
        s_gas_state.last_ts_us = 0;
    } else if (s_gas_state.last_ts_us != 0 && hx.timestamp_us > s_gas_state.last_ts_us) {
        double dt_s = (double)(hx.timestamp_us - s_gas_state.last_ts_us) / 1e6;
        if (dt_s >= SENSOR_GAS_RATE_MIN_DT_SEC) {
            double d_a = net_a - s_gas_state.last_net_a;
            double d_b = net_b - s_gas_state.last_net_b;
            double d_active = (active == 0) ? d_a : (active == 1) ? d_b : (d_a + d_b);
            double eps = SENSOR_GAS_ACTIVE_EPS_KG;

            if (s_gas_active_override < 0) {
                if ((d_a < -eps) && !(d_b < -eps)) active = 0;
                else if ((d_b < -eps) && !(d_a < -eps)) active = 1;
            }

            if (d_active <= -eps) {
                // Nur echte Verbräuche über der Schwelle glätten
                double rate_kg_per_h = (-d_active) / dt_s * 3600.0;
                rate1h = rate1h * (1.0 - SENSOR_GAS_RATE_ALPHA_1H) + rate_kg_per_h * SENSOR_GAS_RATE_ALPHA_1H;
                rate2h = rate2h * (1.0 - SENSOR_GAS_RATE_ALPHA_2H) + rate_kg_per_h * SENSOR_GAS_RATE_ALPHA_2H;
            } else {
                // Bei Rauschen/Zuordnung oder Füllung langsam gegen 0 ausblenden
                rate1h *= (1.0 - SENSOR_GAS_RATE_ALPHA_1H);
                rate2h *= (1.0 - SENSOR_GAS_RATE_ALPHA_2H);
            }

            if (rate1h < 0.0) rate1h = 0.0;
            if (rate2h < 0.0) rate2h = 0.0;

            s_gas_state.last_net_a  = net_a;
            s_gas_state.last_net_b  = net_b;
            s_gas_state.last_ts_us  = hx.timestamp_us;
            s_gas_state.last_epoch_s = epoch_s;
            s_gas_state.last_src    = (int32_t)gs.src;
            s_gas_state.rate1h      = rate1h;
            s_gas_state.rate2h      = rate2h;
            gas_state_save_to_nvs();
        }
    } else if (s_gas_state.last_ts_us == 0 && hx.timestamp_us > 0) {
        s_gas_state.last_net_a = net_a;
        s_gas_state.last_net_b = net_b;
        s_gas_state.last_ts_us = hx.timestamp_us;
        s_gas_state.last_epoch_s = epoch_s;
        s_gas_state.last_src   = (int32_t)gs.src;
        rate1h = 0.0;
        rate2h = 0.0;
    }

    double rest_h = 0.0;
    double rate_for_rest = (rate2h > 0.0) ? rate2h : rate1h;
    if (rate_for_rest > 0.0001) {
        if (active == 0) rest_h = net_a / rate_for_rest;
        else if (active == 1) rest_h = net_b / rate_for_rest;
        else rest_h = (net_a + net_b) / rate_for_rest;
    }

    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    cJSON_AddStringToObject(root, "type", "gas");
    cJSON_AddStringToObject(root, "src", gas_source_name(gs.src));
    cJSON_AddNumberToObject(root, "active", active);
    cJSON_AddNumberToObject(root, "net", round2(net));
    cJSON_AddNumberToObject(root, "rate1h", round2(rate1h));
    cJSON_AddNumberToObject(root, "rate2h", round2(rate2h));
    cJSON_AddNumberToObject(root, "rest_h", round2(rest_h));
    cJSON_AddNumberToObject(root, "net_a", round2(net_a));
    cJSON_AddNumberToObject(root, "net_b", round2(net_b));
    cJSON_AddNumberToObject(root, "cap_kg", round2(fill_kg));
    cJSON_AddNumberToObject(root, "pct", round2(pct));
    cJSON_AddNumberToObject(root, "pct_a", round2(pct_a));
    cJSON_AddNumberToObject(root, "pct_b", round2(pct_b));
    if (nc_a) cJSON_AddBoolToObject(root, "nc_a", true);
    if (nc_b) cJSON_AddBoolToObject(root, "nc_b", true);

    ESP_LOGI(TAG, "GAS[%s]: active=%d, %.2f kg (%.0f%%), A=%.2f kg%s, B=%.2f kg%s, rate=%.3f/%.3f kg/h, rest=%.1f h",
             gas_source_name(gs.src), active, net, pct,
             net_a, nc_a ? " (nc)" : empty_a ? " (leer)" : "",
             net_b, nc_b ? " (nc)" : empty_b ? " (leer)" : "",
             rate1h, rate2h, rest_h);

    modem_send_frame("gas", root, false);
    cJSON_Delete(root);
}

static void modem_publish_tank(void)
{
    static bool s_tank_nvs_loaded = false;
    if (!s_tank_nvs_loaded) {
        tank_state_load_from_nvs();
        s_tank_nvs_loaded = true;
    }

    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    cJSON_AddStringToObject(root, "type", "tank");

    // Letzte Quelle je Tank: bei Wechsel Rate-Basis neu setzen, sonst zählt der
    // Sprung zwischen den Sensoren als Verbrauch.
    static char s_tank1_src = 0, s_tank2_src = 0;
    const tank_reading_t r1 = tank_read(1), r2 = tank_read(2);
    const int  tank1_pct = (int)lround(r1.pct), tank2_pct = (int)lround(r2.pct);
    const char tank1_src = r1.src, tank2_src = r2.src;
    const bool tank1_ok  = r1.ok,  tank2_ok  = r2.ok;
    if (tank1_src != s_tank1_src) {
        if (s_tank1_src) ESP_LOGW(TAG, "Tank Frisch: Quelle %c -> %c", s_tank1_src, tank1_src);
        s_tank1_state.last_ts_us = 0;
        s_tank1_src = tank1_src;
    }
    if (tank2_src != s_tank2_src) {
        if (s_tank2_src) ESP_LOGW(TAG, "Tank Grau: Quelle %c -> %c", s_tank2_src, tank2_src);
        s_tank2_state.last_ts_us = 0;
        s_tank2_src = tank2_src;
    }
    const bool tank1_rate_ok = (tank1_src != 'S');
    const bool tank2_rate_ok = (tank2_src != 'S');

    // Verbrauchsberechnung Frischwasser (100L, Verbrauch negativ)
    double tank1_liters = tank1_ok ? (r1.pct / 100.0) * 100.0 : 0.0;
    double tank1_rate1h = 0.0, tank1_rate2h = 0.0, tank1_rest_h = 0.0;
    bool tank1_state_changed = false;
    if (tank1_ok && tank1_rate_ok && s_tank1_state.last_ts_us > 0) {
        double dt_s = (r1.ts_us - s_tank1_state.last_ts_us) / 1000000.0;
        if (dt_s >= SENSOR_TANK_RATE_MIN_DT_SEC) {
            double dt_h = dt_s / 3600.0;
            double rate = (tank1_liters - s_tank1_state.last_liters) / dt_h;
            s_tank1_state.rate1h = s_tank1_state.rate1h * (1.0 - SENSOR_TANK_RATE_ALPHA_1H)
                                 + rate * SENSOR_TANK_RATE_ALPHA_1H;
            s_tank1_state.rate2h = s_tank1_state.rate2h * (1.0 - SENSOR_TANK_RATE_ALPHA_2H)
                                 + rate * SENSOR_TANK_RATE_ALPHA_2H;
            s_tank1_state.last_liters = tank1_liters;
            s_tank1_state.last_ts_us = r1.ts_us;
            tank1_state_changed = true;
        }
    } else if (tank1_ok && tank1_rate_ok) {
        s_tank1_state.last_liters = tank1_liters;
        s_tank1_state.last_ts_us = r1.ts_us;
    }
    if (tank1_rate_ok) {
        tank1_rate1h = s_tank1_state.rate1h;
        tank1_rate2h = s_tank1_state.rate2h;
    }
    // Restlaufzeit: Negativ bei Verbrauch
    if (tank1_rate2h < -0.1 && tank1_liters > 0) {
        tank1_rest_h = tank1_liters / (-tank1_rate2h);
    }

    // Füllratenberechnung Grauwasser (92L, Füllung positiv)
    double tank2_liters = tank2_ok ? (r2.pct / 100.0) * 92.0 : 0.0;
    double tank2_rate1h = 0.0, tank2_rate2h = 0.0, tank2_rest_h = 0.0;
    bool tank2_state_changed = false;
    if (tank2_ok && tank2_rate_ok && s_tank2_state.last_ts_us > 0) {
        double dt_s = (r2.ts_us - s_tank2_state.last_ts_us) / 1000000.0;
        if (dt_s >= SENSOR_TANK_RATE_MIN_DT_SEC) {
            double dt_h = dt_s / 3600.0;
            double rate = (tank2_liters - s_tank2_state.last_liters) / dt_h;
            s_tank2_state.rate1h = s_tank2_state.rate1h * (1.0 - SENSOR_TANK_RATE_ALPHA_1H)
                                 + rate * SENSOR_TANK_RATE_ALPHA_1H;
            s_tank2_state.rate2h = s_tank2_state.rate2h * (1.0 - SENSOR_TANK_RATE_ALPHA_2H)
                                 + rate * SENSOR_TANK_RATE_ALPHA_2H;
            s_tank2_state.last_liters = tank2_liters;
            s_tank2_state.last_ts_us = r2.ts_us;
            tank2_state_changed = true;
        }
    } else if (tank2_ok && tank2_rate_ok) {
        s_tank2_state.last_liters = tank2_liters;
        s_tank2_state.last_ts_us = r2.ts_us;
    }
    if (tank2_rate_ok) {
        tank2_rate1h = s_tank2_state.rate1h;
        tank2_rate2h = s_tank2_state.rate2h;
    }
    // Zeit bis voll: Positiv bei Füllung
    double remaining_l = 92.0 - tank2_liters;
    if (tank2_rate2h > 0.1 && remaining_l > 0) {
        tank2_rest_h = remaining_l / tank2_rate2h;
    }

    // NVS speichern wenn State aktualisiert wurde
    if (tank1_state_changed || tank2_state_changed) {
        tank_state_save_to_nvs();
    }

    cJSON_AddNumberToObject(root, "t1", tank1_pct);
    cJSON_AddNumberToObject(root, "t2", tank2_pct);
    cJSON_AddBoolToObject(root, "nc1", !tank1_ok);
    cJSON_AddBoolToObject(root, "nc2", !tank2_ok);
    // Aktive Quelle: "V" = Votronic, "B" = TankBee, "S" = Original-Stufensonde
    char src_str[2] = {0};
    src_str[0] = tank1_src;
    cJSON_AddStringToObject(root, "s1", src_str);
    src_str[0] = tank2_src;
    cJSON_AddStringToObject(root, "s2", src_str);
    cJSON_AddNumberToObject(root, "t1_l", round2(tank1_liters));
    cJSON_AddNumberToObject(root, "t2_l", round2(tank2_liters));
    cJSON_AddNumberToObject(root, "t1_rate1h", round2(tank1_rate1h));
    cJSON_AddNumberToObject(root, "t1_rate2h", round2(tank1_rate2h));
    cJSON_AddNumberToObject(root, "t1_rest_h", round2(tank1_rest_h));
    cJSON_AddNumberToObject(root, "t2_rate1h", round2(tank2_rate1h));
    cJSON_AddNumberToObject(root, "t2_rate2h", round2(tank2_rate2h));
    cJSON_AddNumberToObject(root, "t2_rest_h", round2(tank2_rest_h));
    
    ESP_LOGI(TAG, "TANK: Frisch[%c]=%d%% (%.1fL), rate=%.2f/%.2f L/h, rest=%.1fh | Grau[%c]=%d%% (%.1fL), rate=%.2f/%.2f L/h, rest=%.1fh",
             tank1_src, tank1_pct, tank1_liters, tank1_rate1h, tank1_rate2h, tank1_rest_h,
             tank2_src, tank2_pct, tank2_liters, tank2_rate1h, tank2_rate2h, tank2_rest_h);
    
    modem_send_frame("tank", root, false);
    cJSON_Delete(root);
}

static volatile bool s_tankbee_cfg_changed = false;   // Zuordnung geändert → auch leeres Frame senden

// Stand der zugeordneten TankBees (Akku, Status, Füllstand). Eigenes Topic, weil das
// tank-Frame keinen Platz mehr hat. Nur zugeordnete Tanks stehen im Frame; ohne
// TankBee wird nichts gesendet (nach dem Entfernen einmal ein leeres Frame).
static void modem_publish_tankbee(void)
{
    static const char *const keys[BEE_TANK_SLOTS] = { "fresh", "grey", "black" };
    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    cJSON_AddStringToObject(root, "type", "tankbee");

    bool any = false;
    for (int i = 0; i < BEE_TANK_SLOTS; i++) {
        bee_slot_t slot = (bee_slot_t)(BEE_SLOT_TANK_FRESH + i);
        uint8_t mac[6];
        if (!bee_ble_scanner_get_filter(slot, mac)) continue;
        any = true;
        cJSON *o = cJSON_AddObjectToObject(root, keys[i]);
        bee_data_t b;
        unsigned fl = 0;
        if (bee_ble_scanner_get_fresh(slot, &b)) {
            fl = WOMO_TANKBEE_FL_PRESENT |
                 (b.calibrated     ? WOMO_TANKBEE_FL_CALIBRATED : 0) |
                 (b.charging       ? WOMO_TANKBEE_FL_CHARGING   : 0) |
                 (b.config_mode    ? WOMO_TANKBEE_FL_USB        : 0) |
                 (b.sensor_ok      ? WOMO_TANKBEE_FL_SENSOR_OK  : 0) |
                 (b.range_exceeded ? WOMO_TANKBEE_FL_RANGE      : 0);
            if (b.level_valid) cJSON_AddNumberToObject(o, "lvl", b.level_permille / 10.0);
            if (b.battery_valid) {
                cJSON_AddNumberToObject(o, "mv", b.battery_mv);
                cJSON_AddNumberToObject(o, "bat", b.battery_pct);
            }
        }
        cJSON_AddNumberToObject(o, "fl", fl);
    }
    if (any || s_tankbee_cfg_changed) {
        s_tankbee_cfg_changed = false;
        modem_send_frame("tankbee", root, false);
    }
    cJSON_Delete(root);
}

// ── Topic-Scheduler ─────────────────────────────────────────────────────

typedef struct {
    const char *name;
    uint32_t interval_ms;
    uint32_t eco_interval_ms;   // Eco-Modus (power_mode), siehe womo_config.h
    TickType_t last_sent;
    void (*publish)(void);
} modem_topic_t;

static void modem_publish_elec(void)
{
    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    cJSON_AddStringToObject(root, "type", "elec");

    ina226_snapshot_t ina = {0};
    if (ina226_app_get_snapshot(&ina) == ESP_OK) {
        cJSON_AddNumberToObject(root, "v_bus",     round2(ina.v_bus_v));
        cJSON_AddNumberToObject(root, "i_a",       (double)roundf(ina.i_a * 100.0f) / 100.0);
        cJSON_AddNumberToObject(root, "p_w",       (double)roundf(ina.p_w * 10.0f) / 10.0);
        cJSON_AddNumberToObject(root, "v_shunt_mv",(double)roundf(ina.v_shunt_mv * 1000.0f) / 1000.0);
        cJSON_AddNumberToObject(root, "ts",        (double)(ina.timestamp_us / 1000LL));
    } else {
        cJSON_AddBoolToObject(root, "nc", true);
    }

    modem_send_frame("elec", root, false);
    cJSON_Delete(root);
}

// ── Scan-Listen (nur auf Anfrage, kein periodisches Topic) ──────────────
// Ein Frame pro Gerät, damit auch volle Listen unter WOMO_ESPNOW_MAX_PAYLOAD bleiben.
// Felder je Frame: sid (Scan-Nummer pro Anfrage), idx, cnt (0 = nichts gefunden).
// Pro Durchlauf des TX-Tasks geht höchstens ein Scan-Frame raus.

static uint32_t s_scan_sid = 0;

static ruuvi_scan_entry_t s_ruuvi_tx[SENSOR_RUUVI_SCAN_MAX_TAGS];
static size_t s_ruuvi_tx_cnt = 0;
static size_t s_ruuvi_tx_idx = 0;
static uint32_t s_ruuvi_tx_sid = 0;
static bool s_ruuvi_tx_active = false;

static bee_kind_t s_bee_tx_kind = BEE_KIND_GAS;
static bee_data_t s_bee_tx[SENSOR_BEE_SCAN_MAX_TAGS];
static size_t s_bee_tx_cnt = 0;
static size_t s_bee_tx_idx = 0;
static uint32_t s_bee_tx_sid = 0;
static bool s_bee_tx_active = false;

// MSB-first-Notation wie bei der MAC-Filterkonfiguration (addr.val ist LSB-first)
static void scan_mac_to_str(const uint8_t mac[6], char out[18])
{
    snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[5], mac[4], mac[3], mac[2], mac[1], mac[0]);
}

static cJSON *scan_frame_create(const char *type, uint32_t sid, size_t idx, size_t cnt)
{
    cJSON *root = cJSON_CreateObject();
    if (!root) return NULL;
    cJSON_AddStringToObject(root, "type", type);
    cJSON_AddNumberToObject(root, "sid", sid);
    cJSON_AddNumberToObject(root, "idx", (double)idx);
    cJSON_AddNumberToObject(root, "cnt", (double)cnt);
    return root;
}

// Abbild der Scan-Liste anlegen; das Senden übernimmt modem_scan_tx_step()
static void ruuvi_scan_start(void)
{
    s_ruuvi_tx_cnt    = ruuvi_ble_scanner_get_scan_list(s_ruuvi_tx, SENSOR_RUUVI_SCAN_MAX_TAGS);
    s_ruuvi_tx_idx    = 0;
    s_ruuvi_tx_sid    = ++s_scan_sid;
    s_ruuvi_tx_active = true;
}

// cfg_only: nur Bees im Konfigurationsmodus (USB), die gerade senden – für den Einrichten-Assistenten
static void bee_scan_start(bee_kind_t kind, bool cfg_only)
{
    s_bee_tx_kind = kind;
    s_bee_tx_cnt = bee_ble_scanner_get_scan_list(kind, s_bee_tx, SENSOR_BEE_SCAN_MAX_TAGS);
    if (cfg_only) {
        int64_t now = esp_timer_get_time();
        size_t n = 0;
        for (size_t i = 0; i < s_bee_tx_cnt; i++) {
            bool fresh = (now - s_bee_tx[i].last_seen_us) <= (int64_t)SENSOR_BEE_CFG_MAX_AGE_S * 1000000LL;
            if (s_bee_tx[i].config_mode && fresh) s_bee_tx[n++] = s_bee_tx[i];
        }
        s_bee_tx_cnt = n;
    }
    s_bee_tx_idx    = 0;
    s_bee_tx_sid    = ++s_scan_sid;
    s_bee_tx_active = true;
}

static void ruuvi_scan_send_next(void)
{
    cJSON *root = scan_frame_create("ruuvi_scan", s_ruuvi_tx_sid, s_ruuvi_tx_idx, s_ruuvi_tx_cnt);
    if (root && s_ruuvi_tx_idx < s_ruuvi_tx_cnt) {
        const ruuvi_scan_entry_t *e = &s_ruuvi_tx[s_ruuvi_tx_idx];
        char mac_str[18];
        scan_mac_to_str(e->mac, mac_str);
        cJSON_AddStringToObject(root, "mac", mac_str);
        cJSON_AddNumberToObject(root, "rssi", e->rssi);
        cJSON_AddNumberToObject(root, "temp_c", round2(e->temp_c));
        cJSON_AddBoolToObject(root, "has_pressure", e->has_pressure);
        cJSON_AddNumberToObject(root, "age_s", (double)((esp_timer_get_time() - e->last_seen_us) / 1000000));
    }
    if (root) {
        modem_send_frame("ruuvi_scan", root, false);
        cJSON_Delete(root);
    }
    s_ruuvi_tx_idx++;
    s_ruuvi_tx_active = (s_ruuvi_tx_idx < s_ruuvi_tx_cnt);
}

static void bee_scan_send_next(void)
{
    const char *type = (s_bee_tx_kind == BEE_KIND_TANK) ? "tankbee_scan" : "gasbee_scan";
    cJSON *root = scan_frame_create(type, s_bee_tx_sid, s_bee_tx_idx, s_bee_tx_cnt);
    if (root && s_bee_tx_idx < s_bee_tx_cnt) {
        const bee_data_t *e = &s_bee_tx[s_bee_tx_idx];
        char mac_str[18];
        scan_mac_to_str(e->mac, mac_str);
        cJSON_AddStringToObject(root, "mac", mac_str);
        cJSON_AddNumberToObject(root, "rssi", e->rssi);
        if (e->weight_valid)
            cJSON_AddNumberToObject(root, "weight_kg", round2(e->weight_kg));
        if (e->level_valid)
            cJSON_AddNumberToObject(root, "lvl", e->level_permille / 10.0);
        if (e->battery_valid) {
            cJSON_AddNumberToObject(root, "batt_mv", e->battery_mv);
            cJSON_AddNumberToObject(root, "batt_pct", e->battery_pct);
        }
        cJSON_AddBoolToObject(root, "chg", e->charging);
        cJSON_AddBoolToObject(root, "cal", e->calibrated);
        cJSON_AddBoolToObject(root, "cfg", e->config_mode);
        cJSON_AddNumberToObject(root, "bee_seq", e->seq);
        cJSON_AddNumberToObject(root, "age_s", (double)((esp_timer_get_time() - e->last_seen_us) / 1000000));
    }
    if (root) {
        modem_send_frame(type, root, false);
        cJSON_Delete(root);
    }
    s_bee_tx_idx++;
    s_bee_tx_active = (s_bee_tx_idx < s_bee_tx_cnt);
}

static void modem_publish_gasbee_cal_result(gasbee_cal_step_t step, int result)
{
    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    cJSON_AddStringToObject(root, "type", "gasbee_cal_result");
    cJSON_AddStringToObject(root, "step", step == GASBEE_CAL_STEP_ZERO ? "zero" : "ref");
    cJSON_AddBoolToObject(root, "ok", result == GASBEE_CAL_OK);
    cJSON_AddNumberToObject(root, "err", result);
    cJSON_AddStringToObject(root, "msg", gasbee_gatt_cal_result_str(result));
    modem_send_frame("gasbee_cal_result", root, false);
    cJSON_Delete(root);
}

// Stand des Firmware-Updates (nur bei Änderung, Fortschritt in 1-%-Schritten)
static bool modem_publish_ota(void)
{
    ota_upd_status_t st;
    if (!ota_update_poll(&st)) return false;
    static const char *const names[] = { "idle", "run", "done", "error" };
    cJSON *root = cJSON_CreateObject();
    if (!root) return false;
    cJSON_AddStringToObject(root, "type", "ota");
    cJSON_AddStringToObject(root, "state", names[st.state]);
    cJSON_AddNumberToObject(root, "pct", st.pct);
    if (st.err[0]) cJSON_AddStringToObject(root, "err", st.err);
    modem_send_frame("ota", root, false);
    cJSON_Delete(root);
    return true;
}

// Höchstens einen Scan-Frame senden. true = gesendet (Round-Robin dann aussetzen).
static bool modem_scan_tx_step(void)
{
    if (s_ruuvi_tx_active)  { ruuvi_scan_send_next();  return true; }
    if (s_bee_tx_active) { bee_scan_send_next(); return true; }
    return false;
}

static modem_topic_t s_topics[] = {
    { "ctrl",    WOMO_TOPIC_CTRL_INTERVAL_MS, WOMO_TOPIC_CTRL_ECO_INTERVAL_MS, 0, modem_publish_ctrl    },
    { "imu",     WOMO_TOPIC_IMU_INTERVAL_MS,  WOMO_TOPIC_IMU_ECO_INTERVAL_MS,  0, modem_publish_imu     },
    { "bat",     WOMO_TOPIC_BAT_INTERVAL_MS,  WOMO_TOPIC_BAT_ECO_INTERVAL_MS,  0, modem_publish_bat     },
    { "tank",    WOMO_TOPIC_TANK_INTERVAL_MS, WOMO_TOPIC_TANK_ECO_INTERVAL_MS, 0, modem_publish_tank    },
    { "tankbee", WOMO_TOPIC_TANK_INTERVAL_MS, WOMO_TOPIC_TANK_ECO_INTERVAL_MS, 0, modem_publish_tankbee },
    { "hx",      WOMO_TOPIC_HX_INTERVAL_MS,   WOMO_TOPIC_HX_ECO_INTERVAL_MS,   0, modem_publish_hx      },
    { "gas",     WOMO_TOPIC_GAS_INTERVAL_MS,  WOMO_TOPIC_GAS_ECO_INTERVAL_MS,  0, modem_publish_gas     },
    { "bme_in",  WOMO_TOPIC_BME_INTERVAL_MS,  WOMO_TOPIC_BME_ECO_INTERVAL_MS,  0, modem_publish_bme_in  },
    { "bme_out", WOMO_TOPIC_BME_INTERVAL_MS,  WOMO_TOPIC_BME_ECO_INTERVAL_MS,  0, modem_publish_bme_out },
    { "elec",    WOMO_TOPIC_ELEC_INTERVAL_MS, WOMO_TOPIC_ELEC_ECO_INTERVAL_MS, 0, modem_publish_elec    },
    { "cfg",     WOMO_TOPIC_CFG_INTERVAL_MS,  WOMO_TOPIC_CFG_ECO_INTERVAL_MS,  0, modem_publish_cfg     },
};
#define MODEM_TOPIC_COUNT (sizeof(s_topics) / sizeof(s_topics[0]))
static size_t s_topic_rr = 0;

// ── Command Execution ───────────────────────────────────────────────────

static bool modem_execute_command(const cJSON *root, const char *cmd_str, esp_err_t *out_err)
{
    if (!cmd_str) {
        if (out_err) *out_err = ESP_ERR_INVALID_ARG;
        return false;
    }

    esp_err_t cmd_err = ESP_OK;
    bool handled = true;

    // level_start/level_stop entfernt – Fast-Mode wird automatisch über
    // /api/imu gesteuert (horizon.html pollt → Fast, Seite zu → Normal)
    if (strcmp(cmd_str, "wifi_config") == 0) {
        const cJSON *j_ssid = cJSON_GetObjectItem(root, "ssid");
        const cJSON *j_pass = cJSON_GetObjectItem(root, "pass");
        const char *new_ssid = cJSON_IsString(j_ssid) ? j_ssid->valuestring : NULL;
        const char *new_pass = cJSON_IsString(j_pass) ? j_pass->valuestring : NULL;
        if (new_ssid && (!new_pass || strlen(new_pass) < WOMO_WIFI_PASS_MIN_LEN)) {
            // Offene Netze / zu kurze Passwörter nicht zulässig
            ESP_LOGW(TAG, "wifi_config abgelehnt: SSID=%s ohne gültiges Passwort", new_ssid);
            cmd_err = ESP_ERR_INVALID_ARG;
        } else if (new_ssid) {
            cmd_err = sensor_wifi_set_credentials(new_ssid, new_pass);
            ESP_LOGI(TAG, "WiFi-Credentials aktualisiert: SSID=%s", new_ssid);
        } else {
            ESP_LOGW(TAG, "wifi_config: kein 'ssid' Feld");
            cmd_err = ESP_ERR_INVALID_ARG;
        }
    } else if (strcmp(cmd_str, "ruuvi_config") == 0) {
        const cJSON *j_in  = cJSON_GetObjectItem(root, "indoor_mac");
        const cJSON *j_out = cJSON_GetObjectItem(root, "outdoor_mac");
        const char *indoor  = (cJSON_IsString(j_in)  && j_in->valuestring)  ? j_in->valuestring  : "";
        const char *outdoor = (cJSON_IsString(j_out) && j_out->valuestring) ? j_out->valuestring : "";
        cmd_err = ruuvi_ble_scanner_set_macs(indoor, outdoor);
        ESP_LOGI(TAG, "Ruuvi-Config aktualisiert: Innen=%s Außen=%s", indoor, outdoor);
    } else if (strcmp(cmd_str, "ruuvi_scan_request") == 0) {
        s_ruuvi_scan_requested = true;
    } else if (strcmp(cmd_str, "gasbee_config") == 0) {
        const cJSON *j_a = cJSON_GetObjectItem(root, "bottle_a_mac");
        const cJSON *j_b = cJSON_GetObjectItem(root, "bottle_b_mac");
        const char *mac_a = (cJSON_IsString(j_a) && j_a->valuestring) ? j_a->valuestring : "";
        const char *mac_b = (cJSON_IsString(j_b) && j_b->valuestring) ? j_b->valuestring : "";
        cmd_err = bee_ble_scanner_set_macs(BEE_KIND_GAS, (const char *const[]){ mac_a, mac_b });
        gas_source_update_hx711();   /* beide Flaschen per GasBee → HX711 aus */
        ESP_LOGI(TAG, "GasBee-Config aktualisiert: A=%s B=%s", mac_a, mac_b);
    } else if (strcmp(cmd_str, "tankbee_config") == 0) {
        // Zuordnung TankBee → Tank, fehlendes/leeres Feld = nicht zugeordnet
        const char *macs[BEE_TANK_SLOTS] = {
            cJSON_GetStringValue(cJSON_GetObjectItem(root, "fresh_mac")),
            cJSON_GetStringValue(cJSON_GetObjectItem(root, "grey_mac")),
            cJSON_GetStringValue(cJSON_GetObjectItem(root, "black_mac")),
        };
        cmd_err = bee_ble_scanner_set_macs(BEE_KIND_TANK, macs);
        s_tankbee_cfg_changed = true;
    } else if (strcmp(cmd_str, "gasbee_scan_request") == 0 || strcmp(cmd_str, "tankbee_scan_request") == 0) {
        const bee_kind_t kind = (cmd_str[0] == 't') ? BEE_KIND_TANK : BEE_KIND_GAS;
        s_bee_scan_cfg_only[kind]  = cJSON_IsTrue(cJSON_GetObjectItem(root, "cfg_only"));
        s_bee_scan_requested[kind] = true;
    } else if (strcmp(cmd_str, "gasbee_cal_start") == 0 || strcmp(cmd_str, "gasbee_cal_end") == 0) {
        // Kalibrier-Sitzung je Flasche (slot 0 = A, 1 = B): Alarm/Rate für die Dauer aussetzen
        const cJSON *j_slot = cJSON_GetObjectItem(root, "slot");
        int slot = cJSON_IsNumber(j_slot) ? j_slot->valueint : -1;
        if (slot == 0 || slot == 1) {
            bool start = (strcmp(cmd_str, "gasbee_cal_start") == 0);
            s_gas_cal_until_us[slot] = start
                ? esp_timer_get_time() + (int64_t)SENSOR_GASBEE_CAL_SESSION_MAX_S * 1000000LL : 0;
            s_gas_state.last_ts_us = 0;   // Rate-Basis neu aufsetzen
            ESP_LOGI(TAG, "GasBee-Kalibrierung Flasche %c: %s", 'A' + slot, start ? "Start" : "Ende");
        } else {
            cmd_err = ESP_ERR_INVALID_ARG;
        }
    } else if (strcmp(cmd_str, "gasbee_cal") == 0) {
        // Kalibrierschritt per GATT; Ergebnis kommt asynchron als Frame gasbee_cal_result
        const cJSON *j_mac  = cJSON_GetObjectItem(root, "mac");
        const cJSON *j_step = cJSON_GetObjectItem(root, "step");
        const cJSON *j_g    = cJSON_GetObjectItem(root, "g");
        const char *mac  = (cJSON_IsString(j_mac) && j_mac->valuestring) ? j_mac->valuestring : NULL;
        const char *step = (cJSON_IsString(j_step) && j_step->valuestring) ? j_step->valuestring : "";
        bool is_ref = (strcmp(step, "ref") == 0);
        int rc = GASBEE_CAL_ERR_ARG;
        if (mac && (is_ref || strcmp(step, "zero") == 0)) {
            uint32_t grams = (is_ref && cJSON_IsNumber(j_g) && j_g->valuedouble > 0)
                             ? (uint32_t)j_g->valuedouble : 0;
            rc = gasbee_gatt_cal_start(mac, is_ref ? GASBEE_CAL_STEP_REF : GASBEE_CAL_STEP_ZERO,
                                       grams, gasbee_cal_report, NULL);
        }
        if (rc != GASBEE_CAL_OK) {
            // Nicht gestartet: Ergebnis trotzdem als Frame, damit das Display nur einen Weg kennt
            gasbee_cal_report(is_ref ? GASBEE_CAL_STEP_REF : GASBEE_CAL_STEP_ZERO, rc, NULL);
        }
    } else if (strcmp(cmd_str, "tare_a") == 0 || strcmp(cmd_str, "tare_b") == 0) {
        ESP_LOGI(TAG, "Tare command: %s", cmd_str);
        s_gas_state = (gas_state_t){0};
        gas_state_save_to_nvs();
    } else if (strcmp(cmd_str, "gas_bottle_replace") == 0) {
        const cJSON *slot    = cJSON_GetObjectItem(root, "slot");
        const cJSON *channel = cJSON_GetObjectItem(root, "channel");
        const char *chan = (cJSON_IsString(channel) && channel->valuestring) ? channel->valuestring : "";
        int slot_idx = cJSON_IsNumber(slot) ? (int)slot->valuedouble : -1;

        int override = -1;
        if (slot_idx == 0 || (chan && (chan[0] == 'a' || chan[0] == 'A'))) {
            override = 0;
        } else if (slot_idx == 1 || (chan && (chan[0] == 'b' || chan[0] == 'B'))) {
            override = 1;
        }

        s_gas_active_override = override;
        // Alte Referenzen beibehalten bis neue Messung vorliegt, EMA zurücksetzen
        gas_state_t reset = {.ref_full_a = s_gas_state.ref_full_a, .ref_full_b = s_gas_state.ref_full_b};
        s_gas_state = reset;
        gas_state_save_to_nvs();
        // Nächste gültige HX711-Messung als Voll-Referenz für den jeweiligen Kanal speichern
        if (override == 0 || override < 0) s_ref_pending_a = true;
        if (override == 1 || override < 0) s_ref_pending_b = true;
        ESP_LOGI(TAG, "Gas bottle replace: slot=%d channel=%s -> active_override=%d, ref pending: A=%d B=%d",
                 slot_idx, chan, override, s_ref_pending_a, s_ref_pending_b);
    } else if (strcmp(cmd_str, "pwr_12v_on") == 0) {
        s_pwr_on_state = true;
        cmd_err = modem_set_12v_power(true);
        s_ctrl_immediate = true;
    } else if (strcmp(cmd_str, "pwr_12v_off") == 0) {
        s_pwr_on_state = false;
        cmd_err = modem_set_12v_power(false);
        s_ctrl_immediate = true;
        s_shutdown_pending = true;  // Nach ACK-Versand in Deep Sleep
    } else if (strcmp(cmd_str, "radio_on") == 0) {
        cmd_err = modem_set_radio(true);
        s_ctrl_immediate = true;
    } else if (strcmp(cmd_str, "radio_off") == 0) {
        cmd_err = modem_set_radio(false);
        s_ctrl_immediate = true;
    } else if (strcmp(cmd_str, "imu_zero") == 0) {
        cmd_err = bno055_app_zero_pitch_roll();
    } else if (strcmp(cmd_str, "ota_start") == 0) {
        // Ergebnis/Fortschritt kommt als Topic "ota" (auch Fehler wie no_wifi)
        const cJSON *j_ver = cJSON_GetObjectItem(root, "version");
        cmd_err = ota_update_start(cJSON_IsString(j_ver) ? j_ver->valuestring : NULL);
        if (cmd_err == ESP_ERR_INVALID_STATE) cmd_err = ESP_OK;   // läuft schon / kein WLAN → Topic meldet
    } else {
        handled = false;
        cmd_err = ESP_ERR_INVALID_ARG;
    }

    if (out_err) *out_err = cmd_err;
    return handled;
}

// ── RX Line Processing ──────────────────────────────────────────────────

static bool modem_line_is_ascii(const char *line)
{
    if (!line) return false;
    const unsigned char *p = (const unsigned char *)line;
    while (*p) {
        if (*p < 0x20 || *p > 0x7E) {
            ESP_LOGW(TAG, "Sensor frame dropped (non-ASCII 0x%02X)", (unsigned)*p);
            return false;
        }
        ++p;
    }
    return true;
}

static void modem_process_rx_line(const char *line)
{
    if (!line) return;

    while (*line && (unsigned char)*line < 0x20) ++line;
    if (*line == '\0') return;

    if (!modem_line_is_ascii(line)) return;

    while (*line && *line != '{' && *line != '[') ++line;
    if (*line == '\0') {
        ESP_LOGW(TAG, "RX line without JSON start ignored");
        return;
    }

    const char *end_brace   = strrchr(line, '}');
    const char *end_bracket = strrchr(line, ']');
    const char *end = end_brace;
    if (end_bracket && (!end || end_bracket > end)) end = end_bracket;
    if (!end) {
        ESP_LOGW(TAG, "RX line without JSON end ignored");
        return;
    }

    size_t json_len = (size_t)(end - line + 1);
    if (json_len >= MODEM_LINE_MAX) {
        ESP_LOGW(TAG, "RX JSON too long (%zu)", json_len);
        return;
    }

    char clean_line[MODEM_LINE_MAX];
    memcpy(clean_line, line, json_len);
    clean_line[json_len] = '\0';
    line = clean_line;

    ESP_LOGI(TAG, "RX: %s", line);

    cJSON *root = cJSON_Parse(line);
    if (!root) {
        ESP_LOGW(TAG, "JSON parse failed");
        return;
    }

    const cJSON *seq_obj = cJSON_GetObjectItem(root, "seq");
    uint32_t rx_seq = 0;
    if (cJSON_IsNumber(seq_obj)) {
        rx_seq = (uint32_t)seq_obj->valuedouble;
        modem_record_rx_seq(rx_seq);
    }

    bool need_ack = false;
    const cJSON *need_ack_obj = cJSON_GetObjectItem(root, "need_ack");
    if (cJSON_IsBool(need_ack_obj)) {
        need_ack = cJSON_IsTrue(need_ack_obj);
    } else if (rx_seq != 0) {
        need_ack = true;
    }

    const cJSON *type_obj = cJSON_GetObjectItem(root, "type");
    const char *type = (cJSON_IsString(type_obj) && type_obj->valuestring) ? type_obj->valuestring : NULL;
    const cJSON *cmd_obj = cJSON_GetObjectItem(root, "cmd");
    const char *cmd_str = (cJSON_IsString(cmd_obj) && cmd_obj->valuestring) ? cmd_obj->valuestring : NULL;

    const char *ack_label = type && type[0] ? type : (cmd_str ? cmd_str : "frame");
    bool ack_success = false;
    char ack_error[96] = "";

    if (type && (strcmp(type, "ack") == 0 || strcmp(type, "cmd_ack") == 0)) {
        modem_handle_ack_packet(root);
        need_ack = false;
        ack_success = true;
    } else if (type && strcmp(type, "hb") == 0) {
        /* Display-Heartbeat: kein ACK nötig, Peer-Erkennung läuft via espnow_transport.
         * Feld "eco" = Hintergrundlicht aus → Energiesparwunsch (fehlt = normal) */
        power_mode_set_requested(cJSON_IsTrue(cJSON_GetObjectItem(root, "eco")));
        /* Netz + Kanal des Displays: das Sensorboard folgt (sensor_wifi). Fehlt bei
         * älterer Display-Firmware → nichts tun. */
        const cJSON *j_ch = cJSON_GetObjectItem(root, "ch");
        const cJSON *j_ssid = cJSON_GetObjectItem(root, "ssid");
        if (cJSON_IsNumber(j_ch) && cJSON_IsString(j_ssid)) {
            sensor_wifi_display_info((uint8_t)j_ch->valueint, j_ssid->valuestring);
        }
        ack_success = true;
        need_ack = false;
    } else if (cmd_str) {
        esp_err_t cmd_err = ESP_OK;
        bool handled = modem_execute_command(root, cmd_str, &cmd_err);
        ack_success = (handled && cmd_err == ESP_OK);
        if (!handled) {
            strncpy(ack_error, "unknown command", sizeof(ack_error) - 1);
        } else if (cmd_err != ESP_OK) {
            strncpy(ack_error, esp_err_to_name(cmd_err), sizeof(ack_error) - 1);
        }
    } else {
        strncpy(ack_error, "missing cmd", sizeof(ack_error) - 1);
    }

    if (need_ack && rx_seq != 0) {
        esp_err_t ack_err = modem_send_ack(rx_seq, ack_success, ack_label, ack_success ? NULL : ack_error);
        if (ack_err != ESP_OK) {
            ESP_LOGW(TAG, "ACK send failed: %s", esp_err_to_name(ack_err));
        }
    }

    cJSON_Delete(root);

    // Nach ACK: Deep Sleep wenn pwr_12v_off empfangen wurde
    if (s_shutdown_pending) {
        s_shutdown_pending = false;
        deep_sleep_enter();             // Kehrt nicht zurück
    }
}

void espnow_modem_set_sensors_ready(void)
{
    s_sensors_ready = true;
    ESP_LOGW(TAG, "Sensoren eingerichtet – Topics frei");
}

// ── TX Task ─────────────────────────────────────────────────────────────
// RX läuft im espnow_transport: espnow_rx_task → modem_process_rx_line()

static void modem_tx_task(void *arg)
{
    (void)arg;
    ESP_LOGI(TAG, "TX task started (topic-based, %d topics)", (int)MODEM_TOPIC_COUNT);

    const TickType_t loop_delay = pdMS_TO_TICKS(100);

    // Initialisiere Topic-Timer
    TickType_t now_init = xTaskGetTickCount();
    for (size_t i = 0; i < MODEM_TOPIC_COUNT; ++i) {
        s_topics[i].last_sent = now_init;
    }

    while (true) {
        TickType_t now = xTaskGetTickCount();

        // Display-Peer über ESP-NOW bekannt? → Topics einmalig freischalten + Initial-Burst
        if (!s_display_ready && s_sensors_ready && espnow_transport_peer_known()) {
            modem_handle_display_ready();
        }

        // Energiesparmodus abgleichen; zurück auf Normal → Display sofort aktualisieren
        if (power_mode_tick(modem_ac_present()) && !power_mode_is_eco() && s_display_ready) {
            modem_publish_all();
            for (size_t i = 0; i < MODEM_TOPIC_COUNT; ++i) s_topics[i].last_sent = now;
        }

        // Sofort-Ctrl nach Command-Ausführung (Button-Feedback)
        if (s_display_ready && s_ctrl_immediate) {
            s_ctrl_immediate = false;
            modem_publish_ctrl();
            s_topics[0].last_sent = now;  // ctrl-Timer zurücksetzen
        }

        // Scan-Listen auf Anfrage (Display-Konfigurationsdialog): neue Anfrage
        // startet die Liste neu, gesendet wird ein Eintrag pro Durchlauf
        if (s_display_ready && s_ruuvi_scan_requested) {
            s_ruuvi_scan_requested = false;
            ruuvi_scan_start();
        }
        for (int k = 0; s_display_ready && k < BEE_KIND_COUNT; k++) {
            // Eine laufende Liste erst zu Ende senden (gemeinsamer Puffer beider Bauarten)
            if (!s_bee_scan_requested[k] || (s_bee_tx_active && s_bee_tx_kind != (bee_kind_t)k)) continue;
            s_bee_scan_requested[k] = false;
            bee_scan_start((bee_kind_t)k, s_bee_scan_cfg_only[k]);
        }
        bool scan_sent = s_display_ready && (modem_publish_ota() || modem_scan_tx_step());

        // Ergebnis eines Kalibrierschritts (aus NimBLE-/Timer-Kontext gemeldet)
        if (!scan_sent && s_display_ready) {
            bool res_pending;
            gasbee_cal_step_t res_step;
            int res_code;
            taskENTER_CRITICAL(&s_cal_res_lock);
            res_pending = s_cal_res_pending;
            res_step    = s_cal_res_step;
            res_code    = s_cal_res_code;
            s_cal_res_pending = false;
            taskEXIT_CRITICAL(&s_cal_res_lock);
            if (res_pending) {
                modem_publish_gasbee_cal_result(res_step, res_code);
                scan_sent = true;   // Round-Robin für diesen Durchlauf aussetzen
            }
        }

        // Round-Robin: pro Loop maximal 1 Topic senden (nicht zusätzlich zu einem Scan-Frame)
        if (s_display_ready && !scan_sent) {
            bool eco = SENSOR_ECO_SLOW_TOPICS && power_mode_is_eco();
            for (size_t i = 0; i < MODEM_TOPIC_COUNT; ++i) {
                size_t idx = (s_topic_rr + i) % MODEM_TOPIC_COUNT;
                uint32_t interval_ms = eco ? s_topics[idx].eco_interval_ms : s_topics[idx].interval_ms;
                if ((now - s_topics[idx].last_sent) >= pdMS_TO_TICKS(interval_ms)) {
                    s_topics[idx].publish();
                    s_topics[idx].last_sent = now;
                    s_topic_rr = (idx + 1) % MODEM_TOPIC_COUNT;
                    break;
                }
            }
        }

        modem_check_command_timeouts();
        vTaskDelay(loop_delay);
    }
}

// ── Init ────────────────────────────────────────────────────────────────

esp_err_t espnow_modem_init(void)
{
    if (s_tx_task) {
        return ESP_OK;
    }

    esp_err_t err = espnow_transport_init();
    if (err != ESP_OK) {
        return err;
    }
    espnow_transport_set_recv_cb(modem_process_rx_line);

    modem_power_gpio_init();

    BaseType_t tx_created = xTaskCreate(modem_tx_task, "espnow_tx", 6144, NULL, 5, &s_tx_task);
    if (tx_created != pdPASS) {
        return ESP_FAIL;
    }

    sensor_wifi_set_auth_fail_cb(modem_wifi_auth_fail_cb);
    sensor_wifi_set_link_fns(espnow_transport_last_peer_rx_us, espnow_transport_is_paired,
                             ota_update_is_busy);

    ESP_LOGI(TAG, "ESP-NOW sensor link bereit");
    return ESP_OK;
}

// ── Web-Snapshot: alle Sensordaten als JSON-String ──────────────────────

esp_err_t espnow_modem_get_snapshot(char **json_out)
{
    if (!json_out) return ESP_ERR_INVALID_ARG;

    cJSON *root = cJSON_CreateObject();
    if (!root) return ESP_ERR_NO_MEM;

    cJSON_AddNumberToObject(root, "ts", (double)modem_epoch_ms());

    // ctrl ──────────────────────────────────────────────────────────────
    {
        cJSON *j = cJSON_AddObjectToObject(root, "ctrl");
        cJSON_AddBoolToObject(j, "pwr_on",    modem_board_power_on());
        cJSON_AddBoolToObject(j, "radio_on",  s_radio_on);
        cJSON_AddBoolToObject(j, "ac_present", modem_ac_present());
    }

    // imu ───────────────────────────────────────────────────────────────
    {
        bno055_imu_snapshot_t imu = {0};
        bool ok = bno055_imu_get_snapshot(&imu) && imu.valid;
        cJSON *j = cJSON_AddObjectToObject(root, "imu");
        cJSON_AddBoolToObject(j, "valid", ok);
        if (ok) {
            cJSON_AddNumberToObject(j, "yaw",   round2(imu.yaw_deg));
            cJSON_AddNumberToObject(j, "pitch", round2(imu.pitch_deg));
            cJSON_AddNumberToObject(j, "roll",  round2(imu.roll_deg));
            cJSON_AddStringToObject(j, "hdg",   heading_to_compass(imu.yaw_deg));
            cJSON *cal = cJSON_AddObjectToObject(j, "cal");
            cJSON_AddNumberToObject(cal, "sys",  imu.cal_sys);
            cJSON_AddNumberToObject(cal, "gyro", imu.cal_gyro);
            cJSON_AddNumberToObject(cal, "acc",  imu.cal_accel);
            cJSON_AddNumberToObject(cal, "mag",  imu.cal_mag);
            cJSON_AddBoolToObject(j, "calibrated", imu.calibrated);
        }
    }

    // bme ───────────────────────────────────────────────────────────────
    {
        bme680_snapshot_t bme = {0};
        bme680_app_get_snapshot(&bme);
        cJSON *j = cJSON_AddObjectToObject(root, "bme");

        cJSON *out = cJSON_AddObjectToObject(j, "out");
        cJSON_AddBoolToObject(out, "valid", bme.outdoor.valid);
        if (bme.outdoor.valid) {
            cJSON_AddNumberToObject(out, "temp",  round2(bme.outdoor.temperature_c));
            cJSON_AddNumberToObject(out, "rh",    round2(bme.outdoor.humidity_pct));
            cJSON_AddNumberToObject(out, "press", round2(bme.outdoor.pressure_hpa));
            if (bme.outdoor.gas_valid)
                cJSON_AddNumberToObject(out, "gas", round2(bme.outdoor.gas_kohm));
            if (bme.outdoor.iaq_valid) {
                cJSON_AddNumberToObject(out, "iaq",     round2(bme.outdoor.iaq));
                cJSON_AddNumberToObject(out, "iaq_acc", bme.outdoor.iaq_accuracy);
            }
            const char *trend = "steady";
            if (bme.outdoor.press_trend_1h_valid) {
                switch (bme.outdoor.press_trend_1h_state) {
                    case BME680_TREND_FALLING_FAST: trend = "falling_fast"; break;
                    case BME680_TREND_FALLING:       trend = "falling";      break;
                    case BME680_TREND_RISING:        trend = "rising";       break;
                    case BME680_TREND_RISING_FAST:   trend = "rising_fast";  break;
                    default:                         trend = "steady";       break;
                }
            }
            cJSON_AddStringToObject(out, "trend", trend);
        }

        cJSON *in = cJSON_AddObjectToObject(j, "in");
        cJSON_AddBoolToObject(in, "valid", bme.indoor.valid);
        if (bme.indoor.valid) {
            cJSON_AddNumberToObject(in, "temp", round2(bme.indoor.temperature_c));
            cJSON_AddNumberToObject(in, "rh",   round2(bme.indoor.humidity_pct));
            if (bme.indoor.gas_valid)
                cJSON_AddNumberToObject(in, "gas", round2(bme.indoor.gas_kohm));
            if (bme.indoor.iaq_valid) {
                cJSON_AddNumberToObject(in, "iaq",     round2(bme.indoor.iaq));
                cJSON_AddNumberToObject(in, "iaq_acc", bme.indoor.iaq_accuracy);
                cJSON_AddNumberToObject(in, "eco2",    round2(bme.indoor.eco2_ppm));
                cJSON_AddNumberToObject(in, "bvoc",    round2(bme.indoor.bvoc_ppm));
            }
        }
    }

    // bat ───────────────────────────────────────────────────────────────
    {
        int mv = 0;
        cJSON *j = cJSON_AddObjectToObject(root, "bat");
        bool b1_ok = (analog_read_mv_avg(SENSOR_BATT1_ADC_CHANNEL, &mv, 3) == ESP_OK) && (mv > 1000);
        cJSON_AddNumberToObject(j, "b1",  b1_ok ? round2(mv / 1000.0) : 0.0);
        cJSON_AddBoolToObject(j,   "nc1", !b1_ok);
        bool b2_ok = (analog_read_mv_avg(SENSOR_BATT2_ADC_CHANNEL, &mv, 3) == ESP_OK) && (mv > 1000);
        cJSON_AddNumberToObject(j, "b2",  b2_ok ? round2(mv / 1000.0) : 0.0);
        cJSON_AddBoolToObject(j,   "nc2", !b2_ok);
    }

    // tank ──────────────────────────────────────────────────────────────
    {
        // Gleiche Quellenwahl wie im tank-Topic
        cJSON *j = cJSON_AddObjectToObject(root, "tank");
        const tank_reading_t r1 = tank_read(1), r2 = tank_read(2);
        char src_str[2] = {0};

        double t1_l = r1.ok ? (r1.pct / 100.0) * 100.0 : 0.0;
        double t1_rate = (r1.src != 'S') ? s_tank1_state.rate2h : 0.0;
        cJSON_AddNumberToObject(j, "t1",       lround(r1.pct));
        cJSON_AddBoolToObject(j,   "nc1",      !r1.ok);
        src_str[0] = r1.src;
        cJSON_AddStringToObject(j, "s1",       src_str);
        cJSON_AddNumberToObject(j, "t1_l",     round2(t1_l));
        cJSON_AddNumberToObject(j, "t1_rate2h", round2(t1_rate));
        cJSON_AddNumberToObject(j, "t1_rest_h", round2((t1_rate < -0.1 && t1_l > 0.0) ? t1_l / -t1_rate : 0.0));

        double t2_l = r2.ok ? (r2.pct / 100.0) * 92.0 : 0.0;
        double t2_rate = (r2.src != 'S') ? s_tank2_state.rate2h : 0.0;
        cJSON_AddNumberToObject(j, "t2",       lround(r2.pct));
        cJSON_AddBoolToObject(j,   "nc2",      !r2.ok);
        src_str[0] = r2.src;
        cJSON_AddStringToObject(j, "s2",       src_str);
        cJSON_AddNumberToObject(j, "t2_l",     round2(t2_l));
        cJSON_AddNumberToObject(j, "t2_rate2h", round2(t2_rate));
        cJSON_AddNumberToObject(j, "t2_rest_h", round2((t2_rate > 0.1) ? (92.0 - t2_l) / t2_rate : 0.0));

        // Rohspannungen beider Sensoren, unabhängig von der aktiven Quelle
        // (Einmessen von FULL_MV und Stufenschwellen, nur im Web-JSON)
        const struct { const char *key; int ch; } raw[] = {
            { "v1_mv",  SENSOR_TANK1_ADC_CHANNEL },
            { "v2_mv",  SENSOR_TANK2_ADC_CHANNEL },
#if SENSOR_BOARD_REV >= 6
            { "st1_mv", SENSOR_TANK1_STAGE_ADC_CHANNEL },
            { "st2_mv", SENSOR_TANK2_STAGE_ADC_CHANNEL },
#endif
        };
        for (size_t i = 0; i < sizeof(raw) / sizeof(raw[0]); i++) {
            int raw_mv = 0;
            if (analog_read_mv_avg(raw[i].ch, &raw_mv, 3) == ESP_OK) {
                cJSON_AddNumberToObject(j, raw[i].key, raw_mv);
            }
        }
    }

    // hx + gas ──────────────────────────────────────────────────────────
    {
        gas_source_snapshot_t gs;
        gas_source_get_snapshot(&gs);
        const hx711_snapshot_t hx = gs.w;
        bool nc = !(hx.valid_a || hx.valid_b);

        cJSON *jh = cJSON_AddObjectToObject(root, "hx");
        cJSON_AddStringToObject(jh, "src", gas_source_name(gs.src));
        cJSON_AddBoolToObject(jh, "nc", nc);
        add_gas_bee_info(jh, &gs);
        if (hx.valid_a) cJSON_AddNumberToObject(jh, "a", round2(hx.kg_a));
        if (hx.valid_b) cJSON_AddNumberToObject(jh, "b", round2(hx.kg_b));

        const double fill_kg = SENSOR_GAS_FILL_KG;
        const double tare_kg = SENSOR_GAS_TARE_KG;
        const double no_bottle_thr = SENSOR_GAS_NO_BOTTLE_THRESHOLD_KG;
        double net_a = hx.valid_a ? hx.kg_a : 0.0;
        double net_b = hx.valid_b ? hx.kg_b : 0.0;
        // Gleiche Regel wie im gas-Topic: GasBee unter Schwelle = leer, nicht nc
        const bool bee = (gs.src == GAS_SRC_GASBEE);
        bool empty_a = hx.valid_a && net_a < no_bottle_thr;
        bool empty_b = hx.valid_b && net_b < no_bottle_thr;
        bool nc_a = !hx.valid_a || (!bee && empty_a) || gas_cal_active(0);
        bool nc_b = !hx.valid_b || (!bee && empty_b) || gas_cal_active(1);

        cJSON *jg = cJSON_AddObjectToObject(root, "gas");
        cJSON_AddBoolToObject(jg, "nc",   nc_a && nc_b);
        cJSON_AddBoolToObject(jg, "nc_a", nc_a);
        cJSON_AddBoolToObject(jg, "nc_b", nc_b);
        if (!(nc_a && nc_b)) {
            int active = (s_gas_active_override >= 0)
                         ? s_gas_active_override : SENSOR_GAS_ACTIVE_DEFAULT;
            if (active < 0) {
                if (!nc_a && !empty_a) active = 0;
                else if (!nc_b && !empty_b) active = 1;
            }
            double net = (active == 0) ? net_a : (active == 1) ? net_b : 0.0;
            double pct = 0.0, pct_a = 0.0, pct_b = 0.0;
            if (fill_kg > 0.0) {
                double leer_a = (s_gas_state.ref_full_a > 0.0f) ? s_gas_state.ref_full_a - fill_kg : tare_kg;
                double leer_b = (s_gas_state.ref_full_b > 0.0f) ? s_gas_state.ref_full_b - fill_kg : tare_kg;
                pct_a = nc_a ? 0.0 : ((net_a - leer_a) / fill_kg) * 100.0;
                pct_b = nc_b ? 0.0 : ((net_b - leer_b) / fill_kg) * 100.0;
                pct   = (active == 0) ? pct_a : (active == 1) ? pct_b : 0.0;
            }
            if (pct_a < 0.0) { pct_a = 0.0; } else if (pct_a > 100.0) { pct_a = 100.0; }
            if (pct_b < 0.0) { pct_b = 0.0; } else if (pct_b > 100.0) { pct_b = 100.0; }
            if (pct   < 0.0) { pct   = 0.0; } else if (pct   > 100.0) { pct   = 100.0; }
            double leer_active = (active == 0)
                ? ((s_gas_state.ref_full_a > 0.0f) ? s_gas_state.ref_full_a - fill_kg : tare_kg)
                : ((s_gas_state.ref_full_b > 0.0f) ? s_gas_state.ref_full_b - fill_kg : tare_kg);
            double rest_h = (s_gas_state.rate2h > 0.05 && net > leer_active)
                            ? (net - leer_active) / s_gas_state.rate2h : 0.0;
            cJSON_AddNumberToObject(jg, "active", active);
            cJSON_AddNumberToObject(jg, "net",    round2(net));
            cJSON_AddNumberToObject(jg, "pct",    round2(pct));
            cJSON_AddNumberToObject(jg, "pct_a",  round2(pct_a));
            cJSON_AddNumberToObject(jg, "pct_b",  round2(pct_b));
            cJSON_AddNumberToObject(jg, "rate1h", round2(s_gas_state.rate1h));
            cJSON_AddNumberToObject(jg, "rate2h", round2(s_gas_state.rate2h));
            cJSON_AddNumberToObject(jg, "rest_h", round2(rest_h));
        }
    }

    *json_out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return (*json_out) ? ESP_OK : ESP_ERR_NO_MEM;
}

// ── Web-Command API ─────────────────────────────────────────────────────

static void shutdown_timer_cb(void *arg)
{
    (void)arg;
    deep_sleep_enter(); // kehrt nicht zurück
}

static esp_err_t execute_cmd_with_root(const cJSON *root, const char *cmd)
{
    esp_err_t err = ESP_OK;
    bool handled  = modem_execute_command(root, cmd, &err);
    if (!handled)  return ESP_ERR_NOT_FOUND;
    if (err != ESP_OK) return err;

    if (s_shutdown_pending) {
        s_shutdown_pending = false;
        esp_timer_handle_t t;
        const esp_timer_create_args_t targs = {
            .callback = shutdown_timer_cb,
            .name     = "web_shutdown",
        };
        if (esp_timer_create(&targs, &t) == ESP_OK) {
            esp_timer_start_once(t, 500000); // 500 ms
        }
    }
    return ESP_OK;
}

esp_err_t espnow_modem_execute_cmd(const char *cmd)
{
    if (!cmd || cmd[0] == '\0') return ESP_ERR_INVALID_ARG;
    return execute_cmd_with_root(NULL, cmd);
}

esp_err_t espnow_modem_execute_cmd_json(const cJSON *root)
{
    if (!root) return ESP_ERR_INVALID_ARG;
    const cJSON *cmd_item = cJSON_GetObjectItemCaseSensitive(root, "cmd");
    const char *cmd = cJSON_GetStringValue(cmd_item);
    if (!cmd || cmd[0] == '\0') return ESP_ERR_INVALID_ARG;
    return execute_cmd_with_root(root, cmd);
}

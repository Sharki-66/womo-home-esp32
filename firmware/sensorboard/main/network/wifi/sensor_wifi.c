/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * WiFi STA-Modul des Sensorboards – folgt dem Display.
 *
 * ESP-NOW zum Display geht nur auf demselben Funkkanal. Das Display bestimmt
 * Netz und Kanal und meldet beides im hb (sensor_wifi_display_info). Daraus
 * folgt (Konstanten WOMO_ESPNOW_SEARCH_* / WOMO_WIFI_* in womo_config.h):
 *
 * - Kanal: Das Funkteil gehört dem Kanal des Displays. Mit dem eigenen WLAN wird
 *   nur auf diesem Kanal verbunden (kurze Suche nur dort, dann gezielt
 *   verbinden). Landet die Verbindung trotzdem auf einem anderen Kanal (Netz aus
 *   mehreren APs gleichen Namens), wird sie getrennt.
 * - Netz: Ist das Display in einem anderen Netz als das Sensorboard, fragt das
 *   Sensorboard per wifi_pass_request nach den Zugangsdaten (Antwort: wifi_config
 *   → Probebetrieb). Heilt z. B. eine verlorene Quittung beim WLAN-Wechsel.
 * - Suche: Kommt WOMO_ESPNOW_SEARCH_AFTER_MS nichts vom Display, wird das WLAN
 *   getrennt und das Display auf allen Kanälen gesucht (je
 *   WOMO_ESPNOW_SEARCH_DWELL_MS). Ohne Erfolg Pause mit wachsendem Abstand, das
 *   WLAN läuft dazwischen normal weiter (Web-Dashboard).
 * - Probebetrieb neuer Zugangsdaten (wifi_config): erst nach GOT_IP im
 *   richtigen Netz ins NVS, sonst nach SENSOR_WIFI_RETRY_MAX Fehlversuchen bzw.
 *   WOMO_WIFI_TRIAL_TIMEOUT_MS zurück auf die gespeicherten Daten.
 *
 * Alle Aufrufe an den WLAN-Treiber (connect, disconnect, set_config, Scan,
 * set_channel) macht nur wifi_ctl_task. Event-Handler und öffentliche
 * Funktionen setzen nur Merker und wecken den Task. Dadurch kein Wettlauf
 * zwischen Retry, Reconnect, Probebetrieb und Eco (vorher: Probebetrieb
 * speicherte falsche Daten, ACK zu wifi_config ging erst nach dem Wechsel raus).
 *
 * Kanal des Displays steht im NVS (wifi_cfg/home_ch), damit nach einem Neustart
 * zuerst dort gesucht wird. Ohne Wissen über das Display (nie gehört) gilt das
 * bisherige Verhalten: Router-Kanal absuchen, alle paar Minuten alle Kanäle.
 * mDNS: womo-sensor.local
 */

#include "network/wifi/sensor_wifi.h"

#include "esp_event.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "mdns.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sensor_config.h"

#include <string.h>

#define TAG "sensor_wifi"

#define WIFI_NVS_KEY_HOME_CH   "home_ch"
#define WIFI_CTL_TICK_MS       250
#define WIFI_CTL_STACK         5120     // cJSON in der Zugangsdaten-Anfrage (Callback)
#define WIFI_DISC_WAIT_MS      2000
#define WIFI_TRIAL_DELAY_MS    400      // erst cmd_ack senden lassen, dann wechseln
#define WIFI_DISC_BIT          BIT0

static EventGroupHandle_t s_evt_group  = NULL;
static esp_netif_t       *s_sta_netif  = NULL;
static TaskHandle_t       s_ctl_task   = NULL;
static bool               s_initialized = false;
static char               s_ip_str[16] = "";

// ── Zustand (nur wifi_ctl_task schreibt, außer den markierten Merkern) ─────
static char     s_saved_ssid[33] = "";
static char     s_saved_pass[65] = "";
static bool     s_sta_started   = false;
static bool     s_connecting    = false;      // esp_wifi_connect() läuft
static bool     s_switching     = false;      // gewollte Trennung, Event ignorieren
static bool     s_searching     = false;      // Kanalsuche nach dem Display läuft
static int      s_retry_count   = 0;
static uint8_t  s_wlan_channel  = 0;          // Kanal der letzten eigenen Verbindung
static int64_t  s_last_full_us  = 0;          // letzte Suche über alle Kanäle
static int64_t  s_next_probe_us = 0;
static int64_t  s_next_search_us = 0;
static int64_t  s_search_backoff_ms = WOMO_ESPNOW_SEARCH_BACKOFF_MIN_MS;
static int64_t  s_cred_req_us   = 0;          // letzte Zugangsdaten-Anfrage
static int64_t  s_start_us      = 0;
// Nach wifi_config wechselt das Display erst danach selbst: so lange nicht nach
// dessen (noch alten) Zugangsdaten fragen und nicht wegen des Kanals trennen.
static int64_t  s_switch_grace_until_us = 0;
#define WIFI_SWITCH_GRACE_MS   60000

// Display (aus dem hb, sensor_wifi_display_info → Task)
static volatile uint8_t s_disp_ch     = 0;    // Kanal des Displays (auch aus NVS)
static bool             s_disp_live   = false;// seit dem Start vom Display gehört
static char             s_disp_ssid[33] = "";

// Probebetrieb neuer Zugangsdaten
static volatile bool s_trial_active = false;
static char          s_trial_ssid[33] = "";
static char          s_trial_pass[65] = "";
static int64_t       s_trial_start_us = 0;

// Merker von außen (Event-Handler, ESP-NOW-RX, Eco) → Task
static portMUX_TYPE  s_req_lock = portMUX_INITIALIZER_UNLOCKED;
static volatile bool s_evt_started   = false;
static volatile bool s_evt_got_ip    = false;
static volatile bool s_evt_disc      = false;
static volatile uint8_t s_evt_reason = 0;
static volatile bool s_req_trial     = false;
static char          s_req_ssid[33]  = "";
static char          s_req_pass[65]  = "";
static int64_t       s_req_trial_us  = 0;
static volatile bool s_req_info      = false;
static volatile uint8_t s_req_info_ch = 0;
static char          s_req_info_ssid[33] = "";
static volatile bool s_paused        = false;  // Eco: WLAN bewusst getrennt
static volatile bool s_req_pause_chg = false;
static volatile bool s_req_park      = false;

static sensor_wifi_auth_fail_cb_t s_auth_fail_cb = NULL;   // sendet wifi_pass_request
static int64_t (*s_link_rx_fn)(void) = NULL;               // letzter Frame vom Display (us)
static bool    (*s_link_known_fn)(void) = NULL;            // Display gekoppelt?
static bool    (*s_busy_fn)(void) = NULL;                  // z. B. OTA läuft

static void ctl_wake(void)
{
    if (s_ctl_task) xTaskNotifyGive(s_ctl_task);
}

// ── NVS ─────────────────────────────────────────────────────────────────

static void wifi_load_credentials(char *ssid, size_t ssid_sz, char *pass, size_t pass_sz)
{
    strlcpy(ssid, SENSOR_WIFI_DEFAULT_SSID, ssid_sz);
    strlcpy(pass, SENSOR_WIFI_DEFAULT_PASS, pass_sz);
    nvs_handle_t nvs;
    if (nvs_open(SENSOR_WIFI_NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) {
        ESP_LOGI(TAG, "NVS: keine WiFi-Config gespeichert, nutze Defaults");
        return;
    }
    size_t len = ssid_sz;
    if (nvs_get_str(nvs, SENSOR_WIFI_NVS_KEY_SSID, ssid, &len) == ESP_OK) {
        ESP_LOGI(TAG, "NVS: SSID geladen: %s", ssid);
    }
    len = pass_sz;
    nvs_get_str(nvs, SENSOR_WIFI_NVS_KEY_PASS, pass, &len);
    uint8_t ch = 0;
    if (nvs_get_u8(nvs, WIFI_NVS_KEY_HOME_CH, &ch) == ESP_OK && ch >= 1 && ch <= 13) {
        s_disp_ch = ch;
        ESP_LOGI(TAG, "NVS: Kanal des Displays zuletzt %u", ch);
    }
    nvs_close(nvs);
}

static void wifi_save_credentials(const char *ssid, const char *pass)
{
    nvs_handle_t nvs;
    if (nvs_open(SENSOR_WIFI_NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) {
        ESP_LOGE(TAG, "NVS nicht beschreibbar");
        return;
    }
    nvs_set_str(nvs, SENSOR_WIFI_NVS_KEY_SSID, ssid);
    nvs_set_str(nvs, SENSOR_WIFI_NVS_KEY_PASS, pass);
    nvs_commit(nvs);
    nvs_close(nvs);
    ESP_LOGI(TAG, "NVS: Credentials gespeichert (SSID=\"%s\")", ssid);
}

static void wifi_save_disp_channel(uint8_t ch)
{
    nvs_handle_t nvs;
    if (nvs_open(SENSOR_WIFI_NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) return;
    nvs_set_u8(nvs, WIFI_NVS_KEY_HOME_CH, ch);
    nvs_commit(nvs);
    nvs_close(nvs);
}

// ── Treiber-Aufrufe (nur wifi_ctl_task) ─────────────────────────────────

/* Kanal für ESP-NOW: Display bekannt → sein Kanal, sonst letzter eigener WLAN-Kanal,
 * sonst Ersatzkanal. */
static uint8_t espnow_channel(void)
{
    if (s_disp_ch) return s_disp_ch;
    if (s_wlan_channel) return s_wlan_channel;
    return WOMO_ESPNOW_CHANNEL_FALLBACK;
}

static void park_channel(void)
{
    if (sensor_wifi_is_connected() || s_connecting) return;
    esp_err_t err = esp_wifi_set_channel(espnow_channel(), WIFI_SECOND_CHAN_NONE);
    if (err != ESP_OK) {
        ESP_LOGD(TAG, "Kanal %u nicht gesetzt: %s", espnow_channel(), esp_err_to_name(err));
    }
}

/* scan_ch = 0: stärksten AP auf allen Kanälen, sonst gezielt auf diesem Kanal */
static esp_err_t apply_config(const char *ssid, const char *pass, uint8_t scan_ch)
{
    wifi_config_t c = {0};
    strlcpy((char *)c.sta.ssid, ssid, sizeof(c.sta.ssid));
    strlcpy((char *)c.sta.password, pass, sizeof(c.sta.password));
    c.sta.threshold.authmode = (strlen(pass) > 0) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    c.sta.pmf_cfg.capable = true;
    if (scan_ch) {
        c.sta.channel = scan_ch;
        c.sta.scan_method = WIFI_FAST_SCAN;
    } else {
        c.sta.channel = 0;
        c.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
        c.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    }
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &c);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "set_config(\"%s\") fehlgeschlagen: %s", ssid, esp_err_to_name(err));
    }
    return err;
}

/* Bestehende Verbindung bzw. laufenden Versuch trennen, ohne dass der
 * Event-Pfad neu verbindet; wartet auf das DISCONNECTED-Ereignis. */
static void disconnect_quiet(void)
{
    if (!s_sta_started) return;
    if (!sensor_wifi_is_connected() && !s_connecting) return;
    s_switching = true;
    xEventGroupClearBits(s_evt_group, WIFI_DISC_BIT);
    if (esp_wifi_disconnect() == ESP_OK) {
        xEventGroupWaitBits(s_evt_group, WIFI_DISC_BIT, pdTRUE, pdFALSE,
                            pdMS_TO_TICKS(WIFI_DISC_WAIT_MS));
    }
    s_switching = false;
    s_connecting = false;
    s_ip_str[0] = '\0';
    taskENTER_CRITICAL(&s_req_lock);
    s_evt_disc = false;   // eigenes Ereignis, nicht auswerten
    taskEXIT_CRITICAL(&s_req_lock);
}

static void connect_with(const char *ssid, const char *pass, uint8_t scan_ch)
{
    if (!s_sta_started || s_paused || s_searching) return;
    disconnect_quiet();
    if (apply_config(ssid, pass, scan_ch) != ESP_OK) return;
    s_connecting = true;
    if (scan_ch == 0) s_last_full_us = esp_timer_get_time();
    esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) {
        s_connecting = false;
        ESP_LOGW(TAG, "esp_wifi_connect: %s", esp_err_to_name(err));
    }
}

/* Kurze aktive Suche nach ssid nur auf Kanal ch (ESP-NOW läuft weiter). */
static bool probe_channel(const char *ssid, uint8_t ch)
{
    if (!ch) return false;
    wifi_scan_config_t scan = {
        .ssid = (uint8_t *)ssid,
        .channel = ch,
        .show_hidden = false,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time.active = { .min = 0, .max = WOMO_WIFI_PROBE_SCAN_MS },
    };
    if (esp_wifi_scan_start(&scan, true) != ESP_OK) return false;
    uint16_t n = 0;
    esp_wifi_scan_get_ap_num(&n);
    esp_wifi_clear_ap_list();
    park_channel();
    return n > 0;
}

static int64_t link_last_rx_us(void) { return s_link_rx_fn ? s_link_rx_fn() : 0; }

/* Display hörbar? (Frame innerhalb WOMO_ESPNOW_LINK_DEAD_MS) */
static bool display_alive(int64_t now)
{
    int64_t rx = link_last_rx_us();
    return rx > 0 && (now - rx) < (int64_t)WOMO_ESPNOW_LINK_DEAD_MS * 1000;
}

static void request_credentials(int64_t now, int64_t min_interval_ms, const char *why)
{
    if (!s_auth_fail_cb) return;
    if (s_cred_req_us && (now - s_cred_req_us) < min_interval_ms * 1000) return;
    s_cred_req_us = now;
    ESP_LOGW(TAG, "Frage Display nach Zugangsdaten (%s)", why);
    s_auth_fail_cb();
}

// ── Probebetrieb ────────────────────────────────────────────────────────

static void trial_end_revert(const char *why)
{
    ESP_LOGW(TAG, "Neue SSID \"%s\" %s – zurück auf \"%s\"", s_trial_ssid, why, s_saved_ssid);
    s_trial_active = false;
    s_retry_count = 0;
    connect_with(s_saved_ssid, s_saved_pass, s_disp_live ? s_disp_ch : 0);
}

static void trial_start(const char *ssid, const char *pass)
{
    bool same_as_saved = strcmp(ssid, s_saved_ssid) == 0 && strcmp(pass, s_saved_pass) == 0;
    if (s_trial_active && strcmp(ssid, s_trial_ssid) == 0 && strcmp(pass, s_trial_pass) == 0) {
        return;   // Wiederholung desselben Kommandos
    }
    if (same_as_saved) {
        if (sensor_wifi_is_connected() || s_connecting) {
            ESP_LOGI(TAG, "Credentials unverändert (SSID=\"%s\")", ssid);
            return;
        }
        // gleiche Daten, aber nicht verbunden → normal neu verbinden, kein Probebetrieb
        s_trial_active = false;
        s_retry_count = 0;
        connect_with(s_saved_ssid, s_saved_pass, s_disp_live ? s_disp_ch : 0);
        return;
    }
    ESP_LOGI(TAG, "Teste neue Credentials: SSID=\"%s\"", ssid);
    s_switch_grace_until_us = esp_timer_get_time() + (int64_t)WIFI_SWITCH_GRACE_MS * 1000;
    strlcpy(s_trial_ssid, ssid, sizeof(s_trial_ssid));
    strlcpy(s_trial_pass, pass, sizeof(s_trial_pass));
    s_trial_active = true;
    s_trial_start_us = esp_timer_get_time();
    s_retry_count = 0;
    // Ist das Display schon in diesem Netz (Antwort auf wifi_pass_request): gleich auf
    // seinem Kanal. Sonst (WLAN-Wechsel, Display wechselt erst danach) stärksten AP
    // auf allen Kanälen; danach folgt die Kanalsuche dem Display.
    bool disp_here = s_disp_live && s_disp_ch && strcmp(s_disp_ssid, s_trial_ssid) == 0;
    connect_with(s_trial_ssid, s_trial_pass, disp_here ? s_disp_ch : 0);
}

// ── Ereignisse auswerten ────────────────────────────────────────────────

static void on_got_ip(int64_t now)
{
    s_connecting = false;
    s_retry_count = 0;
    uint8_t ch = 0;
    wifi_second_chan_t second;
    esp_wifi_get_channel(&ch, &second);
    wifi_ap_record_t ap = {0};
    esp_wifi_sta_get_ap_info(&ap);
    ESP_LOGI(TAG, "✓ Verbunden mit \"%s\", IP: %s (Kanal %u)", (const char *)ap.ssid, s_ip_str, ch);

    if (s_trial_active) {
        if (strncmp((const char *)ap.ssid, s_trial_ssid, sizeof(ap.ssid)) == 0) {
            ESP_LOGI(TAG, "Neue Zugangsdaten bestätigt: SSID=\"%s\"", s_trial_ssid);
            strlcpy(s_saved_ssid, s_trial_ssid, sizeof(s_saved_ssid));
            strlcpy(s_saved_pass, s_trial_pass, sizeof(s_saved_pass));
            wifi_save_credentials(s_saved_ssid, s_saved_pass);
            s_trial_active = false;
        } else {
            // altes Netz hat sich dazwischengeschoben → neu im Probe-Netz versuchen
            ESP_LOGW(TAG, "Probebetrieb: mit \"%s\" statt \"%s\" verbunden", (const char *)ap.ssid, s_trial_ssid);
            connect_with(s_trial_ssid, s_trial_pass, 0);
            return;
        }
    }
    s_wlan_channel = ch;

    // Netz aus mehreren APs: an einem AP auf anderem Kanal als das Display gelandet?
    if (s_disp_live && s_disp_ch && ch != s_disp_ch && display_alive(now) &&
        now >= s_switch_grace_until_us) {
        ESP_LOGW(TAG, "AP auf Kanal %u, Display auf Kanal %u – trenne, verbinde dort", ch, s_disp_ch);
        disconnect_quiet();
        park_channel();
        s_next_probe_us = now;   // gleich gezielt auf dem Display-Kanal versuchen
    }
}

static void on_disconnected(uint8_t reason, int64_t now)
{
    s_connecting = false;
    if (s_paused || s_searching) {
        park_channel();
        return;
    }
    if (s_trial_active) {
        s_retry_count++;
        if (s_retry_count >= SENSOR_WIFI_RETRY_MAX) {
            trial_end_revert("nicht erreichbar");
        } else {
            ESP_LOGW(TAG, "Neue SSID: Retry %d/%d (reason=%u)", s_retry_count, SENSOR_WIFI_RETRY_MAX, reason);
            bool disp_here = s_disp_live && s_disp_ch && strcmp(s_disp_ssid, s_trial_ssid) == 0;
            connect_with(s_trial_ssid, s_trial_pass, disp_here ? s_disp_ch : 0);
        }
        return;
    }
    bool no_ap = reason == WIFI_REASON_NO_AP_FOUND ||
                 reason == WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY ||
                 reason == WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD ||
                 reason == WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD;
    if (no_ap) {
        park_channel();
        ESP_LOGW(TAG, "Router nicht gefunden (reason=%u), ESP-NOW-Kanal %u", reason, espnow_channel());
    } else if (s_retry_count < SENSOR_WIFI_RETRY_MAX) {
        s_retry_count++;
        ESP_LOGW(TAG, "Verbindung verloren (reason=%u), Retry %d/%d", reason, s_retry_count, SENSOR_WIFI_RETRY_MAX);
        connect_with(s_saved_ssid, s_saved_pass, s_disp_ch);
    } else {
        ESP_LOGW(TAG, "Max Retries erreicht (reason=%u) – Passwort falsch?", reason);
        s_retry_count = 0;
        park_channel();
        if (display_alive(now)) {
            request_credentials(now, WOMO_WIFI_AUTHFAIL_REQ_INTERVAL_MS, "Anmeldung gescheitert");
        }
    }
}

static void on_display_info(uint8_t ch, const char *ssid, int64_t now)
{
    if (ch >= 1 && ch <= 13 && ch != s_disp_ch) {
        ESP_LOGI(TAG, "Display funkt auf Kanal %u", ch);
        s_disp_ch = ch;
        wifi_save_disp_channel(ch);
    }
    if (!s_disp_live) {
        s_disp_live = true;
        s_next_probe_us = now;
        ESP_LOGI(TAG, "Display gehört: Kanal %u, Netz \"%s\"", ch, ssid[0] ? ssid : "(kein WLAN)");
    }
    strlcpy(s_disp_ssid, ssid, sizeof(s_disp_ssid));
    s_search_backoff_ms = WOMO_ESPNOW_SEARCH_BACKOFF_MIN_MS;

    // Display in einem anderen Netz → Zugangsdaten holen (Antwort: wifi_config)
    if (ssid[0] && !s_trial_active && strcmp(ssid, s_saved_ssid) != 0 &&
        now >= s_switch_grace_until_us) {
        request_credentials(now, WOMO_WIFI_CRED_REQ_INTERVAL_MS, "Display in anderem Netz");
    }
}

// ── Kanalsuche nach dem Display ─────────────────────────────────────────

static void search_display(int64_t now)
{
    ESP_LOGW(TAG, "Seit %lld s nichts vom Display – suche es auf allen Kanälen",
             (long long)((now - (link_last_rx_us() ? link_last_rx_us() : s_start_us)) / 1000000));
    disconnect_quiet();
    s_searching = true;

    uint8_t order[14];
    int n = 0;
    if (s_disp_ch) order[n++] = s_disp_ch;
    for (uint8_t ch = 1; ch <= 13; ch++) {
        if (ch != s_disp_ch) order[n++] = ch;
    }
    uint8_t found = 0;
    for (int i = 0; i < n && !found; i++) {
        if (esp_wifi_set_channel(order[i], WIFI_SECOND_CHAN_NONE) != ESP_OK) continue;
        int64_t t0 = esp_timer_get_time();
        while (esp_timer_get_time() - t0 < (int64_t)WOMO_ESPNOW_SEARCH_DWELL_MS * 1000) {
            if (link_last_rx_us() > t0) {
                found = order[i];
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
    s_searching = false;
    now = esp_timer_get_time();

    if (found) {
        ESP_LOGW(TAG, "Display auf Kanal %u gefunden", found);
        if (found != s_disp_ch) {
            s_disp_ch = found;
            wifi_save_disp_channel(found);
        }
        s_disp_live = true;
        s_search_backoff_ms = WOMO_ESPNOW_SEARCH_BACKOFF_MIN_MS;
        s_next_search_us = now;
        s_next_probe_us = now;   // eigenes WLAN gleich auf diesem Kanal versuchen
    } else {
        ESP_LOGW(TAG, "Display nicht gefunden – nächste Suche in %lld s",
                 (long long)(s_search_backoff_ms / 1000));
        s_next_search_us = now + s_search_backoff_ms * 1000;
        s_search_backoff_ms *= 2;
        if (s_search_backoff_ms > WOMO_ESPNOW_SEARCH_BACKOFF_MAX_MS) {
            s_search_backoff_ms = WOMO_ESPNOW_SEARCH_BACKOFF_MAX_MS;
        }
        s_disp_live = false;     // bis zum nächsten hb normal (auch über alle Kanäle) verbinden
        s_next_probe_us = now;
    }
    park_channel();
}

// ── Steuer-Task ─────────────────────────────────────────────────────────

static void wifi_ctl_task(void *arg)
{
    (void)arg;
    s_start_us = esp_timer_get_time();
    s_next_search_us = s_start_us + (int64_t)WOMO_ESPNOW_SEARCH_AFTER_MS * 1000;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(WIFI_CTL_TICK_MS));
        const int64_t now = esp_timer_get_time();

        // Merker abholen
        bool started, got_ip, disc, trial, info, pause_chg, park;
        uint8_t reason, info_ch;
        char req_ssid[33], req_pass[65], info_ssid[33];
        taskENTER_CRITICAL(&s_req_lock);
        started = s_evt_started;  s_evt_started = false;
        got_ip  = s_evt_got_ip;   s_evt_got_ip = false;
        disc    = s_evt_disc;     s_evt_disc = false;
        reason  = s_evt_reason;
        trial   = s_req_trial && (now - s_req_trial_us) >= (int64_t)WIFI_TRIAL_DELAY_MS * 1000;
        if (trial) {
            s_req_trial = false;
            memcpy(req_ssid, s_req_ssid, sizeof(req_ssid));
            memcpy(req_pass, s_req_pass, sizeof(req_pass));
        }
        info    = s_req_info;     s_req_info = false;
        info_ch = s_req_info_ch;
        memcpy(info_ssid, s_req_info_ssid, sizeof(info_ssid));
        pause_chg = s_req_pause_chg; s_req_pause_chg = false;
        park    = s_req_park;     s_req_park = false;
        taskEXIT_CRITICAL(&s_req_lock);

        if (started) {
            s_sta_started = true;
            ESP_LOGI(TAG, "STA gestartet");
            if (!s_paused) {
                // Kanal des Displays aus dem NVS: zuerst dort (gleicher AP wie das Display),
                // sonst stärksten AP überall. Liegt er falsch, korrigiert die Kanalsuche.
                connect_with(s_saved_ssid, s_saved_pass, s_disp_ch);
            }
        }
        if (disc)   on_disconnected(reason, now);
        if (got_ip) on_got_ip(now);
        if (info)   on_display_info(info_ch, info_ssid, now);
        if (trial)  trial_start(req_ssid, req_pass);
        if (park)   park_channel();

        if (pause_chg) {
            if (s_paused) {
                ESP_LOGI(TAG, "Eco: WLAN-Verbindung wird getrennt");
                disconnect_quiet();
                park_channel();
            } else {
                ESP_LOGI(TAG, "Eco beendet: WLAN wieder erlaubt");
                s_retry_count = 0;
                s_next_probe_us = now;   // über die Probe, nicht blind über alle Kanäle
            }
        }

        if (!s_sta_started) continue;

        // Probebetrieb ohne Ergebnis → zurück
        if (s_trial_active && (now - s_trial_start_us) > (int64_t)WOMO_WIFI_TRIAL_TIMEOUT_MS * 1000 &&
            !sensor_wifi_is_connected()) {
            trial_end_revert("Zeit abgelaufen");
        }

        // Display verloren → Kanalsuche (nicht während OTA/Probebetrieb)
        bool known = s_link_known_fn ? s_link_known_fn() : false;
        int64_t rx = link_last_rx_us();
        int64_t silent_since = rx ? rx : s_start_us;
        if (known && !s_trial_active && !(s_busy_fn && s_busy_fn()) &&
            (now - silent_since) > (int64_t)WOMO_ESPNOW_SEARCH_AFTER_MS * 1000 &&
            now >= s_next_search_us) {
            search_display(now);
            continue;
        }

        // Eigenes WLAN wiederherstellen
        if (s_paused || s_trial_active || s_connecting || sensor_wifi_is_connected()) continue;
        if (now < s_next_probe_us) continue;
        s_next_probe_us = now + (int64_t)WOMO_WIFI_PROBE_INTERVAL_MS * 1000;

        if (s_disp_live && s_disp_ch) {
            // Display bekannt: nur auf seinem Kanal, nie über alle (würde es verlieren)
            if (probe_channel(s_saved_ssid, s_disp_ch)) {
                ESP_LOGI(TAG, "\"%s\" auf Kanal %u (Display) gefunden, verbinde", s_saved_ssid, s_disp_ch);
                s_retry_count = 0;
                connect_with(s_saved_ssid, s_saved_pass, s_disp_ch);
            }
        } else {
            // Display unbekannt: bisheriges Verhalten (Router-Kanal, selten alle Kanäle)
            const int64_t full_us = 1000LL * (s_wlan_channel ? WOMO_WIFI_FULL_SCAN_KNOWN_MS
                                                             : WOMO_WIFI_FULL_SCAN_UNKNOWN_MS);
            if (now - s_last_full_us >= full_us) {
                ESP_LOGI(TAG, "Suche \"%s\" auf allen Kanälen", s_saved_ssid);
                s_retry_count = 0;
                connect_with(s_saved_ssid, s_saved_pass, 0);
            } else if (probe_channel(s_saved_ssid, espnow_channel())) {
                ESP_LOGI(TAG, "\"%s\" auf Kanal %u gefunden, verbinde", s_saved_ssid, espnow_channel());
                s_retry_count = 0;
                connect_with(s_saved_ssid, s_saved_pass, espnow_channel());
            }
        }
    }
}

// ── Event Handler (nur Merker setzen) ───────────────────────────────────

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        taskENTER_CRITICAL(&s_req_lock);
        s_evt_started = true;
        taskEXIT_CRITICAL(&s_req_lock);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_ip_str[0] = '\0';
        if (s_switching) {
            xEventGroupSetBits(s_evt_group, WIFI_DISC_BIT);   // gewollte Trennung
            return;
        }
        taskENTER_CRITICAL(&s_req_lock);
        s_evt_disc = true;
        s_evt_reason = ((wifi_event_sta_disconnected_t *)data)->reason;
        taskEXIT_CRITICAL(&s_req_lock);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)data;
        snprintf(s_ip_str, sizeof(s_ip_str), IPSTR, IP2STR(&event->ip_info.ip));
        taskENTER_CRITICAL(&s_req_lock);
        s_evt_got_ip = true;
        taskEXIT_CRITICAL(&s_req_lock);
    } else {
        return;
    }
    ctl_wake();
}

// ── mDNS ────────────────────────────────────────────────────────────────

static esp_err_t wifi_mdns_init(void)
{
    esp_err_t err = mdns_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "mDNS init fehlgeschlagen: %s", esp_err_to_name(err));
        return err;
    }
    mdns_hostname_set(SENSOR_WIFI_HOSTNAME);
    mdns_instance_name_set(SENSOR_WIFI_MDNS_INSTANCE);
    mdns_service_add(NULL, "_http", "_tcp", SENSOR_HTTP_PORT, NULL, 0);
    ESP_LOGI(TAG, "mDNS: %s.local → :%d", SENSOR_WIFI_HOSTNAME, SENSOR_HTTP_PORT);
    return ESP_OK;
}

// ── Public API ──────────────────────────────────────────────────────────

esp_err_t sensor_wifi_init(void)
{
    if (s_initialized) {
        return ESP_OK;
    }
    s_evt_group = xEventGroupCreate();
    if (!s_evt_group) {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }
    s_sta_netif = esp_netif_create_default_wifi_sta();
    if (!s_sta_netif) {
        return ESP_FAIL;
    }
    esp_netif_set_hostname(s_sta_netif, SENSOR_WIFI_HOSTNAME);

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&cfg);
    if (err != ESP_OK) {
        return err;
    }
    // Zugangsdaten liegen im eigenen NVS; der Treiber soll nicht zusätzlich bei jedem
    // set_config in den Flash schreiben.
    esp_wifi_set_storage(WIFI_STORAGE_RAM);

    esp_event_handler_instance_t inst_wifi, inst_ip;
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, &inst_wifi);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, &inst_ip);

    wifi_load_credentials(s_saved_ssid, sizeof(s_saved_ssid), s_saved_pass, sizeof(s_saved_pass));

    if (xTaskCreate(wifi_ctl_task, "wifi_ctl", WIFI_CTL_STACK, NULL, tskIDLE_PRIORITY + 2, &s_ctl_task) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    esp_wifi_set_mode(WIFI_MODE_STA);
    // Startkonfiguration (Verbinden übernimmt wifi_ctl_task nach STA_START)
    apply_config(s_saved_ssid, s_saved_pass, 0);
    esp_wifi_start();
    ESP_LOGI(TAG, "WiFi STA gestartet: SSID=\"%s\"", s_saved_ssid);

    wifi_mdns_init();
    s_initialized = true;
    return ESP_OK;
}

esp_err_t sensor_wifi_deinit(void)
{
    if (!s_initialized) {
        return ESP_OK;
    }
    mdns_free();
    esp_wifi_stop();
    esp_wifi_deinit();
    if (s_sta_netif) {
        esp_netif_destroy_default_wifi(s_sta_netif);
        s_sta_netif = NULL;
    }
    s_ip_str[0] = '\0';
    s_initialized = false;
    ESP_LOGI(TAG, "WiFi deinitialisiert");
    return ESP_OK;
}

bool sensor_wifi_is_connected(void)
{
    return (s_ip_str[0] != '\0');
}

esp_err_t sensor_wifi_set_credentials(const char *ssid, const char *pass)
{
    if (!ssid || !ssid[0]) return ESP_ERR_INVALID_ARG;
    if (!s_initialized) {
        wifi_save_credentials(ssid, pass ? pass : "");
        return ESP_OK;
    }
    // Nur vormerken: wifi_ctl_task wechselt erst nach WIFI_TRIAL_DELAY_MS, damit
    // das cmd_ack noch auf dem alten Kanal beim Display ankommt.
    taskENTER_CRITICAL(&s_req_lock);
    strlcpy(s_req_ssid, ssid, sizeof(s_req_ssid));
    strlcpy(s_req_pass, pass ? pass : s_saved_pass, sizeof(s_req_pass));
    s_req_trial = true;
    s_req_trial_us = esp_timer_get_time();
    taskEXIT_CRITICAL(&s_req_lock);
    return ESP_OK;
}

bool sensor_wifi_is_trial_active(void)
{
    return s_trial_active || s_req_trial;
}

void sensor_wifi_set_paused(bool paused)
{
    if (!s_initialized || s_paused == paused) return;
    s_paused = paused;
    s_req_pause_chg = true;
    ctl_wake();
}

bool sensor_wifi_is_paused(void)
{
    return s_paused;
}

void sensor_wifi_park_channel(void)
{
    if (!s_initialized) return;
    s_req_park = true;
    ctl_wake();
}

void sensor_wifi_display_info(uint8_t ch, const char *ssid)
{
    taskENTER_CRITICAL(&s_req_lock);
    s_req_info_ch = ch;
    strlcpy(s_req_info_ssid, ssid ? ssid : "", sizeof(s_req_info_ssid));
    s_req_info = true;
    taskEXIT_CRITICAL(&s_req_lock);
    ctl_wake();
}

void sensor_wifi_set_link_fns(int64_t (*last_rx_us)(void), bool (*peer_known)(void), bool (*busy)(void))
{
    s_link_rx_fn = last_rx_us;
    s_link_known_fn = peer_known;
    s_busy_fn = busy;
}

const char *sensor_wifi_get_ip_str(void)
{
    return s_ip_str;
}

bool sensor_wifi_get_ap_info(char *ssid_out, size_t ssid_len, int8_t *rssi_out)
{
    if (ssid_out && ssid_len > 0) ssid_out[0] = '\0';
    if (rssi_out) *rssi_out = 0;
    if (!sensor_wifi_is_connected()) return false;
    wifi_ap_record_t ap;
    if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK) return false;
    if (ssid_out && ssid_len > 0) {
        strlcpy(ssid_out, (const char *)ap.ssid, ssid_len);
    }
    if (rssi_out) *rssi_out = ap.rssi;
    return true;
}

void sensor_wifi_set_auth_fail_cb(sensor_wifi_auth_fail_cb_t cb)
{
    s_auth_fail_cb = cb;
}

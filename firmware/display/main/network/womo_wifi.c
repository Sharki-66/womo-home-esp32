/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * WoMo WiFi Manager - Implementation
 */

#include "womo_wifi.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_timer.h"
#include "womo_config.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include <string.h>
#include <stdlib.h>

static const char *TAG = "womo_wifi";

// Event group for WiFi connection
static EventGroupHandle_t s_wifi_event_group = NULL;
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1
#define WIFI_DISC_BIT      BIT2   // gewollte Trennung vor einem Netzwechsel abgeschlossen

// Netzwechsel (wifi_begin_connect): bestehende Verbindung wird bewusst getrennt,
// der Event-Handler startet dann keinen Neuversuch und parkt den Kanal nicht.
static volatile bool s_switching = false;
static bool s_sta_started = false;          // WIFI_EVENT_STA_START gesehen (STA läuft)
static SemaphoreHandle_t s_conn_lock = NULL; // nur ein Verbindungsaufbau gleichzeitig
#define WIFI_SWITCH_DISC_TIMEOUT_MS  3000

// WiFi state
static womo_wifi_status_t current_status = WOMO_WIFI_DISCONNECTED;
static uint8_t retry_count = 0;
static uint8_t max_retry_count = 5;
static bool auto_reconnect_enabled = true;
static char last_error[64] = "No error";
static esp_netif_t *sta_netif = NULL;
static TaskHandle_t s_wifi_scan_task = NULL;
// Kanal der letzten Verbindung (0 = noch nie verbunden, auch aus NVS): Ziel der
// Suche im Watchdog und Ruhekanal für ESP-NOW, solange keine Verbindung besteht.
// Steht im NVS (wifi_cfg/home_ch), damit Display und Sensorboard sich auch nach
// einem Neustart ohne Router auf demselben Kanal treffen.
// Hintergrund siehe WOMO_WIFI_* in womo_config.h.
static volatile uint8_t s_home_channel = 0;
#define WIFI_NVS_KEY_HOME_CH "home_ch"
static int64_t s_last_full_us = 0;   // letzter Verbindungsversuch über alle Kanäle
static womo_wifi_scan_callback_t s_wifi_scan_callback = NULL;
static void *s_wifi_scan_user_data = NULL;
// Persistenz für bis zu 50 bekannte SSIDs mit Passwort
#define WIFI_KNOWN_MAX 50
typedef struct {
    char ssid[33];
    char pwd[64];
} wifi_known_entry_t;

static wifi_known_entry_t s_known_list[WIFI_KNOWN_MAX] = {0};
static size_t s_known_count = 0;
static bool s_known_loaded = false;

static esp_err_t wifi_nvs_load_known(wifi_known_entry_t *list, size_t *count)
{
    if (!list || !count) return ESP_ERR_INVALID_ARG;

    nvs_handle_t h;
    esp_err_t err = nvs_open("wifi_cfg", NVS_READONLY, &h);
    if (err != ESP_OK) {
        *count = 0;
        return err;
    }

    uint8_t cnt = 0;
    err = nvs_get_u8(h, "known_count", &cnt);
    if (err != ESP_OK) {
        *count = 0;
        nvs_close(h);
        return ESP_OK;
    }
    if (cnt > WIFI_KNOWN_MAX) cnt = WIFI_KNOWN_MAX;

    size_t blob_size = cnt * sizeof(wifi_known_entry_t);
    if (cnt > 0) {
        err = nvs_get_blob(h, "known_list", list, &blob_size);
        if (err != ESP_OK) {
            cnt = 0;
        }
    }
    *count = cnt;
    nvs_close(h);
    return ESP_OK;
}

static void wifi_nvs_save_known(const wifi_known_entry_t *list, size_t count)
{
    if (!list || count == 0) return;
    if (count > WIFI_KNOWN_MAX) count = WIFI_KNOWN_MAX;

    nvs_handle_t h;
    if (nvs_open("wifi_cfg", NVS_READWRITE, &h) != ESP_OK) return;

    nvs_set_u8(h, "known_count", (uint8_t)count);
    nvs_set_blob(h, "known_list", list, count * sizeof(wifi_known_entry_t));
    nvs_commit(h);
    nvs_close(h);
}

static int wifi_known_find(const wifi_known_entry_t *list, size_t count, const char *ssid)
{
    if (!list || !ssid) return -1;
    for (size_t i = 0; i < count; i++) {
        if (strncmp(list[i].ssid, ssid, sizeof(list[i].ssid)) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static void wifi_known_promote(wifi_known_entry_t *list, size_t *count, const char *ssid, const char *pwd)
{
    if (!list || !count || !ssid || !pwd || ssid[0] == '\0' || pwd[0] == '\0') return;

    size_t cnt = *count;
    int idx = wifi_known_find(list, cnt, ssid);

    wifi_known_entry_t new_entry = {0};
    strncpy(new_entry.ssid, ssid, sizeof(new_entry.ssid) - 1);
    strncpy(new_entry.pwd, pwd, sizeof(new_entry.pwd) - 1);

    // Platz schaffen: Eintrag an die Spitze, Rest eins nach hinten
    if (idx >= 0) {
        for (int i = idx; i > 0; i--) {
            list[i] = list[i - 1];
        }
        list[0] = new_entry;
    } else {
        if (cnt < WIFI_KNOWN_MAX) {
            cnt++;
        }
        for (size_t i = cnt - 1; i > 0; i--) {
            list[i] = list[i - 1];
        }
        list[0] = new_entry;
    }
    *count = cnt;
}

static void wifi_known_ensure_loaded(void)
{
    if (!s_known_loaded) {
        (void)wifi_nvs_load_known(s_known_list, &s_known_count);
        s_known_loaded = true;
    }
}

static void wifi_scan_task(void *arg);

/* Zugangsdaten des gerade verbundenen Netzes in der Known-Liste merken (nur bei
 * Änderung ins NVS). Aus GOT_IP (Event-Task, interner Stack): Sonst fehlte das
 * Passwort, wenn die Verbindung beim Start länger als womo_wifi_wait_connected()
 * brauchte – und das Display konnte dem Sensorboard auf wifi_pass_request nicht
 * antworten (Sensorboard folgt dem Display ins Netz). */
static void wifi_known_remember_current(void)
{
    wifi_config_t cur;
    if (esp_wifi_get_config(WIFI_IF_STA, &cur) != ESP_OK) return;
    const char *ssid = (const char *)cur.sta.ssid;
    const char *pwd  = (const char *)cur.sta.password;
    if (ssid[0] == '\0' || pwd[0] == '\0') return;
    wifi_known_ensure_loaded();
    if (s_known_count > 0 &&
        strncmp(s_known_list[0].ssid, ssid, sizeof(s_known_list[0].ssid)) == 0 &&
        strncmp(s_known_list[0].pwd, pwd, sizeof(s_known_list[0].pwd)) == 0) {
        return;   // schon vorne in der Liste
    }
    wifi_known_promote(s_known_list, &s_known_count, ssid, pwd);
    wifi_nvs_save_known(s_known_list, s_known_count);
    ESP_LOGI(TAG, "Zugangsdaten für '%s' gemerkt", ssid);
}

// Ohne Verbindung: Funkteil auf den Kanal der letzten Verbindung, auf dem auch die
// Gegenstelle ESP-NOW erwartet. Kanal unbekannt → WOMO_ESPNOW_CHANNEL_FALLBACK
// (vorher blieb der Kanal dann zufällig auf dem zuletzt gesuchten stehen).
static void wifi_park_channel(void)
{
    const uint8_t ch = s_home_channel ? s_home_channel : WOMO_ESPNOW_CHANNEL_FALLBACK;
    esp_err_t err = esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
    if (err != ESP_OK) {
        ESP_LOGD(TAG, "Kanal %u nicht gesetzt: %s", ch, esp_err_to_name(err));
    }
}

/* NVS nur aus Tasks mit internem Stack: womo_wifi_init (app_main) und
 * Event-Handler (sys_evt) */
static void wifi_home_channel_load(void)
{
    nvs_handle_t h;
    if (nvs_open("wifi_cfg", NVS_READONLY, &h) != ESP_OK) return;
    uint8_t ch = 0;
    if (nvs_get_u8(h, WIFI_NVS_KEY_HOME_CH, &ch) == ESP_OK && ch >= 1 && ch <= 14) {
        s_home_channel = ch;
        ESP_LOGI(TAG, "Kanal der letzten Verbindung aus NVS: %u", ch);
    }
    nvs_close(h);
}

static void wifi_home_channel_save(uint8_t ch)
{
    nvs_handle_t h;
    if (nvs_open("wifi_cfg", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u8(h, WIFI_NVS_KEY_HOME_CH, ch);
    nvs_commit(h);
    nvs_close(h);
}

void womo_wifi_park_channel(void)
{
    if (womo_wifi_is_connected() || current_status == WOMO_WIFI_CONNECTING) return;
    wifi_park_channel();
}

static bool wifi_reason_no_ap(uint8_t reason)
{
    return reason == WIFI_REASON_NO_AP_FOUND ||
           reason == WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY ||
           reason == WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD ||
           reason == WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD;
}

// Kurze aktive Suche nach der konfigurierten SSID nur auf dem Router-Kanal.
static bool wifi_probe_home_channel(void)
{
    wifi_config_t cfg;
    if (s_home_channel == 0 || esp_wifi_get_config(WIFI_IF_STA, &cfg) != ESP_OK ||
        cfg.sta.ssid[0] == '\0') {
        return false;
    }
    wifi_scan_config_t scan = {
        .ssid = cfg.sta.ssid,
        .channel = s_home_channel,
        .show_hidden = false,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time.active = { .min = 0, .max = WOMO_WIFI_PROBE_SCAN_MS },
    };
    if (esp_wifi_scan_start(&scan, true) != ESP_OK) {
        return false;   // z. B. Nutzer-Scan läuft gerade
    }
    uint16_t n = 0;
    esp_wifi_scan_get_ap_num(&n);
    esp_wifi_clear_ap_list();
    return n > 0;
}

bool womo_wifi_full_scan_due(void)
{
    const int64_t full_us = 1000LL * (s_home_channel ? WOMO_WIFI_FULL_SCAN_KNOWN_MS
                                                     : WOMO_WIFI_FULL_SCAN_UNKNOWN_MS);
    return s_last_full_us == 0 || (esp_timer_get_time() - s_last_full_us) >= full_us;
}

// WiFi event handler
static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                                int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        ESP_LOGI(TAG, "WiFi station started, connecting...");
        s_sta_started = true;
        esp_wifi_connect();
        current_status = WOMO_WIFI_CONNECTING;
    }
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_STOP) {
        s_sta_started = false;
    }
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED && s_switching) {
        // Gewollte Trennung für einen Netzwechsel: kein Neuversuch, kein Parken
        current_status = WOMO_WIFI_DISCONNECTED;
        xEventGroupSetBits(s_wifi_event_group, WIFI_DISC_BIT);
    }
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t* disconnected = (wifi_event_sta_disconnected_t*) event_data;
        // Reason-Codes: 1=unspec, 2=prev_auth_invalid, 15=4way_handshake_timeout(wrong pw),
        // 201=no_ap_found, 204=auth_fail, 205=assoc_fail
        ESP_LOGW(TAG, "WiFi DISCONNECTED reason=%d retry=%d/%d auto=%d",
                 disconnected->reason, retry_count, max_retry_count, auto_reconnect_enabled);
        
        current_status = WOMO_WIFI_DISCONNECTED;
        
        if (wifi_reason_no_ap(disconnected->reason)) {
            // Router nicht da: kein sofortiger Neuversuch, der alle Kanäle absucht und
            // ESP-NOW unterbricht. Weiter über womo_wifi_watchdog (Router-Kanal) bzw.
            // wifi_autoretry_task (alle Kanäle, womo_wifi_full_scan_due).
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
            snprintf(last_error, sizeof(last_error), "AP not found (reason=%d)",
                     disconnected->reason);
            wifi_park_channel();
        } else if (auto_reconnect_enabled && (max_retry_count == 0 || retry_count < max_retry_count)) {
            esp_wifi_connect();
            retry_count++;
            current_status = WOMO_WIFI_CONNECTING;
            ESP_LOGI(TAG, "WiFi retry %d/%d...", retry_count, max_retry_count);
        } else {
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
            current_status = WOMO_WIFI_ERROR;
            snprintf(last_error, sizeof(last_error), "Connection failed after %d retries (reason=%d)",
                     retry_count, disconnected->reason);
            ESP_LOGE(TAG, "WiFi FAILED: %s", last_error);
        }
    }
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        uint8_t ch = 0;
        wifi_second_chan_t second;
        esp_wifi_get_channel(&ch, &second);
        if (ch != 0 && ch != s_home_channel) {
            s_home_channel = ch;
            wifi_home_channel_save(ch);   /* nur bei Änderung (Flash schonen) */
        }
        ESP_LOGI(TAG, "Got IP: " IPSTR " (Kanal %u)", IP2STR(&event->ip_info.ip), ch);
        wifi_known_remember_current();
        retry_count = 0;
        current_status = WOMO_WIFI_CONNECTED;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
        snprintf(last_error, sizeof(last_error), "Connected successfully");
    }
}

/* Zentraler Verbindungsaufbau für womo_wifi_connect und womo_wifi_connect_async.
 *
 * Vorher setzten beide nur die neue Konfiguration und riefen esp_wifi_start() auf.
 * Bei laufendem WLAN liefert das ESP_OK, esp_wifi_connect() kam nie → kein
 * Netzwechsel (Display blieb im alten Netz, Sensorboard war schon im neuen) und
 * auch der Neuversuch aus wifi_autoretry_task verpuffte. Jetzt:
 * - schon mit genau diesem Netz verbunden → fertig (CONNECTED-Bit gesetzt)
 * - bestehende Verbindung bzw. laufenden Versuch erst trennen (s_switching)
 * - stärksten AP über alle Kanäle wählen: in Netzen aus mehreren APs gleichen
 *   Namens (z. B. TP-Link + Slate) landen Display und Sensorboard so eher am
 *   selben AP; den Kanal gibt ohnehin das Display vor, das Sensorboard folgt.
 * - immer esp_wifi_connect() (bzw. esp_wifi_start(), dessen STA_START verbindet) */
static esp_err_t wifi_begin_connect(const char *ssid, const char *password, bool password_provided)
{
    wifi_ap_record_t ap;
    if (womo_wifi_is_connected() && esp_wifi_sta_get_ap_info(&ap) == ESP_OK &&
        strncmp((const char *)ap.ssid, ssid, sizeof(ap.ssid)) == 0) {
        wifi_config_t cur;
        bool same_pwd = !password_provided ||
            (esp_wifi_get_config(WIFI_IF_STA, &cur) == ESP_OK &&
             strncmp((const char *)cur.sta.password, password, sizeof(cur.sta.password)) == 0);
        if (same_pwd) {
            ESP_LOGI(TAG, "Bereits mit '%s' verbunden", ssid);
            xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
            return ESP_OK;
        }
    }

    if (s_sta_started && (womo_wifi_is_connected() || current_status == WOMO_WIFI_CONNECTING)) {
        ESP_LOGI(TAG, "Trenne bestehende Verbindung für Wechsel nach '%s'", ssid);
        s_switching = true;
        xEventGroupClearBits(s_wifi_event_group, WIFI_DISC_BIT);
        if (esp_wifi_disconnect() == ESP_OK) {
            xEventGroupWaitBits(s_wifi_event_group, WIFI_DISC_BIT, pdTRUE, pdFALSE,
                                pdMS_TO_TICKS(WIFI_SWITCH_DISC_TIMEOUT_MS));
        }
        s_switching = false;
        current_status = WOMO_WIFI_DISCONNECTED;
    }

    xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT);
    wifi_config_t wifi_config = {0};
    strncpy((char *)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    if (password_provided && password != NULL) {
        strncpy((char *)wifi_config.sta.password, password, sizeof(wifi_config.sta.password) - 1);
    }
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    wifi_config.sta.pmf_cfg.capable = true;
    wifi_config.sta.pmf_cfg.required = false;
    wifi_config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    wifi_config.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    wifi_config.sta.channel = 0;
    s_last_full_us = esp_timer_get_time();

    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "esp_wifi_set_config fehlgeschlagen (%s)", esp_err_to_name(err));
        return err;
    }
    retry_count = 0;
    current_status = WOMO_WIFI_CONNECTING;
    if (!s_sta_started) {
        err = esp_wifi_start();   // STA_START → esp_wifi_connect() im Event-Handler
        if (err == ESP_ERR_WIFI_CONN || err == ESP_ERR_INVALID_STATE) err = ESP_OK;
    } else {
        err = esp_wifi_connect();
    }
    if (err != ESP_OK) {
        current_status = WOMO_WIFI_DISCONNECTED;
        ESP_LOGE(TAG, "Verbindungsstart nach '%s' fehlgeschlagen: %s", ssid, esp_err_to_name(err));
    }
    return err;
}

esp_err_t womo_wifi_init(void)
{
    ESP_LOGI(TAG, "Initializing WiFi module");
    
    // Initialize NVS (required for WiFi)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition was truncated, erasing...");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    ESP_LOGI(TAG, "NVS initialized");
    wifi_home_channel_load();
    
    s_conn_lock = xSemaphoreCreateMutex();

    // Create event group
    s_wifi_event_group = xEventGroupCreate();
    if (s_wifi_event_group == NULL) {
        ESP_LOGE(TAG, "Failed to create event group");
        return ESP_FAIL;
    }
    
    // Initialize network interface
    ESP_ERROR_CHECK(esp_netif_init());
    
    // Create default event loop if not exists
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    
    // Create default WiFi station
    sta_netif = esp_netif_create_default_wifi_sta();
    if (sta_netif == NULL) {
        ESP_LOGE(TAG, "Failed to create network interface");
        return ESP_FAIL;
    }

    // Sprechender Hostname für DHCP-Lease-Erkennung
    esp_netif_set_hostname(sta_netif, "WoMo-Display");
    
    // Initialize WiFi with default config
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    /* Zugangsdaten liegen im eigenen NVS (wifi_cfg). Ohne das schreibt der Treiber
     * bei jedem esp_wifi_set_config in den Flash – auch aus router_poll_task
     * (Watchdog, PSRAM-Stack → Assert bei abgeschaltetem Flash-Cache). */
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    
    // Register event handlers
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));
    
    // Set WiFi mode to station
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    
    ESP_LOGI(TAG, "WiFi initialized successfully");
    return ESP_OK;
}

esp_err_t womo_wifi_connect(const char *ssid, const char *password, uint8_t max_retry)
{
    if (ssid == NULL) {
        ESP_LOGE(TAG, "SSID cannot be NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (s_wifi_event_group == NULL) {
        ESP_LOGE(TAG, "WiFi not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    /* Nur ein Verbindungsaufbau gleichzeitig (AP-Tab, Autoretry, Konnektivität) */
    if (xSemaphoreTake(s_conn_lock, pdMS_TO_TICKS(20000)) != pdTRUE) {
        ESP_LOGW(TAG, "Verbindungsaufbau läuft bereits – '%s' übersprungen", ssid);
        return ESP_ERR_TIMEOUT;
    }

    max_retry_count = max_retry;
    retry_count = 0;
    auto_reconnect_enabled = true;
    
    ESP_LOGI(TAG, "Connecting to WiFi SSID='%s' auth=WPA2_PSK max_retry=%d", ssid, max_retry);

    char pwd_buf[64] = "";
    bool password_provided = (password != NULL && password[0] != '\0');
    wifi_known_ensure_loaded();

    if (!password_provided) {
        int idx = wifi_known_find(s_known_list, s_known_count, ssid);
        if (idx >= 0) {
            strncpy(pwd_buf, s_known_list[idx].pwd, sizeof(pwd_buf) - 1);
            pwd_buf[sizeof(pwd_buf) - 1] = '\0';
            if (pwd_buf[0] != '\0') {
                password = pwd_buf;
                password_provided = true;
            }
        }
    }

    esp_err_t start_err = wifi_begin_connect(ssid, password, password_provided);
    if (start_err != ESP_OK) {
        xSemaphoreGive(s_conn_lock);
        return start_err;
    }
    
    // Auf Verbindungsergebnis warten (max. 15s)
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
            pdTRUE,
            pdFALSE,
            pdMS_TO_TICKS(15000));
    
    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "WiFi CONNECTED to '%s'", ssid);
        if (password_provided && password != NULL) {
            // Promote/insert SSID in known list and persist
            wifi_known_ensure_loaded();
            wifi_known_promote(s_known_list, &s_known_count, ssid, password);
            wifi_nvs_save_known(s_known_list, s_known_count);
        }
        xSemaphoreGive(s_conn_lock);
        return ESP_OK;
    } else if (bits & WIFI_FAIL_BIT) {
        ESP_LOGE(TAG, "WiFi FAIL_BIT gesetzt - Verbindung fehlgeschlagen");
        xSemaphoreGive(s_conn_lock);
        return ESP_FAIL;
    } else {
        // Timeout nach 15s – Status zurücksetzen damit autoretry nicht skippt.
        // Race-Schutz: IP_GOT_IP kann genau beim Timeout-Ablauf gefeuert haben.
        if (current_status != WOMO_WIFI_CONNECTED) {
            current_status = WOMO_WIFI_DISCONNECTED;
        }
        ESP_LOGE(TAG, "WiFi Timeout (15s) - kein CONNECTED oder FAIL bit");
        xSemaphoreGive(s_conn_lock);
        return ESP_ERR_TIMEOUT;
    }
}

esp_err_t womo_wifi_connect_best_known(uint8_t max_retry)
{
    if (s_wifi_event_group == NULL) {
        ESP_LOGE(TAG, "WiFi not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    wifi_known_ensure_loaded();
    if (s_known_count == 0) {
        ESP_LOGI(TAG, "No known WiFi networks stored");
        return ESP_ERR_NOT_FOUND;
    }

    wifi_scan_config_t scan_cfg = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = false,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time.active = {
            .min = 0,
            .max = 120,
        },
        .scan_time.passive = 0,
    };

    esp_err_t err = esp_wifi_start();
    if (err == ESP_ERR_WIFI_CONN || err == ESP_ERR_WIFI_STATE) {
        err = ESP_OK; // already started/connected
    }
    if (err != ESP_OK) {
        return err;
    }

    s_last_full_us = esp_timer_get_time();
    err = esp_wifi_scan_start(&scan_cfg, true);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "WiFi scan failed: %s", esp_err_to_name(err));
        return err;
    }

    uint16_t ap_count = 0;
    err = esp_wifi_scan_get_ap_num(&ap_count);
    if (err != ESP_OK || ap_count == 0) {
        return ESP_ERR_NOT_FOUND;
    }

    wifi_ap_record_t *records = calloc(ap_count, sizeof(*records));
    if (!records) {
        return ESP_ERR_NO_MEM;
    }

    uint16_t copy_count = ap_count;
    err = esp_wifi_scan_get_ap_records(&copy_count, records);
    if (err != ESP_OK || copy_count == 0) {
        free(records);
        return ESP_ERR_NOT_FOUND;
    }

    const char *target_ssid = NULL;
    for (size_t k = 0; k < s_known_count && !target_ssid; k++) {
        for (size_t i = 0; i < copy_count; i++) {
            if (strncmp(s_known_list[k].ssid,
                        (const char *)records[i].ssid,
                        sizeof(s_known_list[k].ssid)) == 0) {
                target_ssid = s_known_list[k].ssid;
                break;
            }
        }
    }

    free(records);

    if (!target_ssid) {
        ESP_LOGI(TAG, "No known WiFi found in scan");
        wifi_park_channel();
        return ESP_ERR_NOT_FOUND;
    }

    ESP_LOGI(TAG, "Connecting to known WiFi: %s", target_ssid);
    return womo_wifi_connect(target_ssid, NULL, max_retry);
}

esp_err_t womo_wifi_disconnect(void)
{
    ESP_LOGI(TAG, "Disconnecting from WiFi");
    
    auto_reconnect_enabled = false;
    esp_err_t err = esp_wifi_disconnect();
    
    if (err == ESP_OK) {
        current_status = WOMO_WIFI_DISCONNECTED;
        esp_wifi_stop();
    }
    
    return err;
}

womo_wifi_status_t womo_wifi_get_status(void)
{
    return current_status;
}

void womo_wifi_watchdog(void)
{
    /* Ohne Verbindung nur den bekannten Router-Kanal kurz absuchen und erst bei
     * Treffer verbinden – esp_wifi_connect() ohne Router würde alle Kanäle
     * absuchen und ESP-NOW unterbrechen. Suche über alle Kanäle: wifi_autoretry_task. */
    if (!auto_reconnect_enabled || womo_wifi_is_connected() ||
        current_status == WOMO_WIFI_CONNECTING) {
        return;
    }
    if (xSemaphoreTake(s_conn_lock, 0) != pdTRUE) {
        return;   // AP-Tab/Autoretry verbindet gerade
    }
    if (!wifi_probe_home_channel()) {
        xSemaphoreGive(s_conn_lock);
        return;
    }
    ESP_LOGI(TAG, "WiFi watchdog: Router auf Kanal %u gefunden, verbinde", s_home_channel);
    wifi_config_t cfg;
    if (esp_wifi_get_config(WIFI_IF_STA, &cfg) == ESP_OK) {
        /* AP auf dem bekannten Kanal gerade gesehen → direkt dort verbinden,
         * ohne Suche über alle Kanäle (schont ESP-NOW) */
        cfg.sta.channel = s_home_channel;
        cfg.sta.scan_method = WIFI_FAST_SCAN;
        esp_wifi_set_config(WIFI_IF_STA, &cfg);
    }
    retry_count = 0;
    current_status = WOMO_WIFI_CONNECTING;
    xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT);
    esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) {
        current_status = WOMO_WIFI_DISCONNECTED;
        ESP_LOGE(TAG, "WiFi watchdog connect failed: %s", esp_err_to_name(err));
    }
    xSemaphoreGive(s_conn_lock);
}

bool womo_wifi_is_connected(void)
{
    /* Primär: ESP-Netif-Zustand als Ground-Truth.
     * Wenn das Interface eine IP-Adresse hat, ist der Link wirklich oben –
     * unabhängig davon ob current_status durch einen Race noch DISCONNECTED zeigt. */
    if (sta_netif && esp_netif_is_netif_up(sta_netif)) {
        if (current_status != WOMO_WIFI_CONNECTED) {
            ESP_LOGI(TAG, "is_connected: netif up → synchronisiere status auf CONNECTED");
            current_status = WOMO_WIFI_CONNECTED;
        }
        return true;
    }
    return false;
}

int8_t womo_wifi_get_rssi(void)
{
    if (!womo_wifi_is_connected()) {
        return -127;
    }
    
    wifi_ap_record_t ap_info;
    if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
        return ap_info.rssi;
    }
    
    return -127;
}

esp_err_t womo_wifi_get_ssid(char *ssid_str, size_t max_len)
{
    if (ssid_str == NULL || max_len < 33) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (!womo_wifi_is_connected()) {
        strncpy(ssid_str, "", max_len);
        return ESP_FAIL;
    }
    
    wifi_ap_record_t ap_info;
    if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
        strncpy(ssid_str, (char*)ap_info.ssid, max_len - 1);
        ssid_str[max_len - 1] = '\0';
        return ESP_OK;
    }
    
    strncpy(ssid_str, "", max_len);
    return ESP_FAIL;
}

esp_err_t womo_wifi_get_ip_string(char *ip_str, size_t max_len)
{
    if (ip_str == NULL || max_len < 16) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (!womo_wifi_is_connected() || sta_netif == NULL) {
        strncpy(ip_str, "0.0.0.0", max_len);
        return ESP_FAIL;
    }
    
    esp_netif_ip_info_t ip_info;
    if (esp_netif_get_ip_info(sta_netif, &ip_info) == ESP_OK) {
        snprintf(ip_str, max_len, IPSTR, IP2STR(&ip_info.ip));
        return ESP_OK;
    }
    
    strncpy(ip_str, "0.0.0.0", max_len);
    return ESP_FAIL;
}

void womo_wifi_set_auto_reconnect(bool enable)
{
    auto_reconnect_enabled = enable;
    ESP_LOGI(TAG, "Auto-reconnect %s", enable ? "enabled" : "disabled");
}

const char* womo_wifi_get_last_error(void)
{
    return last_error;
}

static void wifi_scan_task(void *arg)
{
    (void)arg;
    esp_err_t err = ESP_OK;
    womo_wifi_scan_result_t *results = NULL;
    size_t result_count = 0;

    wifi_scan_config_t scan_config = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = false,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .scan_time.active = {
            .min = 0,
            .max = 120,
        },
        .scan_time.passive = 0,
    };

    err = esp_wifi_start();
    if (err == ESP_ERR_WIFI_CONN || err == ESP_ERR_WIFI_STATE) {
        err = ESP_OK;
    }

    if (err == ESP_OK) {
        err = esp_wifi_scan_start(&scan_config, true);
    }

    if (err == ESP_OK) {
        uint16_t ap_count = 0;
        err = esp_wifi_scan_get_ap_num(&ap_count);
        if (err == ESP_OK && ap_count > 0) {
            wifi_ap_record_t *ap_records = calloc(ap_count, sizeof(*ap_records));
            if (ap_records) {
                uint16_t copy_count = ap_count;
                err = esp_wifi_scan_get_ap_records(&copy_count, ap_records);
                if (err == ESP_OK && copy_count > 0) {
                    result_count = copy_count;
                    results = calloc(result_count, sizeof(womo_wifi_scan_result_t));
                    if (results) {
                        for (size_t i = 0; i < result_count; i++) {
                            const wifi_ap_record_t *rec = &ap_records[i];
                            strncpy(results[i].ssid, (const char *)rec->ssid, sizeof(results[i].ssid) - 1);
                            results[i].ssid[sizeof(results[i].ssid) - 1] = '\0';
                            results[i].auth_mode = rec->authmode;
                            results[i].rssi = rec->rssi;
                            results[i].pairwise_cipher = rec->pairwise_cipher;
                        }
                    } else {
                        err = ESP_ERR_NO_MEM;
                    }
                }
                free(ap_records);
            } else {
                err = ESP_ERR_NO_MEM;
            }
        }
    }

    /* Die Suche geht über alle Kanäle. Ohne Verbindung bleibt das Funkteil sonst
     * auf dem zuletzt gesuchten Kanal stehen → ESP-NOW zum Sensorboard tot
     * (z. B. „Sensorboard nicht erreicht“ beim WLAN-Wechsel ohne RUTX11) */
    if (!womo_wifi_is_connected()) {
        wifi_park_channel();
    }

    if (s_wifi_scan_callback) {
        s_wifi_scan_callback(results, result_count, err, s_wifi_scan_user_data);
    }

    if (results) {
        free(results);
    }

    s_wifi_scan_task = NULL;
    s_wifi_scan_callback = NULL;
    s_wifi_scan_user_data = NULL;
    vTaskDelete(NULL);
}

esp_err_t womo_wifi_scan_async(womo_wifi_scan_callback_t callback, void *user_data)
{
    if (!callback) {
        return ESP_ERR_INVALID_ARG;
    }

    if (s_wifi_scan_task != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    s_wifi_scan_callback = callback;
    s_wifi_scan_user_data = user_data;

    BaseType_t created = xTaskCreate(wifi_scan_task, "wifi_scan", 4096, NULL, 4, &s_wifi_scan_task);
    if (created != pdPASS) {
        s_wifi_scan_task = NULL;
        s_wifi_scan_callback = NULL;
        s_wifi_scan_user_data = NULL;
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

bool womo_wifi_is_scan_in_progress(void)
{
    return (s_wifi_scan_task != NULL);
}

esp_err_t womo_wifi_get_known_credentials(const char *ssid,
                                           char *pwd_out, size_t pwd_out_sz)
{
    if (!ssid || !pwd_out || pwd_out_sz == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    pwd_out[0] = '\0';

    wifi_known_ensure_loaded();

    int idx = wifi_known_find(s_known_list, s_known_count, ssid);
    if (idx < 0) {
        return ESP_ERR_NOT_FOUND;
    }
    strncpy(pwd_out, s_known_list[idx].pwd, pwd_out_sz - 1);
    pwd_out[pwd_out_sz - 1] = '\0';
    return ESP_OK;
}

/* ── Async-Verbindung: Zustand für wait_connected() ─────────────────────── */
static char s_async_ssid[33]     = "";
static char s_async_password[64] = "";
static bool s_async_pwd_provided = false;

esp_err_t womo_wifi_connect_async(const char *ssid, const char *password, uint8_t max_retry)
{
    if (ssid == NULL) { ESP_LOGE(TAG, "SSID cannot be NULL"); return ESP_ERR_INVALID_ARG; }
    if (s_wifi_event_group == NULL) { ESP_LOGE(TAG, "WiFi not initialized"); return ESP_ERR_INVALID_STATE; }

    max_retry_count = max_retry;
    retry_count = 0;
    auto_reconnect_enabled = true;

    strncpy(s_async_ssid, ssid, sizeof(s_async_ssid) - 1);
    s_async_ssid[sizeof(s_async_ssid) - 1] = '\0';
    s_async_password[0] = '\0';
    s_async_pwd_provided = false;

    char pwd_buf[64] = "";
    bool password_provided = (password != NULL && password[0] != '\0');
    wifi_known_ensure_loaded();
    if (!password_provided) {
        int idx = wifi_known_find(s_known_list, s_known_count, ssid);
        if (idx >= 0) {
            strncpy(pwd_buf, s_known_list[idx].pwd, sizeof(pwd_buf) - 1);
            pwd_buf[sizeof(pwd_buf) - 1] = '\0';
            if (pwd_buf[0] != '\0') { password = pwd_buf; password_provided = true; }
        }
    }
    if (password_provided && password) {
        strncpy(s_async_password, password, sizeof(s_async_password) - 1);
        s_async_password[sizeof(s_async_password) - 1] = '\0';
        s_async_pwd_provided = true;
    }

    if (xSemaphoreTake(s_conn_lock, pdMS_TO_TICKS(20000)) != pdTRUE) {
        ESP_LOGW(TAG, "Verbindungsaufbau läuft bereits – async '%s' übersprungen", ssid);
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t start_err = wifi_begin_connect(ssid, password, password_provided);
    xSemaphoreGive(s_conn_lock);
    if (start_err != ESP_OK) {
        return start_err;
    }
    ESP_LOGI(TAG, "WiFi async connect gestartet (SSID='%s')", ssid);
    return ESP_OK;
}

esp_err_t womo_wifi_wait_connected(uint32_t timeout_ms)
{
    if (s_wifi_event_group == NULL) { return ESP_ERR_INVALID_STATE; }
    TickType_t ticks = (timeout_ms == 0) ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT, pdTRUE, pdFALSE, ticks);
    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "WiFi CONNECTED to '%s'", s_async_ssid);
        if (s_async_pwd_provided) {
            wifi_known_ensure_loaded();
            wifi_known_promote(s_known_list, &s_known_count, s_async_ssid, s_async_password);
            wifi_nvs_save_known(s_known_list, s_known_count);
        }
        return ESP_OK;
    } else if (bits & WIFI_FAIL_BIT) {
        ESP_LOGE(TAG, "WiFi FAIL_BIT – Verbindung fehlgeschlagen");
        return ESP_FAIL;
    } else {
        /* Timeout: nur zurücksetzen wenn der Event-Handler nicht inzwischen CONNECTED
         * gesetzt hat (Race: IP_EVENT_STA_GOT_IP kann zwischen Timeout-Ablauf und
         * diesem Reset aufgetreten sein). */
        if (current_status != WOMO_WIFI_CONNECTED) {
            current_status = WOMO_WIFI_DISCONNECTED;
        }
        ESP_LOGE(TAG, "WiFi Timeout (%"PRIu32"ms)", timeout_ms);
        return ESP_ERR_TIMEOUT;
    }
}

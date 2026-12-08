/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_ota.c – Firmware-Update von Display und Sensorboard (PULL von GitHub).
 * Beschreibung in womo_ota.h, Ablauf und Signatur in firmware/shared/OTA.md.
 */
#include "womo_ota.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_pm.h"
#include "cJSON.h"

#include "womo_version.h"
#include "womo_wifi.h"
#include "womo_http_mutex.h"
#include "womo_ota_ca_pem.h"
#include "womo_sensorboard.h"

static const char *TAG = "womo_ota";

#define OTA_FIRST_CHECK_DELAY_MS    (60 * 1000)        /* nach dem Boot: WLAN/Zeit sollen stehen */
#define OTA_RETRY_MS                (10 * 60 * 1000)   /* Manifest nicht ladbar → erneut nach 10 min */
#define OTA_CHECK_STACK             6144               /* PSRAM (nur HTTP, kein Flash) */
#define OTA_INSTALL_STACK           8192               /* intern: schreibt Flash */
#define OTA_TASK_PRIO               3
#define OTA_MANIFEST_MAX            1024
#define OTA_SB_FW_MAX_AGE_MS        20000              /* cfg kommt alle 10 s (Eco 60 s, bei Licht kein Eco) */
#define OTA_SB_STALL_MS             (2 * WOMO_OTA_STALL_TIMEOUT_MS)
#define OTA_RESTART_DELAY_MS        3000               /* „Neustart“ kurz anzeigen */

static womo_ota_status_t s_st = { .phase = WOMO_OTA_IDLE };
static portMUX_TYPE      s_lock = portMUX_INITIALIZER_UNLOCKED;
static TaskHandle_t      s_check_task = NULL;
static volatile bool     s_install_running = false;

const char *womo_ota_running_version(void)
{
    return esp_app_get_description()->version;
}

static void set_phase(womo_ota_phase_t ph, int pct)
{
    taskENTER_CRITICAL(&s_lock);
    s_st.phase = ph;
    s_st.pct   = pct;
    if (ph != WOMO_OTA_ERROR) s_st.err = WOMO_OTA_ERR_NONE;
    taskEXIT_CRITICAL(&s_lock);
}

/* pct bleibt auf dem letzten Fortschritt stehen (Anzeige „bei 37 %“) */
static void set_error_detail(womo_ota_err_t err, const char *sb_err, const char *detail)
{
    taskENTER_CRITICAL(&s_lock);
    s_st.phase = WOMO_OTA_ERROR;
    s_st.err   = err;
    strlcpy(s_st.sb_err, sb_err ? sb_err : "", sizeof(s_st.sb_err));
    strlcpy(s_st.detail, detail ? detail : "", sizeof(s_st.detail));
    taskEXIT_CRITICAL(&s_lock);
    ESP_LOGE(TAG, "Update-Fehler %d %s %s", (int)err, sb_err ? sb_err : "", detail ? detail : "");
}

static void set_error(womo_ota_err_t err, const char *sb_err)
{
    set_error_detail(err, sb_err, NULL);
}

static void set_error_esp(womo_ota_err_t err, esp_err_t e)
{
    set_error_detail(err, NULL, esp_err_to_name(e));
}

void womo_ota_get_status(womo_ota_status_t *out)
{
    if (!out) return;
    taskENTER_CRITICAL(&s_lock);
    *out = s_st;
    taskEXIT_CRITICAL(&s_lock);
}

/* Neuere Version für Display und/oder Sensorboard? */
static void newer_for(const char *latest, bool *disp, bool *sb)
{
    *disp = womo_version_cmp(latest, womo_ota_running_version()) > 0;
    char sb_fw[WOMO_OTA_VERSION_MAX_LEN];
    /* Ohne Versionsmeldung (alte Sensorboard-Firmware oder kein Link) kein Hinweis fürs Sensorboard */
    *sb = womo_sensorboard_get_fw(sb_fw, sizeof(sb_fw), OTA_SB_FW_MAX_AGE_MS) &&
          womo_version_cmp(latest, sb_fw) > 0;
}

bool womo_ota_update_available(void)
{
    char latest[WOMO_OTA_VERSION_MAX_LEN];
    taskENTER_CRITICAL(&s_lock);
    strlcpy(latest, s_st.latest, sizeof(latest));
    taskEXIT_CRITICAL(&s_lock);
    if (latest[0] == '\0') return false;
    bool disp, sb;
    newer_for(latest, &disp, &sb);
    return disp || sb;
}

// ── Manifest prüfen ─────────────────────────────────────────────────────

typedef struct {
    char  *buf;
    size_t len;
} body_t;

static esp_err_t manifest_event(esp_http_client_event_t *evt)
{
    body_t *b = (body_t *)evt->user_data;
    /* Nur den Body der endgültigen Antwort sammeln (GitHub leitet zweimal um) */
    if (evt->event_id == HTTP_EVENT_ON_DATA && esp_http_client_get_status_code(evt->client) == 200) {
        size_t n = evt->data_len;
        if (b->len + n >= OTA_MANIFEST_MAX) n = OTA_MANIFEST_MAX - 1 - b->len;
        memcpy(b->buf + b->len, evt->data, n);
        b->len += n;
        b->buf[b->len] = '\0';
    }
    return ESP_OK;
}

static bool check_manifest(void)
{
    if (!womo_wifi_is_connected()) {
        ESP_LOGI(TAG, "Update-Prüfung: kein WLAN");
        if (!s_install_running) set_error(WOMO_OTA_ERR_NO_WIFI, NULL);
        return false;
    }
    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    if (tm_now.tm_year + 1900 < 2024) {
        ESP_LOGW(TAG, "Update-Prüfung: Uhrzeit ungültig (%d)", tm_now.tm_year + 1900);
        if (!s_install_running) set_error(WOMO_OTA_ERR_TIME, NULL);
        return false;
    }
    body_t body = { .buf = heap_caps_calloc(1, OTA_MANIFEST_MAX, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) };
    if (!body.buf) return false;

    set_phase(WOMO_OTA_CHECKING, -1);
    esp_http_client_config_t cfg = {
        .url            = WOMO_OTA_MANIFEST_URL,
        .cert_pem       = womo_ota_ca_pem,
        .timeout_ms     = 10000,
        .event_handler  = manifest_event,
        .user_data      = &body,
        .buffer_size    = 4096,     /* lange Location-Header der Umleitung */
        .buffer_size_tx = 2048,
    };
    bool ok = false;
    char detail[40] = "";
    womo_http_mutex_acquire();
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    esp_err_t err = c ? esp_http_client_perform(c) : ESP_ERR_NO_MEM;
    int status = c ? esp_http_client_get_status_code(c) : 0;
    if (c) esp_http_client_cleanup(c);
    womo_http_mutex_release();

    if (err == ESP_OK && status == 200) {
        cJSON *root = cJSON_Parse(body.buf);
        const cJSON *j_ver = root ? cJSON_GetObjectItem(root, "version") : NULL;
        unsigned v[3];
        if (cJSON_IsString(j_ver) && womo_version_parse(j_ver->valuestring, v)) {
            taskENTER_CRITICAL(&s_lock);
            strlcpy(s_st.latest, j_ver->valuestring, sizeof(s_st.latest));
            s_st.checked = true;
            taskEXIT_CRITICAL(&s_lock);
            ESP_LOGI(TAG, "Neueste Version %s (Display %s)", j_ver->valuestring, womo_ota_running_version());
            ok = true;
        } else {
            ESP_LOGW(TAG, "Manifest ohne gültige Version: %.80s", body.buf);
            strlcpy(detail, "manifest", sizeof(detail));
        }
        cJSON_Delete(root);
    } else {
        ESP_LOGW(TAG, "Manifest nicht ladbar: %s, HTTP %d", esp_err_to_name(err), status);
        if (err != ESP_OK) strlcpy(detail, esp_err_to_name(err), sizeof(detail));
        else               snprintf(detail, sizeof(detail), "HTTP %d", status);
    }
    free(body.buf);

    if (!s_install_running) {
        if (ok) set_phase(WOMO_OTA_IDLE, 0);
        else    set_error_detail(WOMO_OTA_ERR_CHECK, NULL, detail);
    }
    return ok;
}

static void check_task(void *arg)
{
    (void)arg;
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(OTA_FIRST_CHECK_DELAY_MS));
    for (;;) {
        bool ok = s_install_running ? true : check_manifest();
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(ok ? WOMO_OTA_CHECK_INTERVAL_MS : OTA_RETRY_MS));
    }
}

esp_err_t womo_ota_init(void)
{
    if (s_check_task) return ESP_OK;
    ESP_LOGI(TAG, "Firmware %s aus %s", womo_ota_running_version(),
             esp_ota_get_running_partition() ? esp_ota_get_running_partition()->label : "?");
    if (xTaskCreateWithCaps(check_task, "ota_chk", OTA_CHECK_STACK, NULL, OTA_TASK_PRIO,
                            &s_check_task, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        s_check_task = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void womo_ota_check_now(void)
{
    if (s_check_task && !s_install_running) xTaskNotifyGive(s_check_task);
}

// ── Installation ────────────────────────────────────────────────────────

/* Sensorboard aktualisieren: ota_start, Fortschritt per Topic "ota", Erfolg = cfg meldet neue Version */
static bool install_sensorboard(const char *latest)
{
    set_phase(WOMO_OTA_SB, 0);
    womo_sb_ota_t o;
    womo_sensorboard_get_ota(&o);
    uint32_t count = o.count;

    esp_err_t err = ESP_FAIL;
    for (int i = 0; i < 3 && err != ESP_OK; i++) {
        err = womo_sensorboard_send_ota_start(latest);
        if (err != ESP_OK) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    if (err != ESP_OK) {
        set_error(WOMO_OTA_ERR_SB_LINK, NULL);
        return false;
    }

    int64_t t0 = esp_timer_get_time(), last = t0;
    bool restarting = false;
    while ((esp_timer_get_time() - t0) < (int64_t)WOMO_OTA_SB_TIMEOUT_MS * 1000) {
        vTaskDelay(pdMS_TO_TICKS(500));
        int64_t now = esp_timer_get_time();
        womo_sensorboard_get_ota(&o);
        if (o.count != count) {
            count = o.count;
            last  = now;
            if (o.state == WOMO_SB_OTA_ERROR) {
                set_error(WOMO_OTA_ERR_SB, o.err);
                return false;
            }
            if (o.state == WOMO_SB_OTA_RUN && !restarting) set_phase(WOMO_OTA_SB, o.pct);
            if (o.state == WOMO_SB_OTA_DONE && !restarting) {
                restarting = true;
                set_phase(WOMO_OTA_SB_RESTART, -1);
            }
        }
        if (restarting) {
            char fw[WOMO_OTA_VERSION_MAX_LEN];
            if (womo_sensorboard_get_fw(fw, sizeof(fw), OTA_SB_FW_MAX_AGE_MS) && strcmp(fw, latest) == 0) {
                ESP_LOGI(TAG, "Sensorboard läuft mit %s", fw);
                return true;
            }
        } else if ((now - last) > (int64_t)OTA_SB_STALL_MS * 1000) {
            set_error(WOMO_OTA_ERR_SB_LINK, NULL);   /* kein Fortschritt mehr gemeldet */
            return false;
        }
    }
    set_error(restarting ? WOMO_OTA_ERR_SB_TIMEOUT : WOMO_OTA_ERR_SB_LINK, NULL);
    return false;
}

static bool install_display(const char *latest)
{
    set_phase(WOMO_OTA_DISPLAY, 0);
    char url[160];
    snprintf(url, sizeof(url), WOMO_OTA_IMAGE_URL_FMT, latest, WOMO_OTA_IMAGE_DISPLAY);
    ESP_LOGI(TAG, "Display-Update %s → %s: %s", womo_ota_running_version(), latest, url);

    esp_http_client_config_t http = {
        .url               = url,
        .cert_pem          = womo_ota_ca_pem,
        .timeout_ms        = WOMO_OTA_STALL_TIMEOUT_MS,
        .keep_alive_enable = true,
        .buffer_size       = 4096,
        .buffer_size_tx    = 2048,
    };
    esp_https_ota_config_t cfg = { .http_config = &http };
    esp_https_ota_handle_t h = NULL;
    womo_ota_err_t fail = WOMO_OTA_ERR_DOWNLOAD;
    esp_err_t fail_err = ESP_OK;

    womo_http_mutex_acquire();   /* Wetter/Geocode warten, TLS-Speicher reicht nur für eine Sitzung */
    esp_err_t err = esp_https_ota_begin(&cfg, &h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_https_ota_begin: %s", esp_err_to_name(err));
        fail_err = err;
        goto out;
    }
    esp_app_desc_t desc;
    if (esp_https_ota_get_img_desc(h, &desc) != ESP_OK || strcmp(desc.version, latest) != 0) {
        ESP_LOGE(TAG, "Image-Version passt nicht (erwartet %s)", latest);
        fail = WOMO_OTA_ERR_VERIFY;
        fail_err = ESP_ERR_INVALID_VERSION;
        goto abort;
    }
    int last_pct = -2;
    while ((err = esp_https_ota_perform(h)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
        int total = esp_https_ota_get_image_size(h);
        int read  = esp_https_ota_get_image_len_read(h);
        int pct   = (total > 0) ? (int)((int64_t)read * 100 / total) : -1;
        if (pct != last_pct) {
            last_pct = pct;
            set_phase(WOMO_OTA_DISPLAY, pct);
        }
    }
    if (err != ESP_OK || !esp_https_ota_is_complete_data_received(h)) {
        ESP_LOGE(TAG, "Download abgebrochen bei %d %%: %s", last_pct, esp_err_to_name(err));
        fail_err = (err != ESP_OK) ? err : ESP_ERR_INVALID_SIZE;
        goto abort;
    }
    err = esp_https_ota_finish(h);   /* prüft Image + Signatur, setzt Boot-Partition */
    h = NULL;
    womo_http_mutex_release();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Image ungültig: %s", esp_err_to_name(err));
        set_error_esp(err == ESP_ERR_OTA_VALIDATE_FAILED ? WOMO_OTA_ERR_VERIFY : WOMO_OTA_ERR_DOWNLOAD, err);
        return false;
    }
    return true;

abort:
    esp_https_ota_abort(h);
out:
    womo_http_mutex_release();
    set_error_esp(fail, fail_err);
    return false;
}

static void install_task(void *arg)
{
    (void)arg;
    womo_ota_status_t st;
    womo_ota_get_status(&st);
    bool disp, sb;
    newer_for(st.latest, &disp, &sb);

    /* Erst das Sensorboard: es kennt danach ggf. ein neues Protokoll, das neue Display kommt gleich nach */
    bool ok = true;
    if (sb) ok = install_sensorboard(st.latest);
    if (ok && disp) {
        /* Hinweis zeigen, dann dunkel (main.c reagiert auf WOMO_OTA_DISPLAY). Das Licht-aus
         * schaltet den Eco-Modus mit DFS ein → vollen CPU-Takt hier selbst festhalten,
         * sonst rechnet Software-AES über 2,3 MB mit 80 MHz. */
        set_phase(WOMO_OTA_DISPLAY_PREP, 0);
        vTaskDelay(pdMS_TO_TICKS(WOMO_OTA_DARK_NOTICE_MS));
#if CONFIG_PM_ENABLE
        esp_pm_lock_handle_t cpu_lock = NULL;
        if (esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "womo_ota", &cpu_lock) == ESP_OK) {
            esp_pm_lock_acquire(cpu_lock);
        }
#endif
        ok = install_display(st.latest);
#if CONFIG_PM_ENABLE
        if (cpu_lock) {
            esp_pm_lock_release(cpu_lock);
            esp_pm_lock_delete(cpu_lock);
        }
#endif
    }

    if (ok) {
        set_phase(WOMO_OTA_DONE, 100);
        if (disp) {
            ESP_LOGI(TAG, "Update %s installiert, Neustart", st.latest);
            vTaskDelay(pdMS_TO_TICKS(OTA_RESTART_DELAY_MS));
            esp_restart();
        }
    }
    s_install_running = false;
    vTaskDelete(NULL);
}

esp_err_t womo_ota_install(void)
{
    if (s_install_running) return ESP_ERR_INVALID_STATE;
    womo_ota_status_t st;
    womo_ota_get_status(&st);
    bool disp, sb;
    if (st.latest[0] == '\0') return ESP_ERR_INVALID_STATE;
    newer_for(st.latest, &disp, &sb);
    if (!disp && !sb) return ESP_ERR_INVALID_STATE;
    /* Ein zu altes Sensorboard ohne Versionsmeldung wird nicht erkannt → vorher per USB flashen */
    s_install_running = true;
    if (xTaskCreate(install_task, "ota_inst", OTA_INSTALL_STACK, NULL, OTA_TASK_PRIO, NULL) != pdPASS) {
        s_install_running = false;
        set_error(WOMO_OTA_ERR_NO_MEM, NULL);
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

// ── Rollback-Schutz ─────────────────────────────────────────────────────

void womo_ota_confirm(void)
{
    esp_ota_img_states_t st;
    const esp_partition_t *run = esp_ota_get_running_partition();
    if (!run || esp_ota_get_state_partition(run, &st) != ESP_OK || st != ESP_OTA_IMG_PENDING_VERIFY) {
        return;
    }
    esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    ESP_LOGI(TAG, "Image %s bestätigt: %s", womo_ota_running_version(), esp_err_to_name(err));
}

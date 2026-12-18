/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * ota_update.c – Firmware-Update des Sensorboards per HTTPS (GitHub Release).
 *
 * Das Display schickt nur die Version (cmd "ota_start"), die URL wird aus
 * WOMO_OTA_IMAGE_URL_FMT gebaut (ESP-NOW-Frame max. 250 Byte). Die Signatur
 * prüft esp_https_ota_finish() gegen den Schlüssel der laufenden App
 * (CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT).
 */
#include "ota_update.h"

#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "driver/gpio.h"

#include "sensor_config.h"
#include "network/wifi/sensor_wifi.h"
#include "womo_config.h"
#include "womo_version.h"

#define TAG "ota_update"

static ota_upd_status_t s_status = { .state = OTA_UPD_IDLE, .pct = 0 };
static bool s_changed = false;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static char s_version[WOMO_OTA_VERSION_MAX_LEN];
static esp_timer_handle_t s_confirm_timer = NULL;

static void set_status(ota_upd_state_t st, int pct, const char *err)
{
    taskENTER_CRITICAL(&s_lock);
    s_status.state = st;
    s_status.pct   = pct;
    strlcpy(s_status.err, err ? err : "", sizeof(s_status.err));
    s_changed = true;
    taskEXIT_CRITICAL(&s_lock);
}

bool ota_update_is_busy(void)
{
    taskENTER_CRITICAL(&s_lock);
    bool busy = (s_status.state == OTA_UPD_RUNNING || s_status.state == OTA_UPD_DONE);
    taskEXIT_CRITICAL(&s_lock);
    return busy;
}

const char *ota_update_running_version(void)
{
    return esp_app_get_description()->version;
}

/* Neustart für Update/Rollback: Display-5V (GPIO7, steht auf HIGH) über den Reset
 * festhalten, sonst verlöre das Display mitten im Update den Strom. app_main()
 * erkennt ESP_RST_SW, bleibt wach und löst den Hold ohne Aus-Puls. */
static void ota_restart(void)
{
    gpio_hold_en(SENSOR_DISPLAY_PWR_GPIO);
    esp_restart();
}

// ── Rollback-Schutz ─────────────────────────────────────────────────────

static void confirm_timeout_cb(void *arg)
{
    (void)arg;
    ESP_LOGE(TAG, "Neues Image nach %d s nicht bestätigt (kein Display) → Neustart, Rollback",
             SENSOR_OTA_CONFIRM_TIMEOUT_MS / 1000);
    ota_restart();
}

void ota_update_boot_check(void)
{
    esp_ota_img_states_t st;
    const esp_partition_t *run = esp_ota_get_running_partition();
    ESP_LOGI(TAG, "Firmware %s aus %s", ota_update_running_version(), run ? run->label : "?");
    if (!run || esp_ota_get_state_partition(run, &st) != ESP_OK || st != ESP_OTA_IMG_PENDING_VERIFY) {
        return;
    }
    ESP_LOGW(TAG, "Neues Image wartet auf Bestätigung (erster Frame vom Display)");
    const esp_timer_create_args_t args = { .callback = confirm_timeout_cb, .name = "ota_confirm" };
    if (esp_timer_create(&args, &s_confirm_timer) == ESP_OK) {
        esp_timer_start_once(s_confirm_timer, (uint64_t)SENSOR_OTA_CONFIRM_TIMEOUT_MS * 1000ULL);
    }
}

void ota_update_confirm(void)
{
    esp_ota_img_states_t st;
    const esp_partition_t *run = esp_ota_get_running_partition();
    if (!run || esp_ota_get_state_partition(run, &st) != ESP_OK || st != ESP_OTA_IMG_PENDING_VERIFY) {
        return;
    }
    if (s_confirm_timer) esp_timer_stop(s_confirm_timer);
    esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    ESP_LOGI(TAG, "Image %s bestätigt: %s", ota_update_running_version(), esp_err_to_name(err));
}

// ── Download ────────────────────────────────────────────────────────────

static void ota_task(void *arg)
{
    (void)arg;
    char url[160];
    snprintf(url, sizeof(url), WOMO_OTA_IMAGE_URL_FMT, s_version, WOMO_OTA_IMAGE_SENSORBOARD);
    ESP_LOGI(TAG, "Update %s → %s: %s", ota_update_running_version(), s_version, url);

    esp_http_client_config_t http = {
        .url               = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms        = WOMO_OTA_STALL_TIMEOUT_MS,
        .keep_alive_enable = true,
        .buffer_size       = 4096,   /* GitHub-Redirect: lange Location-Header */
        .buffer_size_tx    = 2048,   /* Request-Zeile mit langer CDN-URL */
    };
    esp_https_ota_config_t cfg = { .http_config = &http };
    esp_https_ota_handle_t h = NULL;
    const char *err_code = NULL;

    esp_err_t err = esp_https_ota_begin(&cfg, &h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_https_ota_begin: %s", esp_err_to_name(err));
        err_code = "http";
        goto out;
    }

    esp_app_desc_t desc;
    if (esp_https_ota_get_img_desc(h, &desc) != ESP_OK || strcmp(desc.version, s_version) != 0) {
        ESP_LOGE(TAG, "Image-Version passt nicht (erwartet %s)", s_version);
        err_code = "version";
        goto abort;
    }

    int last_pct = -2;
    while ((err = esp_https_ota_perform(h)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
        int total = esp_https_ota_get_image_size(h);
        int read  = esp_https_ota_get_image_len_read(h);
        int pct   = (total > 0) ? (int)((int64_t)read * 100 / total) : -1;
        if (pct != last_pct) {
            last_pct = pct;
            set_status(OTA_UPD_RUNNING, pct, NULL);
        }
    }
    if (err != ESP_OK || !esp_https_ota_is_complete_data_received(h)) {
        ESP_LOGE(TAG, "Download abgebrochen: %s", esp_err_to_name(err));
        err_code = "http";
        goto abort;
    }

    err = esp_https_ota_finish(h);   /* prüft Image + Signatur, setzt Boot-Partition */
    h = NULL;
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Image ungültig: %s", esp_err_to_name(err));
        err_code = (err == ESP_ERR_OTA_VALIDATE_FAILED) ? "verify" : "flash";
        goto out;
    }

    ESP_LOGI(TAG, "Update %s installiert, Neustart", s_version);
    set_status(OTA_UPD_DONE, 100, NULL);
    vTaskDelay(pdMS_TO_TICKS(SENSOR_OTA_RESTART_DELAY_MS));   /* Topic "ota" noch senden */
    ota_restart();

abort:
    esp_https_ota_abort(h);
out:
    set_status(OTA_UPD_ERROR, 0, err_code ? err_code : "fail");
    vTaskDelete(NULL);
}

esp_err_t ota_update_start(const char *version)
{
    unsigned v[3];
    if (!womo_version_parse(version, v) || strlen(version) >= sizeof(s_version)) {
        set_status(OTA_UPD_ERROR, 0, "version");
        return ESP_ERR_INVALID_ARG;
    }
    taskENTER_CRITICAL(&s_lock);
    bool busy = (s_status.state == OTA_UPD_RUNNING || s_status.state == OTA_UPD_DONE);
    taskEXIT_CRITICAL(&s_lock);
    if (busy) {
        return ESP_ERR_INVALID_STATE;   /* kein Statuswechsel, laufendes Update meldet weiter */
    }
    if (!sensor_wifi_is_connected()) {
        set_status(OTA_UPD_ERROR, 0, "no_wifi");
        return ESP_ERR_INVALID_STATE;
    }
    strlcpy(s_version, version, sizeof(s_version));
    set_status(OTA_UPD_RUNNING, 0, NULL);
    if (xTaskCreate(ota_task, "ota_upd", SENSOR_OTA_TASK_STACK, NULL, SENSOR_OTA_TASK_PRIO, NULL) != pdPASS) {
        set_status(OTA_UPD_ERROR, 0, "no_mem");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

bool ota_update_poll(ota_upd_status_t *out)
{
    taskENTER_CRITICAL(&s_lock);
    bool changed = s_changed;
    s_changed = false;
    if (out) *out = s_status;
    taskEXIT_CRITICAL(&s_lock);
    return changed;
}

/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_display_cfg.c – Einstellungen der Hintergrundbeleuchtung
 * Die Logik (Timer, Ruhezeit, Aufwecken) liegt in main.c.
 */
#include "womo_display_cfg.h"
#include "freertos/FreeRTOS.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"

static const char *TAG = "disp_cfg";
#define NVS_NS  "womo_disp"

static womo_disp_cfg_t s_cfg = {
    .auto_off_on  = false,              /* Standard: bisheriges Verhalten */
    .auto_off_min = WOMO_DISP_AUTO_OFF_DEFAULT_MIN,
    .wake         = WOMO_DISP_WAKE_ALL,
    .quiet        = true,               /* Standard: bisheriges Verhalten */
    .air_view     = WOMO_AIR_VIEW_FULL,
    .shore_on     = false,              /* Standard: bisheriges Verhalten */
};
static womo_disp_cfg_change_cb_t s_change_cb = NULL;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

void womo_disp_cfg_init(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        ESP_LOGI(TAG, "Kein NVS-Eintrag – Standardwerte werden verwendet");
        return;
    }
    uint8_t v8;
    /* "auto_off" = Minuten. Bis 2026-12-18 ohne "auto_on": 0 hieß aus, 1–5 ein */
    uint8_t mins = 0;
    bool have_mins = (nvs_get_u8(h, "auto_off", &mins) == ESP_OK && mins <= WOMO_DISP_AUTO_OFF_MAX_MIN);
    if (nvs_get_u8(h, "auto_on", &v8) == ESP_OK) {
        s_cfg.auto_off_on = (v8 != 0);
    } else if (have_mins) {
        s_cfg.auto_off_on = (mins != 0);
    }
    if (have_mins && mins >= WOMO_DISP_AUTO_OFF_MIN_MIN) s_cfg.auto_off_min = mins;
    if (nvs_get_u8(h, "wake",     &v8) == ESP_OK && v8 < WOMO_DISP_WAKE_COUNT)        s_cfg.wake = v8;
    if (nvs_get_u8(h, "quiet",    &v8) == ESP_OK)                                     s_cfg.quiet = (v8 != 0);
    if (nvs_get_u8(h, "air_view", &v8) == ESP_OK && v8 < WOMO_AIR_VIEW_COUNT)         s_cfg.air_view = v8;
    if (nvs_get_u8(h, "shore_on", &v8) == ESP_OK)                                     s_cfg.shore_on = (v8 != 0);
    nvs_close(h);
    ESP_LOGI(TAG, "Display aus NVS: Auto-Aus %s %u min, Aufwecken %u, Nachtruhe %u",
             s_cfg.auto_off_on ? "EIN" : "AUS", s_cfg.auto_off_min, s_cfg.wake, s_cfg.quiet);
}

void womo_disp_cfg_get(womo_disp_cfg_t *out)
{
    if (!out) return;
    taskENTER_CRITICAL(&s_lock);
    *out = s_cfg;
    taskEXIT_CRITICAL(&s_lock);
}

void womo_disp_cfg_set(const womo_disp_cfg_t *in)
{
    if (!in || in->auto_off_min < WOMO_DISP_AUTO_OFF_MIN_MIN || in->auto_off_min > WOMO_DISP_AUTO_OFF_MAX_MIN ||
        in->wake >= WOMO_DISP_WAKE_COUNT || in->air_view >= WOMO_AIR_VIEW_COUNT) return;
    taskENTER_CRITICAL(&s_lock);
    s_cfg = *in;
    taskEXIT_CRITICAL(&s_lock);

    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, "auto_off", in->auto_off_min);
        nvs_set_u8(h, "auto_on",  in->auto_off_on ? 1 : 0);
        nvs_set_u8(h, "air_view", in->air_view);
        nvs_set_u8(h, "shore_on", in->shore_on ? 1 : 0);
        nvs_set_u8(h, "wake",     in->wake);
        nvs_set_u8(h, "quiet",    in->quiet ? 1 : 0);
        nvs_commit(h);
        nvs_close(h);
    } else {
        ESP_LOGW(TAG, "NVS nicht beschreibbar – Einstellung gilt nur bis zum Neustart");
    }
    if (s_change_cb) s_change_cb();
}

void womo_disp_cfg_register_change_cb(womo_disp_cfg_change_cb_t cb)
{
    s_change_cb = cb;
}

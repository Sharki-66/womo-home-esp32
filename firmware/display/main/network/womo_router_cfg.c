/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_router_cfg.c – Router-Typ (Einstellungen > AP)
 */
#include "womo_router_cfg.h"
#include "freertos/FreeRTOS.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"

static const char *TAG = "router_cfg";
#define NVS_NS   "womo_router"
#define NVS_KEY  "type"

static volatile womo_router_type_t s_type = WOMO_ROUTER_TYPE_RUTX11;
static womo_router_cfg_change_cb_t s_change_cb = NULL;

void womo_router_cfg_init(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        ESP_LOGI(TAG, "Kein NVS-Eintrag – Router-Typ RUTX11");
        return;
    }
    uint8_t v8;
    if (nvs_get_u8(h, NVS_KEY, &v8) == ESP_OK && v8 < WOMO_ROUTER_TYPE_COUNT) {
        s_type = (womo_router_type_t)v8;
    }
    nvs_close(h);
    ESP_LOGI(TAG, "Router-Typ aus NVS: %s", s_type == WOMO_ROUTER_TYPE_NONE ? "kein Router" : "RUTX11");
}

womo_router_type_t womo_router_cfg_get(void)
{
    return s_type;
}

bool womo_router_cfg_present(void)
{
    return s_type == WOMO_ROUTER_TYPE_RUTX11;
}

void womo_router_cfg_set(womo_router_type_t type)
{
    if (type >= WOMO_ROUTER_TYPE_COUNT || type == s_type) return;
    s_type = type;

    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, NVS_KEY, (uint8_t)type);
        nvs_commit(h);
        nvs_close(h);
    } else {
        ESP_LOGW(TAG, "NVS nicht beschreibbar – Einstellung gilt nur bis zum Neustart");
    }
    ESP_LOGI(TAG, "Router-Typ → %s", type == WOMO_ROUTER_TYPE_NONE ? "kein Router" : "RUTX11");
    if (s_change_cb) s_change_cb();
}

void womo_router_cfg_register_change_cb(womo_router_cfg_change_cb_t cb)
{
    s_change_cb = cb;
}

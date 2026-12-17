/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_router_cfg.h – Router-Typ (Einstellungen > AP, NVS „womo_router“)
 *
 * RUTX11: Display fragt den Teltonika-Router per UCI/JSON-RPC ab
 *         (WLAN/LTE/AP/GPS/Tarif, router_poll_task in main.c).
 * NONE:   Kein RUTX11 (fremder Router, Hotspot, Campingplatz-WLAN). Keine
 *         Router-Abfragen, Router-Anzeigen ausgeblendet, Standort nur von Hand
 *         (womo_place). ESP-NOW zum Sensorboard ist davon nicht betroffen.
 */
#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WOMO_ROUTER_TYPE_RUTX11 = 0,   /* Standard: bisheriges Verhalten */
    WOMO_ROUTER_TYPE_NONE   = 1,
    WOMO_ROUTER_TYPE_COUNT
} womo_router_type_t;

typedef void (*womo_router_cfg_change_cb_t)(void);

/* NVS lesen – nur aus Task mit internem Stack (NVS schaltet den Flash-Cache ab) */
void womo_router_cfg_init(void);
/* Thread-sicher, aus jedem Task */
womo_router_type_t womo_router_cfg_get(void);
/* true = RUTX11 eingestellt (Router-Abfragen aktiv) */
bool womo_router_cfg_present(void);
/* Speichert ins NVS und ruft den Change-Callback – nur aus dem LVGL-Task */
void womo_router_cfg_set(womo_router_type_t type);
void womo_router_cfg_register_change_cb(womo_router_cfg_change_cb_t cb);

#ifdef __cplusplus
}
#endif

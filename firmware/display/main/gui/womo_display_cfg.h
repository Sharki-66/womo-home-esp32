/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_display_cfg.h – Einstellungen der Hintergrundbeleuchtung
 * (Einstellungen > System > Display, NVS „womo_disp“)
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WOMO_DISP_AUTO_OFF_MIN_MIN      1   /* Display-Aus-Automatik: 1–5 min (EIN/AUS extra) */
#define WOMO_DISP_AUTO_OFF_MAX_MIN      5
#define WOMO_DISP_AUTO_OFF_DEFAULT_MIN  3   /* Startwert beim ersten Einschalten */

/* Bei neuer Meldung im Fehler-Stapel einschalten */
typedef enum {
    WOMO_DISP_WAKE_NEVER = 0,   /* nie */
    WOMO_DISP_WAKE_ALARM,       /* nur Alarm */
    WOMO_DISP_WAKE_ALL,         /* Warnung + Alarm (in der Ruhezeit nur Alarm) */
    WOMO_DISP_WAKE_COUNT
} womo_disp_wake_t;

/* Ansicht des Innenluft-Blocks (langer Druck schaltet reihum) */
typedef enum {
    WOMO_AIR_VIEW_FULL = 0,     /* Feuchte | Temp, bVOC, CO2, IAQ als Zahl */
    WOMO_AIR_VIEW_TEXT,         /* Feuchte, Temp, „Luft: gut“ (IAQ als Text) */
    WOMO_AIR_VIEW_SIMPLE,       /* nur Feuchte, Temp */
    WOMO_AIR_VIEW_COUNT
} womo_air_view_t;

typedef struct {
    bool    auto_off_on;        /* Display-Aus-Automatik EIN/AUS */
    uint8_t auto_off_min;       /* 1–5 min, bleibt beim Ausschalten erhalten */
    uint8_t wake;               /* womo_disp_wake_t */
    bool    quiet;              /* Nachtruhe 22–8 Uhr (Licht nach 5 min aus, nur Alarm weckt) */
    uint8_t air_view;           /* womo_air_view_t, Ansicht Innenluft */
    bool    shore_on;           /* Bei Landstrom tagsüber immer an (Nachtruhe gilt weiter) */
} womo_disp_cfg_t;

typedef void (*womo_disp_cfg_change_cb_t)(void);

/* NVS lesen – nur aus Task mit internem Stack (NVS schaltet den Flash-Cache ab) */
void womo_disp_cfg_init(void);
void womo_disp_cfg_get(womo_disp_cfg_t *out);
/* Speichert ins NVS und ruft den Change-Callback – nur aus dem LVGL-Task */
void womo_disp_cfg_set(const womo_disp_cfg_t *in);
void womo_disp_cfg_register_change_cb(womo_disp_cfg_change_cb_t cb);

#ifdef __cplusplus
}
#endif

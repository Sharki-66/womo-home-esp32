/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_place.h – Standort von Hand (Ortssuche über Open-Meteo Geocoding)
 *
 * Für Betrieb ohne GPS (kein RUTX11 oder kein Fix). Rangfolge beim Wetter:
 * Live-GPS vom Router > Standort von Hand > letzte GPS-Position aus NVS.
 *
 * Suche: https://geocoding-api.open-meteo.com/v1/search (ohne Schlüssel,
 * nur Ortsnamen; Postleitzahlen findet die API für DE nicht, geprüft 2026-12-17;
 * Umlaute dürfen fehlen: „Munchen“ → München).
 * Gespeichert in NVS „womo_loc“ (name, lat_e6, lon_e6).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define WOMO_PLACE_NAME_LEN    64
#define WOMO_PLACE_QUERY_LEN   48
#define WOMO_PLACE_SEARCH_MAX   5

typedef struct {
    char   name[WOMO_PLACE_NAME_LEN];   /* „Ort, Bundesland“ (Anzeige) */
    double lat;
    double lon;
} womo_place_t;

typedef struct {
    esp_err_t    err;                    /* ESP_OK auch bei 0 Treffern */
    uint8_t      count;
    womo_place_t items[WOMO_PLACE_SEARCH_MAX];
    char         country[WOMO_PLACE_SEARCH_MAX][4];   /* ISO-Code, nur Anzeige */
} womo_place_search_result_t;

typedef void (*womo_place_change_cb_t)(void);

/* NVS lesen – nur aus Task mit internem Stack */
void womo_place_init(void);
/* Standort von Hand, false = keiner gesetzt. Thread-sicher. */
bool womo_place_get(womo_place_t *out);
/* Setzen (NULL = löschen), schreibt NVS und ruft den Change-Callback – nur LVGL-Task */
void womo_place_set(const womo_place_t *place);
void womo_place_register_change_cb(womo_place_change_cb_t cb);

/* Ortssuche starten (eigene Task, HTTPS unter womo_http_mutex).
 * lang: „de“/„en“. ESP_ERR_INVALID_STATE, solange eine Suche läuft. */
esp_err_t womo_place_search_start(const char *query, const char *lang);
bool womo_place_search_busy(void);
/* Ergebnis abholen (einmalig), true = Ergebnis lag vor. Aus dem LVGL-Timer pollen. */
bool womo_place_search_take(womo_place_search_result_t *out);

#ifdef __cplusplus
}
#endif

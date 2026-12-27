/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

/**
 * gas_usage.h
 *
 * Gasentnahme je Flasche aus dem Gewichtsverlauf (reine Rechnung, keine Hardware,
 * nicht thread-safe). Zeiten in Sekunden Laufzeit (esp_timer), im NVS als Uhrzeit.
 *
 * Je Flasche wird die Abnahme ab einem Bezugsgewicht aufsummiert. Fehlen
 * SENSOR_GAS_ACTIVE_EPS_KG (durch zwei Messungen bestätigt), gilt das als "Schritt":
 * Die Flasche gibt Gas ab.
 *
 *   - Schritt der anderen Flasche als zuletzt = Wechsel → Warnung (umgeschaltet?)
 *   - 3 Wechsel innerhalb SENSOR_GAS_LEAK_WINDOW_S (V, H, V, H) = beide nehmen
 *     nebeneinander ab. Bei Umschaltung von Hand unmöglich → Verdacht auf Gasleck.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GAS_USAGE_CHANGES 3

typedef struct {
    bool   ok;      // Flasche steht auf der Waage, Wert gültig
    double kg;      // Bruttogewicht
    double t;       // Messzeitpunkt (s)
} gas_usage_in_t;

typedef struct {
    bool   has_ref;
    bool   prev_valid;    // false nach dem Laden: erste Messung nur merken
    double ref_kg;        // Bezugsgewicht des laufenden Schritts
    double start_kg;      // letzter Messpunkt vor Beginn der Abnahme (Basis der Rate)
    double start_t;
    double prev_kg;       // vorige Messung
    double prev_t;
    double step_t;        // letzter Schritt
    double rate1h;        // kg/h, geglättet
    double rate2h;
} gas_usage_bottle_t;

typedef struct {
    gas_usage_bottle_t b[2];
    int    last;                          // zuletzt benutzte Flasche (0/1), -1 = unbekannt
    int    chg_n;                         // gültige Einträge in chg_t
    double chg_t[GAS_USAGE_CHANGES];      // letzte Wechsel, neuester zuerst
    bool   leak;
} gas_usage_t;

// NVS-Abbild: Zeiten als Uhrzeit (UTC, s)
typedef struct {
    double  ref_kg[2];
    double  start_kg[2];
    double  start_e[2];
    double  step_e[2];
    double  rate1h[2];
    double  rate2h[2];
    double  chg_e[GAS_USAGE_CHANGES];
    uint8_t has_ref[2];
    int8_t  last;
    uint8_t chg_n;
    uint8_t leak;
    uint8_t reserved[3];
} gas_usage_nvs_t;

void gas_usage_init(gas_usage_t *u);

/** @brief Bezug und Rate einer Flasche verwerfen (Flaschentausch, Kalibrierung, andere Waage). */
void gas_usage_reset_bottle(gas_usage_t *u, int i);

/** @brief Wechsel-Historie und Leckverdacht löschen. */
void gas_usage_clear_changes(gas_usage_t *u);

/** @brief Neue Messwerte auswerten. @return true, wenn der Stand gespeichert werden soll. */
bool gas_usage_update(gas_usage_t *u, const gas_usage_in_t in[2], double now);

/** @brief Verbrauch beider Flaschen (kg/h); ohne weitere Schritte fällt er gegen 0. */
void gas_usage_rates(const gas_usage_t *u, double now, double *rate1h, double *rate2h);

/** @brief true, solange der letzte Wechsel höchstens SENSOR_GAS_SWITCH_HOLD_S her ist. */
bool gas_usage_switched(const gas_usage_t *u, double now);

/** @param epoch_now Uhrzeit zu @p now, 0 = unbekannt (dann ohne Zeitbezug) */
void gas_usage_export(const gas_usage_t *u, double now, double epoch_now, gas_usage_nvs_t *out);
void gas_usage_import(gas_usage_t *u, double now, double epoch_now, const gas_usage_nvs_t *in);

#ifdef __cplusplus
}
#endif

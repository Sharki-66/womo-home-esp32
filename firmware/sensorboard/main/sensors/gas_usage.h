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
 * Verbrauch: Je Flasche wird die Abnahme ab einem Bezugsgewicht aufsummiert. Fehlen
 * SENSOR_GAS_ACTIVE_EPS_KG (durch zwei Messungen bestätigt), ergibt das eine Rate.
 *
 * Welche Flasche benutzt wird, wählt der Nutzer (gas_usage_select). Aus dem Gewicht ist
 * das nicht sicher ableitbar: Die Waagen schwanken, und im Sommer wird kaum Gas verbraucht.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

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
    int    selected;      // vom Nutzer gewählte Flasche (0/1), -1 = noch nicht gewählt
} gas_usage_t;

// NVS-Abbild: Zeiten als Uhrzeit (UTC, s). Größe nicht ändern, sonst gehen die
// Voll-Referenzen im selben Blob verloren (Größenprüfung beim Laden).
#define GAS_USAGE_NVS_FMT 2   // 0 = bis 1.1.9: Flasche automatisch erkannt, unzuverlässig
typedef struct {
    double  ref_kg[2];
    double  start_kg[2];
    double  start_e[2];
    double  step_e[2];
    double  rate1h[2];
    double  rate2h[2];
    double  unused_d[3];      // früher Zeiten der letzten Wechsel
    uint8_t has_ref[2];
    int8_t  selected;
    uint8_t unused_b[2];      // früher Anzahl Wechsel, Leckverdacht
    uint8_t fmt;              // GAS_USAGE_NVS_FMT
    uint8_t reserved[2];
} gas_usage_nvs_t;

void gas_usage_init(gas_usage_t *u);

/** @brief Bezug und Rate einer Flasche verwerfen (Flaschentausch, Kalibrierung, andere Waage). */
void gas_usage_reset_bottle(gas_usage_t *u, int i);

/** @brief Neue Messwerte auswerten. @return true, wenn der Stand gespeichert werden soll. */
bool gas_usage_update(gas_usage_t *u, const gas_usage_in_t in[2]);

/** @brief Verbrauch der Flasche @p i (kg/h, -1 = 0); ohne weitere Schritte fällt er gegen 0. */
void gas_usage_rates(const gas_usage_t *u, int i, double now, double *rate1h, double *rate2h);

/** @brief Benutzte Flasche wählen (0/1). Ihre Verbrauchsrechnung beginnt neu. */
void gas_usage_select(gas_usage_t *u, int i);

/** @param epoch_now Uhrzeit zu @p now, 0 = unbekannt (dann ohne Zeitbezug) */
void gas_usage_export(const gas_usage_t *u, double now, double epoch_now, gas_usage_nvs_t *out);
void gas_usage_import(gas_usage_t *u, double now, double epoch_now, const gas_usage_nvs_t *in);

#ifdef __cplusplus
}
#endif

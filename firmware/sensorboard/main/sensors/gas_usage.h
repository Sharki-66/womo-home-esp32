/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

/**
 * gas_usage.h
 *
 * Gasverbrauch je Flasche aus dem Gewichtsverlauf (reine Rechnung, keine Hardware,
 * nicht thread-safe). Zeiten in Sekunden Laufzeit (esp_timer), im NVS als Uhrzeit.
 *
 * Die Waagen schwanken (gemessen bis 0,6 kg). Deshalb zählt nicht jede Abnahme, sondern
 * die Differenz zweier geglätteter Gewichte (Median über 2 h) im Abstand von bis zu
 * GAS_USAGE_HOURS. Auf und Ab hebt sich dabei weitgehend auf.
 *
 * Welche Flasche benutzt wird, wählt der Nutzer (gas_usage_select). Aus dem Gewicht ist
 * das nicht sicher ableitbar: Die Waagen schwanken, und im Sommer wird kaum Gas verbraucht.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GAS_USAGE_HOURS      12    // Zeitraum des Durchschnitts
#define GAS_USAGE_MIN_HOURS  6     // kürzester Zeitraum für einen ersten Wert
#define GAS_USAGE_SAMPLE_S   600   // Abstand der Einzelwerte
#define GAS_USAGE_SAMPLES    12    // Median über 2 h

typedef struct {
    bool   ok;      // Flasche steht auf der Waage, Wert gültig
    double kg;      // Bruttogewicht
} gas_usage_in_t;

// Gewichte: neuester Wert zuerst, 0 = kein Wert
typedef struct {
    float sample[GAS_USAGE_SAMPLES];
    float hour[GAS_USAGE_HOURS + 1];      // geglättet, stündlich
} gas_usage_bottle_t;

typedef struct {
    gas_usage_bottle_t b[2];
    int    selected;      // vom Nutzer gewählte Flasche (0/1), -1 = noch nicht gewählt
    bool   started;
    double sample_t;      // Zeit von sample[0]
    bool   hour_valid;
    double hour_t;        // Zeit von hour[0]
} gas_usage_t;

// NVS-Abbild: Zeit als Uhrzeit (UTC, s). Größe und Lage von selected/fmt nicht ändern, sonst
// gehen die Voll-Referenzen im selben Blob bzw. die Auswahl verloren.
#define GAS_USAGE_NVS_FMT          3   // 0 = bis 1.1.9: Flasche automatisch erkannt, unzuverlässig
#define GAS_USAGE_NVS_FMT_SELECTED 2   // ab hier ist selected die Wahl des Nutzers
typedef struct {
    double  hour_e;       // 0 = kein Verlauf
    float   hour[2][GAS_USAGE_HOURS + 1];
    uint8_t reserved_a[10];
    int8_t  selected;
    uint8_t reserved_b[2];
    uint8_t fmt;
    uint8_t reserved_c[2];
} gas_usage_nvs_t;

void gas_usage_init(gas_usage_t *u);

/** @brief Verlauf einer Flasche verwerfen (Flaschentausch, Kalibrierung, andere Waage). */
void gas_usage_reset_bottle(gas_usage_t *u, int i);

/** @brief Benutzte Flasche wählen (0/1). Ihre Verbrauchsrechnung beginnt neu. */
void gas_usage_select(gas_usage_t *u, int i);

/** @brief Messwerte übernehmen. @return true, wenn der Stand gespeichert werden soll (stündlich, bei Tausch). */
bool gas_usage_update(gas_usage_t *u, const gas_usage_in_t in[2], double now);

/** @brief Durchschnittsverbrauch der Flasche @p i in kg/h (>= 0). @return false = noch unbekannt. */
bool gas_usage_rate(const gas_usage_t *u, int i, double now, double *rate);

/** @param epoch_now Uhrzeit zu @p now, 0 = unbekannt (dann nur die gewählte Flasche) */
void gas_usage_export(const gas_usage_t *u, double now, double epoch_now, gas_usage_nvs_t *out);
void gas_usage_import(gas_usage_t *u, double now, double epoch_now, const gas_usage_nvs_t *in);

#ifdef __cplusplus
}
#endif

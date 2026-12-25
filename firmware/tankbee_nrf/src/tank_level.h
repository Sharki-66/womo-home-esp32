/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * tank_level.h – Kalibrierung und Füllstandsrechnung (ohne Zephyr, am PC testbar)
 *
 * Summe S = LEVEL unten + LEVEL oben. Füllstand = (S − S_leer) / Spanne.
 * Voraussetzung: Kupferband in beiden Abschnitten gleich breit.
 * RL wird mitgespeichert, aber noch nicht verrechnet.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#define TANK_LEVEL_INVALID     0xFFFF
// Nur Plausibilität, kein Messwert: Offsetdrift FDC1004 46 fF (Datenblatt 5.5).
// TODO: nach den ersten Messungen mit Kupferband prüfen.
#define TANK_CAL_MIN_DELTA_FF  200

#define TANK_CAPDAC_MAX        31      // Datenblatt Tabelle 6-4, 3,125 pF pro Stufe
// 8 Stufen = 25 pF. Kleiner als der 30 pF breite Messbereich, dadurch springt die Stufe nicht hin und her.
#define TANK_CAPDAC_STEP       8

typedef struct {
	int32_t level_low_ff;    // CIN1, LEVEL unten
	int32_t rl_ff;           // CIN2, Referenz Flüssigkeit
	int32_t level_high_ff;   // CIN3, LEVEL oben
} tank_caps_t;

typedef struct {
	int32_t empty_ff;        // Summe LEVEL bei leerem Tank
	int32_t span_ff;         // Summenhub leer → 100 %, 0 = nicht kalibriert
	int32_t rl_empty_ff;     // RL beim Leerabgleich (für spätere Kompensation)
	int32_t rl_ref_ff;       // RL beim Referenzstand
	uint8_t empty_set;       // 1 = Leerabgleich vorhanden
	uint8_t reserved[3];
} tank_cal_t;

/** 24-Bit-Rohwert des FDC1004 in fF (pF = raw / 2^19). */
int32_t tank_raw_to_ff(int32_t raw);

/** true, wenn der Rohwert am Rand des Messbereichs liegt. */
bool tank_raw_out_of_range(int32_t raw);

/** Offset der CAPDAC-Stufe in fF. */
int32_t tank_capdac_to_ff(uint8_t capdac);

/**
 * Passende CAPDAC-Stufe zum Rohwert. Liegt er in ±15 pF, bleibt die Stufe stehen,
 * sonst geht es einen Schritt weiter (höchstens bis 0 bzw. TANK_CAPDAC_MAX).
 */
uint8_t tank_capdac_next(uint8_t capdac, int32_t raw);

bool tank_cal_valid(const tank_cal_t *cal);

/** Leerabgleich übernehmen. Eine vorhandene Spanne bleibt bestehen. */
void tank_cal_set_empty(tank_cal_t *cal, const tank_caps_t *caps);

/** Spanne aus dem aktuellen Stand (1–1000 Promille). false = nicht plausibel, cal unverändert. */
bool tank_cal_set_reference(tank_cal_t *cal, const tank_caps_t *caps, uint16_t permille);

/** Füllstand 0–1000 Promille oder TANK_LEVEL_INVALID. */
uint16_t tank_level_permille(const tank_cal_t *cal, const tank_caps_t *caps);

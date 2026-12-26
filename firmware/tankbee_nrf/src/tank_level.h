/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * tank_level.h – Kalibrierung und Füllstandsrechnung (ohne Zephyr, am PC testbar)
 *
 * Jeder LEVEL-Abschnitt wird für sich zwischen seinem Leer- und Vollwert gerechnet
 * (auf 0–100 % begrenzt) und nach seiner Länge gewichtet. Die Abschnitte dürfen
 * deshalb unterschiedlich empfindlich sein. Abgleich nur bei leer und ganz voll.
 * RL wird mitgespeichert, aber noch nicht verrechnet.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#define TANK_LEVEL_INVALID     0xFFFF
// Nur Plausibilität, kein Messwert: Offsetdrift FDC1004 46 fF (Datenblatt 5.5).
// TODO: nach den ersten Messungen mit Kupferband prüfen.
#define TANK_CAL_MIN_DELTA_FF  200

// Anteil von LEVEL unten an der Streifenhöhe. Beide Abschnitte sind gleich lang (Klebeplan).
#define TANK_LOW_SHARE_PERMILLE 500

#define TANK_CAPDAC_MAX        31      // Datenblatt Tabelle 6-4, 3,125 pF pro Stufe
// 3 Stufen = 9,375 pF. Gemessen: Sprung beim Wechsel 0/3/6 höchstens 0,13 pF, bei 8/0 dagegen
// ca. 2 pF (docs/tankbee/kanistertest.md, Messreihe 3). TODO: Stufen über 9 am Tank prüfen.
#define TANK_CAPDAC_STEP       3

typedef struct {
	int32_t level_low_ff;    // CIN1, LEVEL unten
	int32_t rl_ff;           // CIN2, Referenz Flüssigkeit
	int32_t level_high_ff;   // CIN3, LEVEL oben
} tank_caps_t;

typedef struct {
	int32_t low_empty_ff;    // LEVEL unten, leer
	int32_t high_empty_ff;   // LEVEL oben, leer
	int32_t low_span_ff;     // Hub LEVEL unten leer → voll, 0 = nicht kalibriert
	int32_t high_span_ff;    // Hub LEVEL oben leer → voll, 0 = nicht kalibriert
	int32_t rl_empty_ff;     // RL beim Leerabgleich (für spätere Kompensation)
	int32_t rl_full_ff;      // RL beim Vollabgleich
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
 * Abwärts immer auf ein Vielfaches von TANK_CAPDAC_STEP, auch von TANK_CAPDAC_MAX aus.
 */
uint8_t tank_capdac_next(uint8_t capdac, int32_t raw);

bool tank_cal_valid(const tank_cal_t *cal);

/** Leerabgleich übernehmen. Vorhandene Spannen bleiben bestehen. */
void tank_cal_set_empty(tank_cal_t *cal, const tank_caps_t *caps);

/** Vollabgleich, Wasser bis zur Streifen-Oberkante. false = nicht plausibel, cal unverändert. */
bool tank_cal_set_full(tank_cal_t *cal, const tank_caps_t *caps);

/** Füllstand 0–1000 Promille oder TANK_LEVEL_INVALID. */
uint16_t tank_level_permille(const tank_cal_t *cal, const tank_caps_t *caps);

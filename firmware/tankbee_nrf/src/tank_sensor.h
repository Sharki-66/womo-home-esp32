/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/** tank_sensor.h – FDC1004 messen und mitteln */

#pragma once

#include <stdbool.h>
#include "tank_level.h"

typedef struct {
	tank_caps_t caps;
	bool        level_range;   // LEVEL unten oder oben am Rand des Messbereichs
	bool        rl_range;      // RL am Rand des Messbereichs
} tank_sample_t;

/** Mittelwert aus TANKBEE_AVG_SAMPLES Messungen. 0 = ok, sonst Fehler des Treibers. */
int tank_sensor_measure(tank_sample_t *out);

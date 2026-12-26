/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#include "tank_level.h"

#define RAW_LIMIT 8304721     // 99 % von 2^23
#define RAW_15PF  (15 << 19)  // Eingangsbereich laut Datenblatt 5.5

// Division mit kaufmännischer Rundung, den > 0
static int64_t div_round(int64_t num, int64_t den)
{
	return num >= 0 ? (num + den / 2) / den : -((-num + den / 2) / den);
}

int32_t tank_raw_to_ff(int32_t raw)
{
	return (int32_t)div_round((int64_t)raw * 1000, 1 << 19);
}

bool tank_raw_out_of_range(int32_t raw)
{
	return raw >= RAW_LIMIT || raw <= -RAW_LIMIT;
}

int32_t tank_capdac_to_ff(uint8_t capdac)
{
	return (int32_t)capdac * 3125;
}

uint8_t tank_capdac_next(uint8_t capdac, int32_t raw)
{
	if (raw > RAW_15PF) {
		return capdac + TANK_CAPDAC_STEP > TANK_CAPDAC_MAX ? TANK_CAPDAC_MAX
								    : capdac + TANK_CAPDAC_STEP;
	}
	if (raw < -RAW_15PF) {
		return capdac == 0 ? 0 : (capdac - 1) / TANK_CAPDAC_STEP * TANK_CAPDAC_STEP;
	}
	return capdac;
}

bool tank_cal_valid(const tank_cal_t *cal)
{
	return cal->empty_set && cal->low_span_ff >= TANK_CAL_MIN_DELTA_FF &&
	       cal->high_span_ff >= TANK_CAL_MIN_DELTA_FF;
}

void tank_cal_set_empty(tank_cal_t *cal, const tank_caps_t *caps)
{
	cal->low_empty_ff  = caps->level_low_ff;
	cal->high_empty_ff = caps->level_high_ff;
	cal->rl_empty_ff   = caps->rl_ff;
	cal->empty_set     = 1;
}

static bool span_ok(int64_t span)
{
	return span >= TANK_CAL_MIN_DELTA_FF && span <= INT32_MAX;
}

bool tank_cal_set_full(tank_cal_t *cal, const tank_caps_t *caps)
{
	if (!cal->empty_set) {
		return false;
	}
	int64_t low  = (int64_t)caps->level_low_ff - cal->low_empty_ff;
	int64_t high = (int64_t)caps->level_high_ff - cal->high_empty_ff;

	if (!span_ok(low) || !span_ok(high)) {
		return false;
	}
	cal->low_span_ff  = (int32_t)low;
	cal->high_span_ff = (int32_t)high;
	cal->rl_full_ff   = caps->rl_ff;
	return true;
}

// Benetzter Anteil eines Abschnitts, 0–1000 Promille
static int64_t section_permille(int32_t ff, int32_t empty_ff, int32_t span_ff)
{
	int64_t pm = div_round(((int64_t)ff - empty_ff) * 1000, span_ff);

	return pm < 0 ? 0 : pm > 1000 ? 1000 : pm;
}

uint16_t tank_level_permille(const tank_cal_t *cal, const tank_caps_t *caps)
{
	if (!tank_cal_valid(cal)) {
		return TANK_LEVEL_INVALID;
	}
	int64_t low  = section_permille(caps->level_low_ff, cal->low_empty_ff, cal->low_span_ff);
	int64_t high = section_permille(caps->level_high_ff, cal->high_empty_ff, cal->high_span_ff);

	return (uint16_t)div_round(low * TANK_LOW_SHARE_PERMILLE +
				   high * (1000 - TANK_LOW_SHARE_PERMILLE), 1000);
}

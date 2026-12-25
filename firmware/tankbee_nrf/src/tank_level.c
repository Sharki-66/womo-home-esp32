/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#include "tank_level.h"

#define RAW_LIMIT 8304721     // 99 % von 2^23
#define RAW_15PF  (15 << 19)  // Eingangsbereich laut Datenblatt 5.5

static int64_t level_sum(const tank_caps_t *caps)
{
	return (int64_t)caps->level_low_ff + caps->level_high_ff;
}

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
		return capdac < TANK_CAPDAC_STEP ? 0 : capdac - TANK_CAPDAC_STEP;
	}
	return capdac;
}

bool tank_cal_valid(const tank_cal_t *cal)
{
	return cal->empty_set && cal->span_ff >= TANK_CAL_MIN_DELTA_FF;
}

void tank_cal_set_empty(tank_cal_t *cal, const tank_caps_t *caps)
{
	cal->empty_ff    = (int32_t)level_sum(caps);
	cal->rl_empty_ff = caps->rl_ff;
	cal->empty_set   = 1;
}

bool tank_cal_set_reference(tank_cal_t *cal, const tank_caps_t *caps, uint16_t permille)
{
	if (!cal->empty_set || permille == 0 || permille > 1000) {
		return false;
	}
	int64_t delta = level_sum(caps) - cal->empty_ff;

	if (delta < TANK_CAL_MIN_DELTA_FF) {
		return false;
	}
	int64_t span = div_round(delta * 1000, permille);

	if (span > INT32_MAX) {
		return false;
	}
	cal->span_ff   = (int32_t)span;
	cal->rl_ref_ff = caps->rl_ff;
	return true;
}

uint16_t tank_level_permille(const tank_cal_t *cal, const tank_caps_t *caps)
{
	if (!tank_cal_valid(cal)) {
		return TANK_LEVEL_INVALID;
	}
	int64_t pm = div_round((level_sum(caps) - cal->empty_ff) * 1000, cal->span_ff);

	return pm < 0 ? 0 : pm > 1000 ? 1000 : (uint16_t)pm;
}

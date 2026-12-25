/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#include "adv_format.h"

static void put_le16(uint16_t v, uint8_t *p)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

// fF → 10 fF, gerundet und begrenzt. 0x8000 bleibt für "ungültig" reserviert.
static uint16_t cap_10ff(int32_t ff)
{
	int64_t v = ff >= 0 ? ((int64_t)ff + 5) / 10 : -((-(int64_t)ff + 5) / 10);

	if (v > INT16_MAX) {
		v = INT16_MAX;
	} else if (v < INT16_MIN + 1) {
		v = INT16_MIN + 1;
	}
	return (uint16_t)(int16_t)v;
}

void tank_adv_encode(const tank_adv_t *in, uint8_t out[TANK_ADV_LEN])
{
	const uint16_t inv = (uint16_t)TANK_ADV_CAP_INVALID;

	put_le16(TANK_ADV_COMPANY_ID, &out[0]);
	out[2] = TANK_ADV_VERSION;
	out[3] = in->tank_type;
	put_le16(in->level_permille, &out[4]);
	put_le16(in->caps_valid ? cap_10ff(in->caps.level_low_ff) : inv, &out[6]);
	put_le16(in->caps_valid ? cap_10ff(in->caps.rl_ff) : inv, &out[8]);
	put_le16(in->caps_valid ? cap_10ff(in->caps.level_high_ff) : inv, &out[10]);
	put_le16(in->bat_mv, &out[12]);
	out[14] = in->seq;
	out[15] = in->flags;
}

/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * adv_format.h – TankBee-Advertising-Format v1 (ohne Zephyr, am PC testbar)
 * Beschreibung: README, Abschnitt "Advertising-Format v1"
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "tank_level.h"

#define TANK_ADV_LEN               16       // Company-ID + 14 Byte Nutzdaten
#define TANK_ADV_COMPANY_ID        0xFFFF   // SIG: Test/interne Nutzung
#define TANK_ADV_VERSION           1
#define TANK_ADV_CAP_INVALID       INT16_MIN
#define TANK_ADV_BAT_INVALID       UINT16_MAX

#define TANK_ADV_FLAG_SENSOR_OK    0x01     // FDC1004 ok
#define TANK_ADV_FLAG_CHARGING     0x02
#define TANK_ADV_FLAG_CALIBRATED   0x04
#define TANK_ADV_FLAG_CONFIG_MODE  0x08     // USB angesteckt
#define TANK_ADV_FLAG_RANGE        0x10     // Messbereich überschritten

typedef struct {
	uint8_t     tank_type;       // 0 nicht eingestellt, 1 Frischwasser, 2 Grauwasser
	uint16_t    level_permille;  // oder TANK_LEVEL_INVALID
	bool        caps_valid;
	tank_caps_t caps;
	uint16_t    bat_mv;          // oder TANK_ADV_BAT_INVALID
	uint8_t     seq;
	uint8_t     flags;
} tank_adv_t;

void tank_adv_encode(const tank_adv_t *in, uint8_t out[TANK_ADV_LEN]);

/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/** ble_tank.h – Advertising v1 und GATT-Service der TankBee */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "adv_format.h"

/**
 * Befehle über GATT. Laufen im BT-Kontext: nur übernehmen und die Mess-Schleife
 * wecken, nicht messen und nicht ins Flash schreiben.
 */
typedef struct {
	void (*cal_empty)(void);
	void (*cal_reference)(uint16_t permille);
	void (*cal_set)(int32_t empty_ff, int32_t span_ff);   // span_ff = 0 → löschen
	void (*cal_get)(int32_t *empty_ff, int32_t *span_ff);
	void (*type_set)(uint8_t type);
	uint8_t (*type_get)(void);
} ble_tank_ops_t;

/** Bluetooth starten und Advertising-Set anlegen. */
int ble_tank_init(const ble_tank_ops_t *ops);

/** Konfigurationsmodus (USB): Dauersenden und Schreibbefehle erlauben, sonst Burst. */
void ble_tank_set_config_mode(bool on);

/** Neue Messwerte senden (Burst bzw. Dauersenden) und per GATT melden. seq setzt ble_tank. */
void ble_tank_publish(tank_adv_t *adv);

/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdint.h>
#include <zephyr/bluetooth/uuid.h>

/* TankBee nRF – Seeed XIAO nRF52840 Konfiguration. Pins: siehe app.overlay */

// ── FDC1004 ──────────────────────────────────────────────────────────────────
#define TANKBEE_AVG_SAMPLES            5     // Messungen pro Zyklus, gemittelt
// Messintervall: CONFIG_TANKBEE_MEASURE_INTERVAL_S (Kconfig, 300 s, debug.conf 60 s)

// ── Kalibrierung ─────────────────────────────────────────────────────────────
#define TANKBEE_CAL_REF_MIN_PERMILLE   100   // Referenzstand mind. 10 %, darunter zu ungenau

#define TANKBEE_SETTINGS_SUBTREE       "tankbee"
#define TANKBEE_SETTINGS_KEY_CAL       "cal"
#define TANKBEE_SETTINGS_KEY_TYPE      "type"

// ── BLE ──────────────────────────────────────────────────────────────────────
// Das Sensorboard soll später auf genau diesen Namen filtern
#define TANKBEE_BLE_DEVICE_NAME        "TankBee"

// Eigene 128-Bit-UUIDs: 0539f384 + n, Rest fest. n = 0 Service, n >= 1 Characteristics
#define TANKBEE_UUID(n) \
	BT_UUID_128_ENCODE(0x0539f384 + (n), 0x09fb, 0x4958, 0x9b65, 0xb97998c3be7b)
#define TANKBEE_UUID_SERVICE           TANKBEE_UUID(0)
#define TANKBEE_UUID_LEVEL             TANKBEE_UUID(1)  // uint16 Promille, Read/Notify
#define TANKBEE_UUID_CAPS              TANKBEE_UUID(2)  // 3 × int32 fF, Read/Notify
#define TANKBEE_UUID_BAT_MV            TANKBEE_UUID(3)  // uint16 mV, Read/Notify
#define TANKBEE_UUID_TYPE              TANKBEE_UUID(4)  // uint8 Tankart, Read/Write
#define TANKBEE_UUID_CAL_EMPTY         TANKBEE_UUID(5)  // uint8 0x01, Write
#define TANKBEE_UUID_CAL_REF           TANKBEE_UUID(6)  // uint16 Promille, Write
#define TANKBEE_UUID_CAL_VALUES        TANKBEE_UUID(7)  // int32 leer + int32 Spanne (fF), Read/Write

#define TANKBEE_BLE_ADV_INTERVAL_MS    1000
#define TANKBEE_ADV_BURST_COUNT        10

// ── Konfigurationsmodus (USB/VBUS vorhanden) ─────────────────────────────────
#define TANKBEE_USB_POLL_MS            2000U
#define TANKBEE_CONFIG_MEASURE_MS      5000U

// ── Status-LED (nur mit CONFIG_TANKBEE_STATUS_LED) ───────────────────────────
#define TANKBEE_LED_FLASH_MS           80
#define TANKBEE_LED_ADV_BLINK_MS       1000

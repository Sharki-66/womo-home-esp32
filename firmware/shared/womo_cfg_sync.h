/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file womo_cfg_sync.h
 * @brief Abgleich der Gerätezuordnung zwischen Display und Sensorboard.
 *
 * Das Display ist die einzige Quelle der Wahrheit für die Zuordnung
 * GasBee → Flasche A/B, TankBee → Frisch/Grau/Fäkal und Ruuvi → innen/außen. Das Sensorboard meldet im
 * Topic "cfg" eine Prüfsumme über die Zuordnung, die es tatsächlich nutzt.
 * Weicht sie von der Prüfsumme des Displays ab, sendet das Display
 * "gasbee_config", "ruuvi_config" und "tankbee_config" erneut (höchstens alle
 * WOMO_CFG_SYNC_RETRY_MS). Damit heilt sich jede Abweichung selbst –
 * Board-Tausch, Neu-Flashen, verlorenes Frame, NVS-Fehler.
 *
 * Die Prüfsumme wird über die geparsten MAC-Bytes gebildet, nicht über den
 * Text – Groß-/Kleinschreibung spielt so keine Rolle. Das Parsen entspricht
 * dem der BLE-Scanner im Sensorboard (sscanf "%x:%x:…", ungültig = Slot aus).
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "esp_rom_crc.h"

/** Slots in fester Reihenfolge – Teil des Protokolls, nicht umsortieren. */
typedef enum {
    WOMO_CFG_GASBEE_A = 0,
    WOMO_CFG_GASBEE_B,
    WOMO_CFG_RUUVI_INDOOR,
    WOMO_CFG_RUUVI_OUTDOOR,
    WOMO_CFG_TANKBEE_FRESH,
    WOMO_CFG_TANKBEE_GREY,
    WOMO_CFG_TANKBEE_BLACK,
    WOMO_CFG_SLOT_COUNT
} womo_cfg_slot_t;

/** Slots bis Firmware 1.1.7. Die TankBee-Slots zählen nur mit, wenn einer davon
 *  belegt ist – sonst wären alte und neue Firmware während eines Updates nie gleich. */
#define WOMO_CFG_BASE_SLOT_COUNT WOMO_CFG_TANKBEE_FRESH

typedef struct {
    bool    active;   /**< false = Slot nicht belegt (leer oder ungültig) */
    uint8_t mac[6];   /**< MSB-first, wie "F7:8A:BE:C9:83:CB" */
} womo_cfg_mac_t;

/** MAC-Text parsen wie die Scanner im Sensorboard. Leer/ungültig → inaktiv. */
static inline void womo_cfg_parse_mac(const char *s, womo_cfg_mac_t *out)
{
    memset(out, 0, sizeof(*out));
    if (!s || s[0] == '\0') return;
    unsigned int b[6];
    if (sscanf(s, "%x:%x:%x:%x:%x:%x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) == 6) {
        for (int i = 0; i < 6; i++) out->mac[i] = (uint8_t)b[i];
        out->active = true;
    }
}

/** CRC-32 über alle Slots, s. WOMO_CFG_BASE_SLOT_COUNT (je 1 Byte aktiv + 6 Byte MAC, inaktiv = Nullen). */
static inline uint32_t womo_cfg_crc(const womo_cfg_mac_t slots[WOMO_CFG_SLOT_COUNT])
{
    uint8_t buf[WOMO_CFG_SLOT_COUNT * 7];
    int used = WOMO_CFG_BASE_SLOT_COUNT;
    memset(buf, 0, sizeof(buf));
    for (int i = 0; i < WOMO_CFG_SLOT_COUNT; i++) {
        if (!slots[i].active) continue;
        if (i >= WOMO_CFG_BASE_SLOT_COUNT) used = WOMO_CFG_SLOT_COUNT;
        buf[i * 7] = 1;
        memcpy(&buf[i * 7 + 1], slots[i].mac, 6);
    }
    return esp_rom_crc32_le(0, buf, (uint32_t)used * 7);
}

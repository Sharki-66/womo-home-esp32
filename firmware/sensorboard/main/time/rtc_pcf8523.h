/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <time.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t pcf8523_app_start(void);
esp_err_t pcf8523_app_set_time(time_t utc_time);
esp_err_t pcf8523_app_get_time(time_t *utc_time);

/**
 * @brief Liest Batteriestatus aus PCF8523 Control_3 Register.
 *
 * BLF (Bit 2): Batteriespannung unter V_th(bat)low (typ. 2,5 V, NXP-Datenblatt 8.5.3) → Batterie fast leer.
 *              Kein Spannungswert, nur dieses Flag.
 * BSF (Bit 3): VDD-Ausfall hat stattgefunden → Chip hat auf Batterie umgeschaltet.
 *              Wird beim Start gelesen und gelöscht, der Startwert bleibt bis zum nächsten Reset gemerkt.
 *
 * @param[out] bat_low     true = Batterie schwach (BLF gesetzt)
 * @param[out] bat_switched true = seit letztem Reset mind. 1× auf Batterie gelaufen (BSF beim Start oder seitdem gesetzt)
 * @return ESP_OK bei Erfolg, ESP_ERR_INVALID_STATE wenn noch nicht initialisiert
 */
esp_err_t pcf8523_app_get_battery_status(bool *bat_low, bool *bat_switched);

#ifdef __cplusplus
}
#endif

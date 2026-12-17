/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "esp_err.h"
#include <stdbool.h>

/**
 * @brief Initialisiert den kapazitiven Touch (GPIO6 = TOUCH_PAD_NUM6).
 *        Liest Baseline, setzt Schwellwert, konfiguriert Sleep-Channel.
 */
esp_err_t deep_sleep_init(void);

/**
 * @brief Startet Debug-Task: gibt alle 500ms Rohwert/Baseline/Schwellwert aus.
 */
void deep_sleep_start_monitor(void);

/**
 * @brief Gibt zurück ob der letzte Boot durch Touch-Wakeup ausgelöst wurde.
 */
bool deep_sleep_wakeup_by_touch(void);

/**
 * Kaltstart = nach dem Start sofort in den Deep Sleep (wecken per Touch).
 * Nur nach Einschalten, Unterspannung und Deep-Sleep-Wakeup ohne Touch.
 * Software-Neustart (OTA), Absturz, Watchdog, Reset-Taste/USB laufen weiter,
 * damit ein Fehler nicht das ganze Cockpit samt Display abschaltet.
 */
bool deep_sleep_is_cold_boot(void);

/** Startgrund als Kurzcode für Log und cfg-Topic ("poweron", "sw", "panic", "wdt", "brownout", …). */
const char *deep_sleep_reset_reason_code(void);

/**
 * @brief Fährt das System in Deep Sleep (GPIO7 LOW, Touch-HW-Wakeup).
 * @note  Kehrt NICHT zurück.
 */
void deep_sleep_enter(void);

/**
 * @brief Deep Sleep direkt beim Cold Boot — ohne Komponenten-Shutdown.
 *        HX711/BNO055 noch nicht gestartet, kein 12V-Relais-Puls.
 * @note  Kehrt NICHT zurück.
 */
void deep_sleep_enter_cold(void);

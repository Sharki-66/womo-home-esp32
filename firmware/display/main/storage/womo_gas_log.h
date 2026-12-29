/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

/*
 * womo_gas_log.h – VORÜBERGEHEND (nur Entwicklung, seit 2026-12-29)
 *
 * Schreibt Gewichte und Gasstatus nach /sdcard/logs/gas.csv, um die Schwelle
 * SENSOR_GAS_ACTIVE_EPS_KG und die Leckerkennung (sensorboard/main/sensors/gas_usage.c)
 * an echten Daten festzulegen. Danach entfernen: WOMO_ENABLE_GAS_LOG in
 * display_config.h, dieses Modul, der Aufruf in main.c und der Eintrag in CMakeLists.txt.
 */

#ifdef __cplusplus
extern "C" {
#endif

/* Startet den Schreib-Task (wartet selbst auf die SD-Karte). */
void womo_gas_log_init(void);

#ifdef __cplusplus
}
#endif

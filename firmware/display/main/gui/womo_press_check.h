/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_press_check.h – Plausibilitätsprüfung zweier Luftdrucksensoren
 *
 * Mit zwei echten Drucksensoren (innen BME680/Ruuvi mit Druck, außen BME280 am
 * Kabel bzw. Ruuvi mit "press") lernt das Display den normalen Abstand beider
 * Werte (Versatz) und meldet, wenn der aktuelle Abstand mehr als
 * WOMO_PRESS_DEV_HPA davon abweicht – 10 min lang. Grund: Absolutgenauigkeit
 * laut Bosch-Datenblatt ±0,6 hPa (BME680) bzw. ±1,0 hPa (BME280), die relative
 * Genauigkeit ist viel besser. Solange noch nicht gelernt (WOMO_PRESS_LEARN_MIN),
 * gilt nur eine grobe Grenze (WOMO_PRESS_ABS_HPA) auf den Rohabstand.
 * Versatz im NVS (womo_press), nur aus dem LVGL-Task schreiben.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WOMO_PRESS_DEV_HPA      0.5f    /* erlaubte Abweichung vom gelernten Versatz */
#define WOMO_PRESS_ABS_HPA      2.0f    /* grobe Grenze, solange nicht gelernt */
#define WOMO_PRESS_LEARN_MIN    1440    /* 24 h Minutenwerte bis „gelernt“ */
#define WOMO_PRESS_TAU_MIN      360     /* Mittelungszeit des Versatzes (6 h) */
#define WOMO_PRESS_ALARM_MIN    10      /* so lange muss die Abweichung bestehen */

/* NVS lesen – Task mit internem Stack */
void womo_press_check_init(void);

/* Gelernten Versatz verwerfen (z. B. anderer Ruuvi-Tag zugeordnet) */
void womo_press_check_reset(void);

/* Jeden UI-Tick aufrufen (LVGL-Task). Gibt true zurück, solange eine Abweichung
 * gemeldet werden soll; reason bekommt dann z. B. „Druck 991.4/993.6“. */
bool womo_press_check_update(bool in_ok, float in_hpa, bool out_ok, float out_hpa,
                             char *reason, size_t reason_len);

#ifdef __cplusplus
}
#endif

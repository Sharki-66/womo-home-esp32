/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 * SPDX-License-Identifier: MIT
 *
 * Devicetree-Konstanten für den TI FDC1004 (ti,fdc1004)
 *
 * Werte = Bitfelder CHA [15:13] / CHB [12:10] der Register CONF_MEAS1..4
 * (0x08..0x0B), Datenblatt SNOSCY5C, Tabelle 6-4.
 */

#ifndef ZEPHYR_INCLUDE_DT_BINDINGS_SENSOR_FDC1004_H_
#define ZEPHYR_INCLUDE_DT_BINDINGS_SENSOR_FDC1004_H_

/* Eingänge (für meas-cha und meas-chb) */
#define FDC1004_CIN1 0
#define FDC1004_CIN2 1
#define FDC1004_CIN3 2
#define FDC1004_CIN4 3

/* Nur meas-chb: Single-Ended-Messung gegen GND */
#define FDC1004_CHB_CAPDAC   4 /* mit CAPDAC (meas-capdac wirkt, SHLD2 offen) */
#define FDC1004_CHB_DISABLED 7 /* ohne CAPDAC (SHLD1 und SHLD2 intern verbunden) */

#endif /* ZEPHYR_INCLUDE_DT_BINDINGS_SENSOR_FDC1004_H_ */

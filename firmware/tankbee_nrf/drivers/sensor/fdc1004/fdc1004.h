/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 * SPDX-License-Identifier: MIT
 *
 * FDC1004 – Registerkarte und interne Datenstrukturen
 * Quelle: TI-Datenblatt SNOSCY5C (Rev. C, Oktober 2024), Kapitel 6.5/6.6
 */

#ifndef FDC1004_PRIV_H_
#define FDC1004_PRIV_H_

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/kernel.h>

/* Register (Pointer-Werte), Tabelle 6-1 */
#define FDC1004_REG_MEAS_MSB(m)  (0x00 + 2 * (m)) /* m = 0..3 */
#define FDC1004_REG_MEAS_LSB(m)  (0x01 + 2 * (m))
#define FDC1004_REG_CONF_MEAS(m) (0x08 + (m))
#define FDC1004_REG_FDC_CONF     0x0C
#define FDC1004_REG_OFFSET_CAL(n) (0x0D + (n)) /* n = 0..3 für CIN1..4 */
#define FDC1004_REG_GAIN_CAL(n)  (0x11 + (n))
#define FDC1004_REG_MANUFACTURER_ID 0xFE
#define FDC1004_REG_DEVICE_ID    0xFF

#define FDC1004_MANUFACTURER_ID 0x5449 /* "TI" */
#define FDC1004_DEVICE_ID       0x1004

/* CONF_MEASn (0x08..0x0B), Tabelle 6-4 */
#define FDC1004_CONF_CHA_SHIFT    13
#define FDC1004_CONF_CHB_SHIFT    10
#define FDC1004_CONF_CAPDAC_SHIFT 5
#define FDC1004_CAPDAC_MAX        31
/* CAPDAC-Schritt 3,125 pF in µpF */
#define FDC1004_CAPDAC_STEP_UPF   3125000LL

/* CHB-Werte für Single-Ended (siehe dt-bindings/sensor/fdc1004.h) */
#define FDC1004_CHB_IS_CAPDAC   4
#define FDC1004_CHB_IS_DISABLED 7

/* FDC_CONF (0x0C), Tabelle 6-5 */
#define FDC1004_FDC_CONF_RST        BIT(15)
#define FDC1004_FDC_CONF_RATE_SHIFT 10
#define FDC1004_FDC_CONF_REPEAT     BIT(8)
#define FDC1004_FDC_CONF_MEAS(m)    BIT(7 - (m)) /* MEAS_1 = Bit 7 */
#define FDC1004_FDC_CONF_DONE(m)    BIT(3 - (m)) /* DONE_1 = Bit 3 */

#define FDC1004_RATE_100 1 /* b01 */
#define FDC1004_RATE_200 2 /* b10 */
#define FDC1004_RATE_400 3 /* b11 */

/* Umrechnung: pF = Messwert[23:0] / 2^19 (+ CAPDAC-Offset), Gleichung 1 */
#define FDC1004_RAW_SHIFT 19

#define FDC1004_MAX_MEAS 4

struct fdc1004_config {
	struct i2c_dt_spec i2c;
	struct gpio_dt_spec power_gpio; /* port == NULL: kein Lastschalter */
	uint16_t power_on_delay_ms;
	uint16_t rate_sps;
	uint8_t num_meas;
	uint8_t cha[FDC1004_MAX_MEAS];
	uint8_t chb[FDC1004_MAX_MEAS];
	uint8_t capdac[FDC1004_MAX_MEAS];
};

struct fdc1004_data {
	struct k_mutex lock;
	int32_t raw[FDC1004_MAX_MEAS];        /* 24 Bit mit Vorzeichen */
	uint8_t raw_capdac[FDC1004_MAX_MEAS]; /* CAPDAC zum Zeitpunkt der Messung */
	uint8_t capdac[FDC1004_MAX_MEAS];     /* aktueller CAPDAC (Attribut) */
	uint8_t valid;                         /* Bitmaske gültiger Messungen */
	uint16_t rate_sps;
	bool powered;                          /* nur mit Lastschalter relevant */
};

#endif /* FDC1004_PRIV_H_ */

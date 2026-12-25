/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * tank_sensor.c – FDC1004 über den Zephyr-Treiber (drivers/sensor/fdc1004)
 *
 * Der Treiber schaltet den Lastschalter für jeden sample_fetch ein und danach
 * in jedem Fall wieder aus. Messkonfiguration: app.overlay.
 *
 * Gemessen wird einzeln gegen GND. Vor der Mittelung wird die CAPDAC-Stufe je
 * Kanal nachgestellt. Sie bleibt bis zur nächsten Messung stehen.
 */

#include "tank_sensor.h"
#include "tankbee_config.h"

#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/sensor/fdc1004.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(tank_sensor, LOG_LEVEL_INF);

static const struct device *const s_fdc = DEVICE_DT_GET(DT_NODELABEL(fdc1004));

#define CH_COUNT 3   // MEAS1 LEVEL unten, MEAS2 RL, MEAS3 LEVEL oben

// Höchstens so viele Schritte braucht ein Kanal von einem Ende des CAPDAC zum anderen
#define DAC_SEARCH_MAX (TANK_CAPDAC_MAX / TANK_CAPDAC_STEP + 1)

static uint8_t s_dac[CH_COUNT];

/* Einmal alle Kanäle messen */
static int fetch_raw(int32_t raw[CH_COUNT])
{
	int err = sensor_sample_fetch(s_fdc);

	for (int c = 0; c < CH_COUNT && !err; c++) {
		err = fdc1004_get_raw(s_fdc, SENSOR_CHAN_FDC1004_MEAS1 + c, &raw[c]);
	}
	return err;
}

/* CAPDAC je Kanal nachstellen, bis alle Rohwerte im Bereich liegen oder die Stufe am Ende ist */
static int adjust_capdac(void)
{
	for (int i = 0; i <= DAC_SEARCH_MAX; i++) {
		int32_t raw[CH_COUNT];
		bool changed = false;
		int err = fetch_raw(raw);

		for (int c = 0; c < CH_COUNT && !err; c++) {
			uint8_t next = tank_capdac_next(s_dac[c], raw[c]);

			if (next == s_dac[c]) {
				continue;
			}
			struct sensor_value v = {.val1 = next};

			err = sensor_attr_set(s_fdc, SENSOR_CHAN_FDC1004_MEAS1 + c,
					      SENSOR_ATTR_FDC1004_CAPDAC, &v);
			if (!err) {
				s_dac[c] = next;
				changed = true;
			}
		}
		if (err || !changed) {
			return err;
		}
	}
	return 0;
}

int tank_sensor_measure(tank_sample_t *out)
{
	int64_t sum[CH_COUNT] = {0};
	int32_t min[CH_COUNT] = {INT32_MAX, INT32_MAX, INT32_MAX};
	int32_t max[CH_COUNT] = {INT32_MIN, INT32_MIN, INT32_MIN};
	bool    range[CH_COUNT] = {false};

	if (!device_is_ready(s_fdc)) {
		LOG_ERR("FDC1004-Treiber nicht bereit");
		return -ENODEV;
	}

	int err = adjust_capdac();

	if (err) {
		LOG_ERR("FDC1004 Bereichssuche fehlgeschlagen err=%d", err);
		return err;
	}

	for (int i = 0; i < TANKBEE_AVG_SAMPLES; i++) {
		int32_t raw[CH_COUNT];

		err = fetch_raw(raw);
		if (err) {
			// Ein Fehler verwirft den ganzen Zyklus, damit kein halber Mittelwert entsteht
			LOG_ERR("FDC1004 Messung %d fehlgeschlagen err=%d", i + 1, err);
			return err;
		}
		for (int c = 0; c < CH_COUNT; c++) {
			sum[c] += raw[c];
			min[c] = MIN(min[c], raw[c]);
			max[c] = MAX(max[c], raw[c]);
			range[c] |= tank_raw_out_of_range(raw[c]);
		}
	}

	int32_t ff[CH_COUNT];

	for (int c = 0; c < CH_COUNT; c++) {
		ff[c] = tank_raw_to_ff((int32_t)(sum[c] / TANKBEE_AVG_SAMPLES)) +
			tank_capdac_to_ff(s_dac[c]);
	}
	out->caps.level_low_ff  = ff[0];
	out->caps.rl_ff         = ff[1];
	out->caps.level_high_ff = ff[2];
	out->level_range        = range[0] || range[2];
	out->rl_range           = range[1];

	LOG_INF("LEVEL unten=%d fF (±%d, DAC %d)  RL=%d fF (±%d, DAC %d)  LEVEL oben=%d fF (±%d, DAC %d)",
		ff[0], tank_raw_to_ff((max[0] - min[0]) / 2), s_dac[0],
		ff[1], tank_raw_to_ff((max[1] - min[1]) / 2), s_dac[1],
		ff[2], tank_raw_to_ff((max[2] - min[2]) / 2), s_dac[2]);
	if (out->level_range || out->rl_range) {
		LOG_WRN("Messbereich überschritten");
	}
	return 0;
}

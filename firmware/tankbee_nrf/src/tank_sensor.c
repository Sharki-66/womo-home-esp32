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

	for (int i = 0; i < TANKBEE_AVG_SAMPLES; i++) {
		int err = sensor_sample_fetch(s_fdc);

		for (int c = 0; c < CH_COUNT && !err; c++) {
			int32_t raw;

			err = fdc1004_get_raw(s_fdc, SENSOR_CHAN_FDC1004_MEAS1 + c, &raw);
			if (!err) {
				sum[c] += raw;
				min[c] = MIN(min[c], raw);
				max[c] = MAX(max[c], raw);
				range[c] |= tank_raw_out_of_range(raw);
			}
		}
		if (err) {
			// Ein Fehler verwirft den ganzen Zyklus, damit kein halber Mittelwert entsteht
			LOG_ERR("FDC1004 Messung %d fehlgeschlagen err=%d", i + 1, err);
			return err;
		}
	}

	int32_t ff[CH_COUNT];

	for (int c = 0; c < CH_COUNT; c++) {
		ff[c] = tank_raw_to_ff((int32_t)(sum[c] / TANKBEE_AVG_SAMPLES));
	}
	out->caps.level_low_ff  = ff[0];
	out->caps.rl_ff         = ff[1];
	out->caps.level_high_ff = ff[2];
	out->level_range        = range[0] || range[2];
	out->rl_range           = range[1];

	LOG_INF("LEVEL unten=%d fF (±%d)  RL=%d fF (±%d)  LEVEL oben=%d fF (±%d)",
		ff[0], tank_raw_to_ff((max[0] - min[0]) / 2),
		ff[1], tank_raw_to_ff((max[1] - min[1]) / 2),
		ff[2], tank_raw_to_ff((max[2] - min[2]) / 2));
	if (out->level_range || out->rl_range) {
		LOG_WRN("Messbereich ±15 pF überschritten");
	}
	return 0;
}

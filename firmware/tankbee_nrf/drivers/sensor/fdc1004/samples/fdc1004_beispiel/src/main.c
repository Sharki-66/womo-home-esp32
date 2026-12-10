/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 * SPDX-License-Identifier: MIT
 *
 * FDC1004-Beispiel: alle Messungen im Sekundentakt lesen und ausgeben.
 * Keine TankBee-Anwendung, nur Vorlage und Build-Test für den Treiber.
 */

#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/sensor/fdc1004.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(fdc1004_beispiel, LOG_LEVEL_INF);

static const struct device *const s_cdc = DEVICE_DT_GET(DT_ALIAS(tank_cdc));

int main(void)
{
	static const char *const names[] = {"LEVEL", "RL", "RE"};

	if (!device_is_ready(s_cdc)) {
		LOG_ERR("FDC1004 nicht bereit");
		return 0;
	}

	for (;;) {
		int rc = sensor_sample_fetch(s_cdc);

		if (rc < 0) {
			LOG_WRN("Messung fehlgeschlagen (%d)", rc);
		} else {
			for (int i = 0; i < ARRAY_SIZE(names); i++) {
				enum sensor_channel ch =
					(enum sensor_channel)(SENSOR_CHAN_FDC1004_MEAS1 + i);
				struct sensor_value v;
				int32_t raw = 0;

				if (sensor_channel_get(s_cdc, ch, &v) == 0 &&
				    fdc1004_get_raw(s_cdc, ch, &raw) == 0) {
					/* Ausgabe in fF (1 pF = 1000 fF), passt in int32 */
					int32_t ff = (int32_t)(sensor_value_to_micro(&v) / 1000);

					LOG_INF("%-5s %d fF (roh %d)", names[i], ff, raw);
				}
			}
		}
		k_sleep(K_SECONDS(1));
	}
	return 0;
}

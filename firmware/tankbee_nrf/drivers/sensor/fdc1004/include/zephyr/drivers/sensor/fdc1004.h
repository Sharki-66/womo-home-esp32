/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 * SPDX-License-Identifier: MIT
 *
 * Öffentliche Schnittstelle des FDC1004-Treibers (private Sensor-Kanäle
 * und -Attribute). Out-of-tree-Modul, nicht Teil von Zephyr.
 */

#ifndef ZEPHYR_INCLUDE_DRIVERS_SENSOR_FDC1004_H_
#define ZEPHYR_INCLUDE_DRIVERS_SENSOR_FDC1004_H_

#include <stdint.h>
#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Private Kanäle: Ergebnis der Messungen MEAS1..MEAS4 in pF.
 *
 * Welche Eingänge eine Messung erfasst, legt der Devicetree fest
 * (meas-cha/meas-chb). In der Standardkonfiguration (nur meas-cha =
 * CIN1..CIN4, Single-Ended) entspricht MEASn dem Eingang CINn.
 * Bei Single-Ended mit CAPDAC ist der CAPDAC-Offset im Wert enthalten.
 */
enum sensor_channel_fdc1004 {
	SENSOR_CHAN_FDC1004_MEAS1 = SENSOR_CHAN_PRIV_START,
	SENSOR_CHAN_FDC1004_MEAS2,
	SENSOR_CHAN_FDC1004_MEAS3,
	SENSOR_CHAN_FDC1004_MEAS4,
};

/**
 * Private Attribute.
 *
 * SENSOR_ATTR_FDC1004_CAPDAC: CAPDAC-Wert 0..31 (val1) für den Kanal
 * SENSOR_CHAN_FDC1004_MEASn. Nur für Messungen mit meas-chb =
 * FDC1004_CHB_CAPDAC, sonst -ENOTSUP. Wirkt ab dem nächsten sample_fetch.
 *
 * Zusätzlich unterstützt: SENSOR_ATTR_SAMPLING_FREQUENCY mit
 * SENSOR_CHAN_ALL, val1 = 100, 200 oder 400 (S/s).
 */
enum sensor_attribute_fdc1004 {
	SENSOR_ATTR_FDC1004_CAPDAC = SENSOR_ATTR_PRIV_START,
};

/**
 * @brief Rohwert der letzten Messung lesen.
 *
 * 24-Bit-Ergebnis mit Vorzeichen (MSB-Register [15:0] und LSB-Register
 * [15:8]), ohne CAPDAC-Offset. pF = raw / 2^19 (+ CAPDAC x 3,125 pF).
 * Nützlich, um eine Übersteuerung zu erkennen (Wert nahe +-2^23).
 *
 * @param dev  FDC1004-Gerät
 * @param chan SENSOR_CHAN_FDC1004_MEAS1..4
 * @param raw  Ergebnis
 * @retval 0 ok, -ENOTSUP falscher Kanal, -ENODATA keine gültige Messung
 */
int fdc1004_get_raw(const struct device *dev, enum sensor_channel chan, int32_t *raw);

#ifdef __cplusplus
}
#endif

#endif /* ZEPHYR_INCLUDE_DRIVERS_SENSOR_FDC1004_H_ */

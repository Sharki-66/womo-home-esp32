/*
 * SPDX-FileCopyrightText: 2026 Hajo Harms
 * SPDX-License-Identifier: MIT
 *
 * Zephyr-Sensortreiber für den TI FDC1004 (4-Kanal-Kapazitäts-Digital-Wandler)
 *
 * Grundlage: Datenblatt SNOSCY5C (Rev. C, Oktober 2024)
 *   https://www.ti.com/lit/ds/symlink/fdc1004.pdf
 *
 * Ablauf einer Messung (Kapitel 6.5.3 "Device Usage"):
 *   1. CONF_MEASn schreiben (CHA, CHB, CAPDAC)
 *   2. Messung in FDC_CONF auslösen (Single-Shot: REPEAT = 0, ein MEAS_x-Bit)
 *   3. Auf DONE_x warten
 *   4. MSB-Register, danach LSB-Register lesen
 * Im Single-Shot-Betrieb lässt sich immer nur eine Messung gleichzeitig
 * auslösen, deshalb laufen mehrere Messungen nacheinander.
 *
 * Stromsparen: Der FDC1004 hat keinen Abschaltmodus (Standby typ. 29 µA,
 * max. 70 µA). Mit der Devicetree-Eigenschaft power-gpios schaltet der
 * Treiber einen Lastschalter in der VDD-Leitung nur für die Dauer von
 * sample_fetch ein. Da die Register ohne Versorgung ihren Inhalt verlieren,
 * wird der Chip nach jedem Einschalten neu konfiguriert.
 */

#define DT_DRV_COMPAT ti_fdc1004

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/sensor/fdc1004.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/pm/device.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>

#include "fdc1004.h"

LOG_MODULE_REGISTER(FDC1004, CONFIG_SENSOR_LOG_LEVEL);

/* ── I2C-Zugriff ─────────────────────────────────────────────────────────── */

/* 16-Bit-Register schreiben: Pointer, MSB, LSB (Bild 6-4) */
static int fdc1004_reg_write(const struct device *dev, uint8_t reg, uint16_t val)
{
	const struct fdc1004_config *cfg = dev->config;
	uint8_t buf[3] = {reg, (uint8_t)(val >> 8), (uint8_t)(val & 0xFF)};

	return i2c_write_dt(&cfg->i2c, buf, sizeof(buf));
}

/* 16-Bit-Register lesen: Pointer schreiben, dann 2 Byte lesen, MSB zuerst (Bild 6-5) */
static int fdc1004_reg_read(const struct device *dev, uint8_t reg, uint16_t *val)
{
	const struct fdc1004_config *cfg = dev->config;
	uint8_t buf[2];
	int rc;

	rc = i2c_write_read_dt(&cfg->i2c, &reg, 1, buf, sizeof(buf));
	if (rc < 0) {
		return rc;
	}
	*val = sys_get_be16(buf);
	return 0;
}

/* ── Versorgung über Lastschalter ────────────────────────────────────────── */

static bool fdc1004_has_power_switch(const struct device *dev)
{
	const struct fdc1004_config *cfg = dev->config;

	return cfg->power_gpio.port != NULL;
}

static void fdc1004_power_off(const struct device *dev)
{
	const struct fdc1004_config *cfg = dev->config;
	struct fdc1004_data *data = dev->data;

	if (!fdc1004_has_power_switch(dev)) {
		return;
	}
	if (gpio_pin_set_dt(&cfg->power_gpio, 0) < 0) {
		LOG_ERR("Lastschalter lässt sich nicht ausschalten");
	}
	data->powered = false;
}

/* Prüft Manufacturer- und Device-ID. -ENODEV bei falscher ID. */
static int fdc1004_check_id(const struct device *dev)
{
	uint16_t man, devid;
	int rc;

	rc = fdc1004_reg_read(dev, FDC1004_REG_MANUFACTURER_ID, &man);
	if (rc < 0) {
		return rc;
	}
	rc = fdc1004_reg_read(dev, FDC1004_REG_DEVICE_ID, &devid);
	if (rc < 0) {
		return rc;
	}
	if (man != FDC1004_MANUFACTURER_ID || devid != FDC1004_DEVICE_ID) {
		LOG_ERR("Falsche ID: Hersteller 0x%04x, Gerät 0x%04x", man, devid);
		return -ENODEV;
	}
	return 0;
}

/*
 * Versorgung einschalten und warten, bis der Chip antwortet.
 * Das Datenblatt nennt keine Anlaufzeit. Deshalb: feste Wartezeit
 * (power-on-delay-ms, deckt den Lastschalter ab), danach die ID abfragen,
 * bis der Chip antwortet oder CONFIG_FDC1004_POWER_UP_TIMEOUT_MS abläuft.
 */
static int fdc1004_power_on(const struct device *dev)
{
	const struct fdc1004_config *cfg = dev->config;
	struct fdc1004_data *data = dev->data;
	int64_t deadline;
	int rc;

	if (!fdc1004_has_power_switch(dev)) {
		return 0;
	}

	rc = gpio_pin_set_dt(&cfg->power_gpio, 1);
	if (rc < 0) {
		LOG_ERR("Lastschalter lässt sich nicht einschalten (%d)", rc);
		return rc;
	}
	data->powered = true;
	k_msleep(cfg->power_on_delay_ms);

	deadline = k_uptime_get() + CONFIG_FDC1004_POWER_UP_TIMEOUT_MS;
	do {
		rc = fdc1004_check_id(dev);
		if (rc != -EIO) {
			/* 0 = ok, -ENODEV = anderer Chip: nicht weiter warten */
			break;
		}
		k_msleep(1);
	} while (k_uptime_get() < deadline);

	if (rc < 0) {
		LOG_ERR("FDC1004 antwortet nach dem Einschalten nicht (%d)", rc);
		fdc1004_power_off(dev);
	}
	return rc;
}

/* ── Konfiguration und Messung ───────────────────────────────────────────── */

static bool fdc1004_is_single_ended(uint8_t chb)
{
	return chb == FDC1004_CHB_IS_CAPDAC || chb == FDC1004_CHB_IS_DISABLED;
}

static uint16_t fdc1004_conf_meas_val(const struct device *dev, uint8_t m)
{
	const struct fdc1004_config *cfg = dev->config;
	struct fdc1004_data *data = dev->data;
	uint16_t capdac = 0;

	/* CAPDAC nur bei CHB = CAPDAC. Bei Differenzmessung wirkt er laut
	 * Datenblatt nicht, bei CHB = DISABLED ist die Wirkung nicht klar
	 * beschrieben – deshalb dort 0. */
	if (cfg->chb[m] == FDC1004_CHB_IS_CAPDAC) {
		capdac = data->capdac[m];
	}

	return ((uint16_t)cfg->cha[m] << FDC1004_CONF_CHA_SHIFT) |
	       ((uint16_t)cfg->chb[m] << FDC1004_CONF_CHB_SHIFT) |
	       (capdac << FDC1004_CONF_CAPDAC_SHIFT);
}

static uint16_t fdc1004_rate_bits(uint16_t rate_sps)
{
	switch (rate_sps) {
	case 400:
		return FDC1004_RATE_400;
	case 200:
		return FDC1004_RATE_200;
	default:
		return FDC1004_RATE_100;
	}
}

/* Alle Messkonfigurationen schreiben (nach jedem Einschalten nötig) */
static int fdc1004_write_config(const struct device *dev)
{
	const struct fdc1004_config *cfg = dev->config;
	int rc;

	/* Eine evtl. laufende Dauermessung (REPEAT) beenden */
	rc = fdc1004_reg_write(dev, FDC1004_REG_FDC_CONF, 0);
	if (rc < 0) {
		return rc;
	}

	for (uint8_t m = 0; m < cfg->num_meas; m++) {
		rc = fdc1004_reg_write(dev, FDC1004_REG_CONF_MEAS(m),
				       fdc1004_conf_meas_val(dev, m));
		if (rc < 0) {
			return rc;
		}
	}
	return 0;
}

/* Eine Messung auslösen, auf DONE warten und das Ergebnis lesen */
static int fdc1004_measure_one(const struct device *dev, uint8_t m)
{
	struct fdc1004_data *data = dev->data;
	uint16_t conf, msb, lsb;
	int64_t deadline;
	int rc;

	/* Single-Shot: REPEAT = 0, genau ein MEAS_x-Bit. Hinweis: Das Beispiel
	 * im Datenblatt (Kapitel 6.5.3.2, "0x0540") hat zusätzlich Bit 8
	 * (REPEAT) gesetzt, im Widerspruch zum Text. Hier gilt der Text. */
	conf = (fdc1004_rate_bits(data->rate_sps) << FDC1004_FDC_CONF_RATE_SHIFT) |
	       FDC1004_FDC_CONF_MEAS(m);
	rc = fdc1004_reg_write(dev, FDC1004_REG_FDC_CONF, conf);
	if (rc < 0) {
		return rc;
	}

	/* Rechnerische Wandlungszeit = 1 / Messrate, danach DONE abfragen */
	k_msleep(DIV_ROUND_UP(1000, data->rate_sps));

	deadline = k_uptime_get() + CONFIG_FDC1004_MEAS_TIMEOUT_MS;
	for (;;) {
		rc = fdc1004_reg_read(dev, FDC1004_REG_FDC_CONF, &conf);
		if (rc < 0) {
			return rc;
		}
		if (conf & FDC1004_FDC_CONF_DONE(m)) {
			break;
		}
		if (k_uptime_get() >= deadline) {
			LOG_ERR("MEAS%u: kein DONE (FDC_CONF 0x%04x)", m + 1, conf);
			return -ETIMEDOUT;
		}
		k_msleep(1);
	}

	/* Erst MSB (niedrigere Adresse), dann LSB lesen (Kapitel 6.5.3.4) */
	rc = fdc1004_reg_read(dev, FDC1004_REG_MEAS_MSB(m), &msb);
	if (rc < 0) {
		return rc;
	}
	rc = fdc1004_reg_read(dev, FDC1004_REG_MEAS_LSB(m), &lsb);
	if (rc < 0) {
		return rc;
	}

	/* 24 Bit: MSB[15:0] + LSB[15:8], Vorzeichen erweitern */
	uint32_t u24 = ((uint32_t)msb << 8) | (lsb >> 8);

	data->raw[m] = sign_extend(u24, 23);
	data->raw_capdac[m] = data->capdac[m];
	data->valid |= BIT(m);
	return 0;
}

/* Kanal → Messindex 0..3, -1 bei unbekanntem Kanal */
static int fdc1004_chan_to_meas(const struct device *dev, enum sensor_channel chan)
{
	const struct fdc1004_config *cfg = dev->config;
	int m = (int)chan - (int)SENSOR_CHAN_FDC1004_MEAS1;

	if (m < 0 || m >= cfg->num_meas) {
		return -1;
	}
	return m;
}

/* ── Sensor-API ──────────────────────────────────────────────────────────── */

static int fdc1004_sample_fetch(const struct device *dev, enum sensor_channel chan)
{
	const struct fdc1004_config *cfg = dev->config;
	struct fdc1004_data *data = dev->data;
	uint8_t first, last;
	int rc;

	if (chan == SENSOR_CHAN_ALL) {
		first = 0;
		last = cfg->num_meas - 1;
	} else {
		int m = fdc1004_chan_to_meas(dev, chan);

		if (m < 0) {
			return -ENOTSUP;
		}
		first = last = (uint8_t)m;
	}

#ifdef CONFIG_PM_DEVICE
	enum pm_device_state state;

	(void)pm_device_state_get(dev, &state);
	if (state != PM_DEVICE_STATE_ACTIVE) {
		return -EIO;
	}
#endif

	k_mutex_lock(&data->lock, K_FOREVER);

	for (uint8_t m = first; m <= last; m++) {
		data->valid &= ~BIT(m);
	}

	rc = fdc1004_power_on(dev);
	if (rc < 0) {
		goto out;
	}

	rc = fdc1004_write_config(dev);
	if (rc < 0) {
		LOG_ERR("Konfiguration fehlgeschlagen (%d)", rc);
		goto out;
	}

	for (uint8_t m = first; m <= last; m++) {
		rc = fdc1004_measure_one(dev, m);
		if (rc < 0) {
			LOG_ERR("MEAS%u fehlgeschlagen (%d)", m + 1, rc);
			break;
		}
	}

out:
	/* Mit Lastschalter immer ausschalten, auch nach einem Fehler */
	fdc1004_power_off(dev);
	k_mutex_unlock(&data->lock);
	return rc;
}

/* Rohwert + CAPDAC in µpF (1e-6 pF) */
static int64_t fdc1004_raw_to_upf(int32_t raw, uint8_t capdac, bool add_capdac)
{
	/* pF = raw / 2^19 → µpF = raw * 10^6 / 2^19, kaufmännisch gerundet */
	int64_t num = (int64_t)raw * 1000000LL;
	int64_t half = 1LL << (FDC1004_RAW_SHIFT - 1);
	int64_t upf = (num >= 0) ? (num + half) >> FDC1004_RAW_SHIFT
				 : -((-num + half) >> FDC1004_RAW_SHIFT);

	if (add_capdac) {
		upf += (int64_t)capdac * FDC1004_CAPDAC_STEP_UPF;
	}
	return upf;
}

static int fdc1004_channel_get(const struct device *dev, enum sensor_channel chan,
			       struct sensor_value *val)
{
	const struct fdc1004_config *cfg = dev->config;
	struct fdc1004_data *data = dev->data;
	int m = fdc1004_chan_to_meas(dev, chan);
	int rc = 0;

	if (m < 0) {
		return -ENOTSUP;
	}

	k_mutex_lock(&data->lock, K_FOREVER);
	if (!(data->valid & BIT(m))) {
		rc = -ENODATA;
	} else {
		bool add_capdac = cfg->chb[m] == FDC1004_CHB_IS_CAPDAC;

		rc = sensor_value_from_micro(
			val, fdc1004_raw_to_upf(data->raw[m], data->raw_capdac[m], add_capdac));
	}
	k_mutex_unlock(&data->lock);
	return rc;
}

int fdc1004_get_raw(const struct device *dev, enum sensor_channel chan, int32_t *raw)
{
	struct fdc1004_data *data = dev->data;
	int m = fdc1004_chan_to_meas(dev, chan);
	int rc = 0;

	if (m < 0) {
		return -ENOTSUP;
	}

	k_mutex_lock(&data->lock, K_FOREVER);
	if (!(data->valid & BIT(m))) {
		rc = -ENODATA;
	} else {
		*raw = data->raw[m];
	}
	k_mutex_unlock(&data->lock);
	return rc;
}

static int fdc1004_attr_set(const struct device *dev, enum sensor_channel chan,
			    enum sensor_attribute attr, const struct sensor_value *val)
{
	const struct fdc1004_config *cfg = dev->config;
	struct fdc1004_data *data = dev->data;
	int rc = 0;

	if (attr == SENSOR_ATTR_SAMPLING_FREQUENCY) {
		if (chan != SENSOR_CHAN_ALL) {
			return -ENOTSUP;
		}
		if (val->val1 != 100 && val->val1 != 200 && val->val1 != 400) {
			return -EINVAL;
		}
		k_mutex_lock(&data->lock, K_FOREVER);
		data->rate_sps = (uint16_t)val->val1;
		k_mutex_unlock(&data->lock);
		return 0;
	}

	if ((int)attr == SENSOR_ATTR_FDC1004_CAPDAC) {
		int m = fdc1004_chan_to_meas(dev, chan);

		if (m < 0 || cfg->chb[m] != FDC1004_CHB_IS_CAPDAC) {
			return -ENOTSUP;
		}
		if (val->val1 < 0 || val->val1 > FDC1004_CAPDAC_MAX) {
			return -EINVAL;
		}
		k_mutex_lock(&data->lock, K_FOREVER);
		data->capdac[m] = (uint8_t)val->val1;
		/* Ohne Lastschalter ist der Chip dauerhaft versorgt: sofort schreiben.
		 * Mit Lastschalter schreibt sample_fetch die Konfiguration ohnehin. */
		if (!fdc1004_has_power_switch(dev)) {
			rc = fdc1004_reg_write(dev, FDC1004_REG_CONF_MEAS(m),
					       fdc1004_conf_meas_val(dev, m));
		}
		k_mutex_unlock(&data->lock);
		return rc;
	}

	return -ENOTSUP;
}

static int fdc1004_attr_get(const struct device *dev, enum sensor_channel chan,
			    enum sensor_attribute attr, struct sensor_value *val)
{
	const struct fdc1004_config *cfg = dev->config;
	struct fdc1004_data *data = dev->data;

	if (attr == SENSOR_ATTR_SAMPLING_FREQUENCY && chan == SENSOR_CHAN_ALL) {
		val->val1 = data->rate_sps;
		val->val2 = 0;
		return 0;
	}

	if ((int)attr == SENSOR_ATTR_FDC1004_CAPDAC) {
		int m = fdc1004_chan_to_meas(dev, chan);

		if (m < 0 || cfg->chb[m] != FDC1004_CHB_IS_CAPDAC) {
			return -ENOTSUP;
		}
		val->val1 = data->capdac[m];
		val->val2 = 0;
		return 0;
	}

	return -ENOTSUP;
}

static DEVICE_API(sensor, fdc1004_api) = {
	.sample_fetch = fdc1004_sample_fetch,
	.channel_get = fdc1004_channel_get,
	.attr_set = fdc1004_attr_set,
	.attr_get = fdc1004_attr_get,
};

/* ── Initialisierung und Power-Management ────────────────────────────────── */

/* Devicetree-Konfiguration prüfen (Fußnoten zu Tabelle 6-4) */
static int fdc1004_check_dt_config(const struct device *dev)
{
	const struct fdc1004_config *cfg = dev->config;

	if (cfg->num_meas < 1 || cfg->num_meas > FDC1004_MAX_MEAS) {
		LOG_ERR("meas-cha: 1 bis 4 Einträge erlaubt");
		return -EINVAL;
	}

	for (uint8_t m = 0; m < cfg->num_meas; m++) {
		uint8_t cha = cfg->cha[m];
		uint8_t chb = cfg->chb[m];

		if (cha > 3) {
			LOG_ERR("MEAS%u: ungültiger CHA %u", m + 1, cha);
			return -EINVAL;
		}
		if (fdc1004_is_single_ended(chb)) {
			if (cfg->capdac[m] > FDC1004_CAPDAC_MAX) {
				LOG_ERR("MEAS%u: CAPDAC %u > 31", m + 1, cfg->capdac[m]);
				return -EINVAL;
			}
			continue;
		}
		/* Differenzmessung: CHB muss ein Eingang sein und CHA < CHB */
		if (chb > 3 || chb <= cha) {
			LOG_ERR("MEAS%u: ungültige Differenz CIN%u - CHB %u", m + 1, cha + 1, chb);
			return -EINVAL;
		}
	}
	return 0;
}

static int fdc1004_pm_action(const struct device *dev, enum pm_device_action action)
{
	switch (action) {
	case PM_DEVICE_ACTION_TURN_ON:
	case PM_DEVICE_ACTION_RESUME:
		/* Mit Lastschalter: Chip bleibt aus, sample_fetch schaltet ihn ein.
		 * Ohne Lastschalter: Chip ist im Standby, nichts zu tun. */
		return 0;

	case PM_DEVICE_ACTION_SUSPEND:
	case PM_DEVICE_ACTION_TURN_OFF:
		if (fdc1004_has_power_switch(dev)) {
			fdc1004_power_off(dev);
			return 0;
		}
		/* Ohne Lastschalter: evtl. laufende Dauermessung beenden.
		 * Der Chip bleibt im Standby (kein Abschaltmodus vorhanden). */
		return fdc1004_reg_write(dev, FDC1004_REG_FDC_CONF, 0);

	default:
		return -ENOTSUP;
	}
}

static int fdc1004_init(const struct device *dev)
{
	const struct fdc1004_config *cfg = dev->config;
	struct fdc1004_data *data = dev->data;
	int rc;

	k_mutex_init(&data->lock);
	data->valid = 0;
	data->rate_sps = cfg->rate_sps;
	for (uint8_t m = 0; m < FDC1004_MAX_MEAS; m++) {
		data->capdac[m] = cfg->capdac[m];
	}

	rc = fdc1004_check_dt_config(dev);
	if (rc < 0) {
		return rc;
	}

	if (!i2c_is_ready_dt(&cfg->i2c)) {
		LOG_ERR("I2C-Bus nicht bereit");
		return -ENODEV;
	}

	if (fdc1004_has_power_switch(dev)) {
		if (!gpio_is_ready_dt(&cfg->power_gpio)) {
			LOG_ERR("GPIO für den Lastschalter nicht bereit");
			return -ENODEV;
		}
		/* Lastschalter aus. Der Chip wird erst bei sample_fetch angesprochen,
		 * ein fehlender Chip fällt deshalb erst dort auf (-EIO). */
		rc = gpio_pin_configure_dt(&cfg->power_gpio, GPIO_OUTPUT_INACTIVE);
		if (rc < 0) {
			LOG_ERR("GPIO für den Lastschalter: Konfiguration fehlgeschlagen (%d)", rc);
			return rc;
		}
		data->powered = false;
	} else {
		/* Dauerversorgung: Chip prüfen und konfigurieren */
		rc = fdc1004_check_id(dev);
		if (rc < 0) {
			LOG_ERR("FDC1004 nicht gefunden (%d)", rc);
			return -ENODEV;
		}
		rc = fdc1004_write_config(dev);
		if (rc < 0) {
			LOG_ERR("Konfiguration fehlgeschlagen (%d)", rc);
			return rc;
		}
		data->powered = true;
	}

	return pm_device_driver_init(dev, fdc1004_pm_action);
}

/* ── Instanzen aus dem Devicetree ────────────────────────────────────────── */

#define FDC1004_PROP_ELEM(node_id, prop, idx) DT_PROP_BY_IDX(node_id, prop, idx)

#define FDC1004_ARRAY_OR(n, prop, def)                                                     \
	COND_CODE_1(DT_INST_NODE_HAS_PROP(n, prop),                                        \
		    ({DT_INST_FOREACH_PROP_ELEM_SEP(n, prop, FDC1004_PROP_ELEM, (,))}),    \
		    ({def, def, def, def}))

#define FDC1004_CHECK_LEN(n, prop)                                                         \
	BUILD_ASSERT(!DT_INST_NODE_HAS_PROP(n, prop) ||                                    \
			     DT_INST_PROP_LEN_OR(n, prop, 0) == DT_INST_PROP_LEN(n, meas_cha), \
		     "fdc1004: " #prop " muss so viele Einträge haben wie meas-cha");

#define FDC1004_DEFINE(n)                                                                  \
	BUILD_ASSERT(DT_INST_PROP_LEN(n, meas_cha) >= 1 &&                                 \
			     DT_INST_PROP_LEN(n, meas_cha) <= FDC1004_MAX_MEAS,            \
		     "fdc1004: meas-cha braucht 1 bis 4 Einträge");                       \
	FDC1004_CHECK_LEN(n, meas_chb)                                                     \
	FDC1004_CHECK_LEN(n, meas_capdac)                                                  \
                                                                                           \
	static struct fdc1004_data fdc1004_data_##n;                                       \
                                                                                           \
	static const struct fdc1004_config fdc1004_config_##n = {                          \
		.i2c = I2C_DT_SPEC_INST_GET(n),                                            \
		.power_gpio = GPIO_DT_SPEC_INST_GET_OR(n, power_gpios, {0}),               \
		.power_on_delay_ms = DT_INST_PROP(n, power_on_delay_ms),                   \
		.rate_sps = DT_INST_PROP(n, measurement_rate),                             \
		.num_meas = DT_INST_PROP_LEN(n, meas_cha),                                 \
		.cha = {DT_INST_FOREACH_PROP_ELEM_SEP(n, meas_cha, FDC1004_PROP_ELEM, (,))}, \
		.chb = FDC1004_ARRAY_OR(n, meas_chb, FDC1004_CHB_IS_DISABLED),             \
		.capdac = FDC1004_ARRAY_OR(n, meas_capdac, 0),                             \
	};                                                                                 \
                                                                                           \
	PM_DEVICE_DT_INST_DEFINE(n, fdc1004_pm_action);                                    \
                                                                                           \
	SENSOR_DEVICE_DT_INST_DEFINE(n, fdc1004_init, PM_DEVICE_DT_INST_GET(n),            \
				     &fdc1004_data_##n, &fdc1004_config_##n, POST_KERNEL,  \
				     CONFIG_SENSOR_INIT_PRIORITY, &fdc1004_api);

DT_INST_FOREACH_STATUS_OKAY(FDC1004_DEFINE)

/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * main.c – TankBee nRF Hauptprogramm
 *
 * XIAO nRF52840 + FDC1004: Füllstand kapazitiv messen und per BLE senden.
 *  - Akkubetrieb: alle CONFIG_TANKBEE_MEASURE_INTERVAL_S messen, danach Burst
 *  - Konfigurationsmodus (USB): alle 5 s messen, Dauersenden, Kalibrierung per GATT
 * Fehlt der FDC1004, wird trotzdem gesendet (Werte ungültig, Flag Bit 0 = 0).
 */

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/pm/device.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>

#include "battery.h"
#include "ble_tank.h"
#include "status_led.h"
#include "tank_level.h"
#include "tank_sensor.h"
#include "tankbee_config.h"

LOG_MODULE_REGISTER(tankbee, LOG_LEVEL_INF);

static bool s_config_mode;   // USB-Spannung (VBUS) liegt an
static K_SEM_DEFINE(s_wake, 0, 1);

// s_cal, s_type und s_req werden auch aus dem BT-Kontext gelesen/geschrieben
static struct k_spinlock s_lock;
static tank_cal_t s_cal;
static uint8_t    s_type;

typedef struct {
	bool     empty;
	bool     full;
	bool     set;
	ble_tank_cal_t set_val;
	bool     type;
	uint8_t  type_value;
} request_t;

static request_t s_req;

// ── Settings (NVS) ───────────────────────────────────────────────────────────

static int settings_set_cb(const char *key, size_t len, settings_read_cb read_cb, void *arg)
{
	void *dst;
	size_t size;

	if (settings_name_steq(key, TANKBEE_SETTINGS_KEY_CAL, NULL)) {
		dst = &s_cal;
		size = sizeof(s_cal);
	} else if (settings_name_steq(key, TANKBEE_SETTINGS_KEY_TYPE, NULL)) {
		dst = &s_type;
		size = sizeof(s_type);
	} else {
		return -ENOENT;
	}
	if (len != size) {
		return -EINVAL;
	}
	ssize_t rd = read_cb(arg, dst, size);

	return rd < 0 ? (int)rd : 0;
}
SETTINGS_STATIC_HANDLER_DEFINE(tankbee, TANKBEE_SETTINGS_SUBTREE, NULL, settings_set_cb, NULL, NULL);

static void config_load(void)
{
	int err = settings_subsys_init();

	if (!err) {
		err = settings_load_subtree(TANKBEE_SETTINGS_SUBTREE);
	}
	if (err) {
		LOG_ERR("Settings laden fehlgeschlagen err=%d", err);
	}
	LOG_INF("Kalibrierung: %s, leer unten/oben=%d/%d fF, Spanne unten/oben=%d/%d fF, Tankart=%u",
		tank_cal_valid(&s_cal) ? "ok" : "fehlt", s_cal.low_empty_ff, s_cal.high_empty_ff,
		s_cal.low_span_ff, s_cal.high_span_ff, s_type);
}

// Erst speichern, dann übernehmen: Flag "kalibriert" bedeutet, dass die Werte im NVS stehen
static bool cal_store(const tank_cal_t *cal)
{
	int err = settings_save_one(TANKBEE_SETTINGS_SUBTREE "/" TANKBEE_SETTINGS_KEY_CAL,
				    cal, sizeof(*cal));
	if (err) {
		LOG_ERR("Kalibrierung speichern fehlgeschlagen err=%d", err);
		return false;
	}
	K_SPINLOCK(&s_lock) {
		s_cal = *cal;
	}
	LOG_INF("Kalibrierung gespeichert: leer unten/oben=%d/%d fF, Spanne unten/oben=%d/%d fF",
		cal->low_empty_ff, cal->high_empty_ff, cal->low_span_ff, cal->high_span_ff);
	return true;
}

// ── Befehle aus BLE (BT-Kontext) ─────────────────────────────────────────────

static void on_cal_empty(void)
{
	K_SPINLOCK(&s_lock) {
		s_req.empty = true;
	}
	k_sem_give(&s_wake);
}

static void on_cal_full(void)
{
	K_SPINLOCK(&s_lock) {
		s_req.full = true;
	}
	k_sem_give(&s_wake);
}

static void on_cal_set(const ble_tank_cal_t *val)
{
	K_SPINLOCK(&s_lock) {
		s_req.set = true;
		s_req.set_val = *val;
	}
	k_sem_give(&s_wake);
}

static void on_cal_get(ble_tank_cal_t *val)
{
	K_SPINLOCK(&s_lock) {
		val->low_empty_ff  = s_cal.low_empty_ff;
		val->high_empty_ff = s_cal.high_empty_ff;
		val->low_span_ff   = s_cal.low_span_ff;
		val->high_span_ff  = s_cal.high_span_ff;
	}
}

static void on_type_set(uint8_t type)
{
	K_SPINLOCK(&s_lock) {
		s_req.type = true;
		s_req.type_value = type;
	}
	k_sem_give(&s_wake);
}

static uint8_t on_type_get(void)
{
	return s_type;
}

static const ble_tank_ops_t s_ops = {
	.cal_empty = on_cal_empty,
	.cal_full  = on_cal_full,
	.cal_set   = on_cal_set,
	.cal_get   = on_cal_get,
	.type_set  = on_type_set,
	.type_get  = on_type_get,
};

// ── Befehle ausführen (Mess-Schleife) ────────────────────────────────────────

// Direkt gesetzte Werte und Tankart brauchen keine Messung
static bool apply_direct(const request_t *req)
{
	bool done = false;

	if (req->type) {
		int err = settings_save_one(TANKBEE_SETTINGS_SUBTREE "/" TANKBEE_SETTINGS_KEY_TYPE,
					    &req->type_value, sizeof(req->type_value));
		if (err) {
			LOG_ERR("Tankart speichern fehlgeschlagen err=%d", err);
		} else {
			s_type = req->type_value;
			LOG_INF("Tankart gespeichert: %u", s_type);
			done = true;
		}
	}
	if (req->set) {
		tank_cal_t cal = {0};   // Spannen 0 → alles gelöscht

		if (req->set_val.low_span_ff != 0) {
			cal.low_empty_ff  = req->set_val.low_empty_ff;
			cal.high_empty_ff = req->set_val.high_empty_ff;
			cal.low_span_ff   = req->set_val.low_span_ff;
			cal.high_span_ff  = req->set_val.high_span_ff;
			cal.empty_set     = 1;
		}
		done |= cal_store(&cal);
	}
	return done;
}

static bool apply_measured(const request_t *req, bool usable, const tank_caps_t *caps)
{
	bool done = false;

	if (!req->empty && !req->full) {
		return false;
	}
	if (!usable) {
		LOG_ERR("Kalibrierung verworfen: kein gültiger Messwert");
		return false;
	}
	if (req->empty) {
		tank_cal_t cal = s_cal;

		tank_cal_set_empty(&cal, caps);
		done |= cal_store(&cal);
	}
	if (req->full) {
		tank_cal_t cal = s_cal;

		if (tank_cal_set_full(&cal, caps)) {
			done |= cal_store(&cal);
		} else {
			LOG_ERR("Vollabgleich verworfen: Leerabgleich fehlt oder zu wenig Änderung");
		}
	}
	return done;
}

// ── Ein Messzyklus ────────────────────────────────────────────────────────────
static void measure_cycle(void)
{
	request_t req;
	tank_sample_t sample = {0};
	tank_adv_t adv = {0};

	// Aufträge vor der Messung holen: Später eintreffende gelten für die nächste
	K_SPINLOCK(&s_lock) {
		req = s_req;
		memset(&s_req, 0, sizeof(s_req));
	}

	bool cal_done = apply_direct(&req);
	bool ok = tank_sensor_measure(&sample) == 0;
	bool usable = ok && !sample.level_range;

	cal_done |= apply_measured(&req, usable, &sample.caps);

	int err = battery_read_mv(&adv.bat_mv);
	if (err) {
		LOG_ERR("Akkumessung fehlgeschlagen err=%d", err);
		adv.bat_mv = TANK_ADV_BAT_INVALID;
	}
	bool charging = battery_is_charging();

	adv.tank_type = s_type;
	adv.caps_valid = ok;
	adv.caps = sample.caps;
	adv.level_permille = usable ? tank_level_permille(&s_cal, &sample.caps) : TANK_LEVEL_INVALID;
	adv.flags = (ok ? TANK_ADV_FLAG_SENSOR_OK : 0) |
		    (charging ? TANK_ADV_FLAG_CHARGING : 0) |
		    (tank_cal_valid(&s_cal) ? TANK_ADV_FLAG_CALIBRATED : 0) |
		    (s_config_mode ? TANK_ADV_FLAG_CONFIG_MODE : 0) |
		    (sample.level_range || sample.rl_range ? TANK_ADV_FLAG_RANGE : 0);

	if (adv.level_permille == TANK_LEVEL_INVALID) {
		LOG_INF("Füllstand ungültig | Akku=%u mV%s | FDC1004 %s", adv.bat_mv,
			charging ? " (lädt)" : "", ok ? "ok" : "FEHLER");
	} else {
		LOG_INF("Füllstand=%u.%u %% | Akku=%u mV%s | FDC1004 ok", adv.level_permille / 10,
			adv.level_permille % 10, adv.bat_mv, charging ? " (lädt)" : "");
	}
	ble_tank_publish(&adv);

	status_led_sensor_ok(ok);
	if (cal_done) {
		status_led_flash_cal();
	} else if (ok) {
		status_led_flash_measure();
	}
}

// ── Externer QSPI-Flash (P25Q16H) ───────────────────────────────────────────
// Wird nicht genutzt (Settings liegen im internen Flash). Suspend schickt ihn
// in Deep Power-Down und schaltet die QSPI-Peripherie ab.
static void ext_flash_sleep(void)
{
	const struct device *flash = DEVICE_DT_GET_OR_NULL(DT_NODELABEL(p25q16h));

	if (!flash || !device_is_ready(flash)) {
		return;
	}
	int err = pm_device_action_run(flash, PM_DEVICE_ACTION_SUSPEND);
	if (err && err != -EALREADY) {
		LOG_WRN("QSPI-Flash Suspend err=%d", err);
	} else {
		LOG_INF("QSPI-Flash in Deep Power-Down");
	}
}

// ── main ──────────────────────────────────────────────────────────────────────
int main(void)
{
	LOG_INF("TankBee startet (XIAO nRF52840), Messintervall %d s",
		CONFIG_TANKBEE_MEASURE_INTERVAL_S);

	ext_flash_sleep();
	status_led_init();
	config_load();
	battery_init();

	if (ble_tank_init(&s_ops) != 0) {
		LOG_ERR("BLE nicht verfügbar – nur lokale Messung");
	}

	// Feste Taktung: Intervall zählt ab Zyklusbeginn, nicht ab Zyklusende.
	// Alle TANKBEE_USB_POLL_MS wird VBUS abgefragt: USB an → Konfigurationsmodus
	// (Dauersenden, 5-s-Takt, Kalibrierung frei), USB ab → Akkubetrieb.
	// Ein Befehl über BLE löst sofort eine Zusatzmessung
	// aus, der Takt bleibt dabei erhalten.
	int64_t next_ms = k_uptime_get();

	while (1) {
		int64_t now = k_uptime_get();

		bool usb = battery_usb_present();
		if (usb != s_config_mode) {
			s_config_mode = usb;
			LOG_INF("USB %s → %s", usb ? "an" : "ab",
				usb ? "Konfigurationsmodus" : "Akkubetrieb");
			ble_tank_set_config_mode(usb);
			next_ms = now;   // sofort messen, dann im neuen Takt
		}

		if (now >= next_ms) {
			int64_t interval_ms = s_config_mode
				? (int64_t)TANKBEE_CONFIG_MEASURE_MS
				: (int64_t)CONFIG_TANKBEE_MEASURE_INTERVAL_S * MSEC_PER_SEC;

			measure_cycle();
			next_ms += interval_ms;
			if (next_ms <= now) {
				next_ms = now + interval_ms;   // keine verpassten Zyklen nachholen
			}
		}

		// Bis zur nächsten Messung warten, spätestens bis zur nächsten VBUS-Abfrage
		int64_t wake_ms = MIN(next_ms, k_uptime_get() + TANKBEE_USB_POLL_MS);

		if (k_sem_take(&s_wake, K_TIMEOUT_ABS_MS(wake_ms)) == 0) {
			LOG_INF("Befehl über BLE → sofort messen");
			measure_cycle();
		}
	}
	return 0;
}

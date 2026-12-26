/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * ble_tank.c – Advertising v1 und GATT-Service der TankBee
 *
 * Sendeverhalten wie firmware/gasbee_nrf/src/ble_gas.c (dort erprobt).
 * Schreibbefehle sind nur im Konfigurationsmodus (USB) erlaubt.
 */

#include "ble_tank.h"
#include "status_led.h"
#include "tankbee_config.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>

LOG_MODULE_REGISTER(ble_tank, LOG_LEVEL_INF);

static const ble_tank_ops_t *s_ops;
static atomic_t s_config_mode;

// GATT-Werte, little-endian
static uint8_t s_level[2] = {0xFF, 0xFF};
static uint8_t s_caps[12];
static uint8_t s_bat[2] = {0xFF, 0xFF};

// ── GATT ──────────────────────────────────────────────────────────────────────

static ssize_t read_level(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			  void *buf, uint16_t len, uint16_t offset)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset, s_level, sizeof(s_level));
}

static ssize_t read_caps(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			 void *buf, uint16_t len, uint16_t offset)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset, s_caps, sizeof(s_caps));
}

static ssize_t read_bat(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			void *buf, uint16_t len, uint16_t offset)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset, s_bat, sizeof(s_bat));
}

static ssize_t read_type(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			 void *buf, uint16_t len, uint16_t offset)
{
	uint8_t type = s_ops->type_get();

	return bt_gatt_attr_read(conn, attr, buf, len, offset, &type, sizeof(type));
}

static ssize_t read_cal(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			void *buf, uint16_t len, uint16_t offset)
{
	ble_tank_cal_t cal;
	uint8_t val[16];

	s_ops->cal_get(&cal);
	sys_put_le32((uint32_t)cal.low_empty_ff, &val[0]);
	sys_put_le32((uint32_t)cal.high_empty_ff, &val[4]);
	sys_put_le32((uint32_t)cal.low_span_ff, &val[8]);
	sys_put_le32((uint32_t)cal.high_span_ff, &val[12]);
	return bt_gatt_attr_read(conn, attr, buf, len, offset, val, sizeof(val));
}

// Gemeinsame Prüfung aller Schreibbefehle, 0 = erlaubt
static ssize_t write_check(uint16_t len, uint16_t offset, uint16_t expected)
{
	if (offset != 0) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
	}
	if (!atomic_get(&s_config_mode)) {
		return BT_GATT_ERR(BT_ATT_ERR_WRITE_NOT_PERMITTED);   // nur mit USB
	}
	if (len != expected) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}
	return 0;
}

static ssize_t write_type(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			  const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	ssize_t err = write_check(len, offset, 1);

	if (err) {
		return err;
	}
	uint8_t type = ((const uint8_t *)buf)[0];

	if (type > 2) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}
	s_ops->type_set(type);
	return len;
}

static ssize_t write_cal_empty(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			       const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	ssize_t err = write_check(len, offset, 1);

	if (err) {
		return err;
	}
	if (((const uint8_t *)buf)[0] != 0x01) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}
	s_ops->cal_empty();
	return len;
}

static ssize_t write_cal_full(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			      const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	ssize_t err = write_check(len, offset, 2);

	if (err) {
		return err;
	}
	// Nur ganz voll: Ein Teilstand sagt nichts über den Hub des oberen Abschnitts
	if (sys_get_le16(buf) != 1000) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}
	s_ops->cal_full();
	return len;
}

static ssize_t write_cal(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			 const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	ssize_t err = write_check(len, offset, 16);

	if (err) {
		return err;
	}
	const uint8_t *p = buf;
	const ble_tank_cal_t cal = {
		.low_empty_ff  = (int32_t)sys_get_le32(&p[0]),
		.high_empty_ff = (int32_t)sys_get_le32(&p[4]),
		.low_span_ff   = (int32_t)sys_get_le32(&p[8]),
		.high_span_ff  = (int32_t)sys_get_le32(&p[12]),
	};
	bool clear = cal.low_span_ff == 0 && cal.high_span_ff == 0;

	if (!clear && (cal.low_span_ff < TANK_CAL_MIN_DELTA_FF ||
		       cal.high_span_ff < TANK_CAL_MIN_DELTA_FF)) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}
	s_ops->cal_set(&cal);
	return len;
}

static void ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	LOG_INF("Subscribe: notify=%d", value == BT_GATT_CCC_NOTIFY);
}

#define UUID(u)  BT_UUID_DECLARE_128(u)
#define RD       BT_GATT_CHRC_READ
#define WR       BT_GATT_CHRC_WRITE
#define NTF      BT_GATT_CHRC_NOTIFY
#define P_RD     BT_GATT_PERM_READ
#define P_WR     BT_GATT_PERM_WRITE

BT_GATT_SERVICE_DEFINE(s_svc,
	BT_GATT_PRIMARY_SERVICE(UUID(TANKBEE_UUID_SERVICE)),
	BT_GATT_CHARACTERISTIC(UUID(TANKBEE_UUID_LEVEL), RD | NTF, P_RD, read_level, NULL, NULL),
	BT_GATT_CCC(ccc_changed, P_RD | P_WR),
	BT_GATT_CHARACTERISTIC(UUID(TANKBEE_UUID_CAPS), RD | NTF, P_RD, read_caps, NULL, NULL),
	BT_GATT_CCC(ccc_changed, P_RD | P_WR),
	BT_GATT_CHARACTERISTIC(UUID(TANKBEE_UUID_BAT_MV), RD | NTF, P_RD, read_bat, NULL, NULL),
	BT_GATT_CCC(ccc_changed, P_RD | P_WR),
	BT_GATT_CHARACTERISTIC(UUID(TANKBEE_UUID_TYPE), RD | WR, P_RD | P_WR,
			       read_type, write_type, NULL),
	BT_GATT_CHARACTERISTIC(UUID(TANKBEE_UUID_CAL_EMPTY), WR, P_WR, NULL, write_cal_empty, NULL),
	BT_GATT_CHARACTERISTIC(UUID(TANKBEE_UUID_CAL_FULL), WR, P_WR, NULL, write_cal_full, NULL),
	BT_GATT_CHARACTERISTIC(UUID(TANKBEE_UUID_CAL_VALUES), RD | WR, P_RD | P_WR,
			       read_cal, write_cal, NULL),
);

// Indizes der Werte in s_svc.attrs[] (je Characteristic mit Notify 3 Attribute)
#define ATTR_LEVEL  2
#define ATTR_CAPS   5
#define ATTR_BAT    8

// ── Advertising ───────────────────────────────────────────────────────────────
// Akkubetrieb: Burst nach jeder Messung. Konfigurationsmodus: dauerhaft, verbindbar.

static uint8_t s_msd[TANK_ADV_LEN];
static uint8_t s_seq;
static bool    s_msd_valid;   // erst nach der ersten Messung senden

static const struct bt_data s_ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA(BT_DATA_NAME_COMPLETE, TANKBEE_BLE_DEVICE_NAME,
		sizeof(TANKBEE_BLE_DEVICE_NAME) - 1),
	BT_DATA(BT_DATA_MANUFACTURER_DATA, s_msd, sizeof(s_msd)),
};

// Legacy-PDU: 3 Byte Flags + 2 + Name + 2 + Herstellerdaten
BUILD_ASSERT(3 + 2 + sizeof(TANKBEE_BLE_DEVICE_NAME) - 1 + 2 + TANK_ADV_LEN <= 31,
	     "Advertising länger als 31 Byte");

#define ADV_INTERVAL ((TANKBEE_BLE_ADV_INTERVAL_MS * 1000) / 625)  // Einheit 0,625 ms

static struct bt_le_ext_adv *s_adv;
static atomic_t s_connected;
static atomic_t s_adv_running;

// Burst beendet (alle Pakete gesendet) bzw. Advertising durch Verbindung beendet
static void adv_sent(struct bt_le_ext_adv *adv, struct bt_le_ext_adv_sent_info *info)
{
	atomic_set(&s_adv_running, 0);
	LOG_INF("Burst fertig (%u Pakete)", info->num_sent);
	status_led_ble_off();
}

static void adv_connected(struct bt_le_ext_adv *adv, struct bt_le_ext_adv_connected_info *info)
{
	atomic_set(&s_adv_running, 0);
}

static const struct bt_le_ext_adv_cb s_adv_cb = {
	.sent      = adv_sent,
	.connected = adv_connected,
};

// Daten setzen und starten: num_events = 0 → dauerhaft (Konfigurationsmodus)
static int adv_start(uint8_t num_events)
{
	bt_le_ext_adv_stop(s_adv);   // falls noch ein Burst läuft
	atomic_set(&s_adv_running, 0);

	int err = bt_le_ext_adv_set_data(s_adv, s_ad, ARRAY_SIZE(s_ad), NULL, 0);
	if (err) {
		LOG_ERR("adv_set_data err=%d", err);
		return err;
	}
	err = bt_le_ext_adv_start(s_adv, BT_LE_EXT_ADV_START_PARAM(0, num_events));
	if (err) {
		LOG_ERR("adv_start err=%d", err);
		status_led_ble_off();
		return err;
	}
	atomic_set(&s_adv_running, 1);
	status_led_ble_adv();
	return 0;
}

// Konfigurationsmodus: nach Trennen wieder dauerhaft senden (nicht im BT-Kontext)
static void adv_restart_handler(struct k_work *work)
{
	if (atomic_get(&s_config_mode) && s_msd_valid && !atomic_get(&s_connected)) {
		adv_start(0);
	}
}
static K_WORK_DEFINE(s_adv_restart_work, adv_restart_handler);

// ── Verbindungs-Callbacks ─────────────────────────────────────────────────────

static void on_connected(struct bt_conn *conn, uint8_t err)
{
	if (err) {
		LOG_INF("Verbindung fehlgeschlagen (err=%u)", err);
		return;
	}
	atomic_set(&s_connected, 1);
	LOG_INF("Verbunden");
	status_led_ble_connected();
}

static void on_disconnected(struct bt_conn *conn, uint8_t reason)
{
	atomic_set(&s_connected, 0);
	LOG_INF("Getrennt: reason=0x%02x", reason);
	status_led_ble_off();
}

// Verbindungsobjekt freigegeben → im Konfigurationsmodus weiter senden
static void on_recycled(void)
{
	k_work_submit(&s_adv_restart_work);
}

BT_CONN_CB_DEFINE(s_conn_cb) = {
	.connected    = on_connected,
	.disconnected = on_disconnected,
	.recycled     = on_recycled,
};

static void disconnect_cb(struct bt_conn *conn, void *data)
{
	bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
}

// ── Öffentliche API ───────────────────────────────────────────────────────────

int ble_tank_init(const ble_tank_ops_t *ops)
{
	s_ops = ops;   // vor bt_enable: GATT-Zugriffe nutzen s_ops

	int err = bt_enable(NULL);
	if (err) {
		LOG_ERR("bt_enable err=%d", err);
		return err;
	}

	// Legacy-PDU (ohne BT_LE_ADV_OPT_EXT_ADV), verbindbar für GATT
	err = bt_le_ext_adv_create(BT_LE_ADV_PARAM(BT_LE_ADV_OPT_CONN, ADV_INTERVAL,
						   ADV_INTERVAL, NULL),
				   &s_adv_cb, &s_adv);
	if (err) {
		LOG_ERR("ext_adv_create err=%d", err);
		return err;
	}

	LOG_INF("BLE GATT Server initialisiert");
	return 0;
}

void ble_tank_set_config_mode(bool on)
{
	if (atomic_set(&s_config_mode, on ? 1 : 0) == (on ? 1 : 0)) {
		return;   // unverändert
	}
	if (on) {
		LOG_INF("Konfigurationsmodus (USB): dauerhaft senden, Kalibrierung freigegeben");
		// gestartet wird mit der nächsten Messung (ble_tank_publish)
	} else {
		LOG_INF("Akkubetrieb: Burst-Modus, Kalibrierung gesperrt");
		if (s_adv) {
			bt_le_ext_adv_stop(s_adv);
			atomic_set(&s_adv_running, 0);
		}
		bt_conn_foreach(BT_CONN_TYPE_LE, disconnect_cb, NULL);
		status_led_ble_off();
	}
}

void ble_tank_publish(tank_adv_t *adv)
{
	adv->seq = ++s_seq;

	sys_put_le16(adv->level_permille, s_level);
	sys_put_le32((uint32_t)adv->caps.level_low_ff, &s_caps[0]);
	sys_put_le32((uint32_t)adv->caps.rl_ff, &s_caps[4]);
	sys_put_le32((uint32_t)adv->caps.level_high_ff, &s_caps[8]);
	sys_put_le16(adv->bat_mv, s_bat);

	if (!s_adv) {
		return;   // Bluetooth nicht verfügbar
	}
	tank_adv_encode(adv, s_msd);
	s_msd_valid = true;

	if (atomic_get(&s_connected)) {
		// Verbindbares Advertising geht mit CONFIG_BT_MAX_CONN=1 nicht parallel.
		// Ohne abonnierten Client liefert bt_gatt_notify einen Fehler → ignorieren
		bt_gatt_notify(NULL, &s_svc.attrs[ATTR_LEVEL], s_level, sizeof(s_level));
		if (adv->caps_valid) {
			bt_gatt_notify(NULL, &s_svc.attrs[ATTR_CAPS], s_caps, sizeof(s_caps));
		}
		bt_gatt_notify(NULL, &s_svc.attrs[ATTR_BAT], s_bat, sizeof(s_bat));
		LOG_INF("Verbunden – kein Advertising, Werte nur per GATT (seq=%u)", s_seq);
		return;
	}

	if (atomic_get(&s_config_mode)) {
		// Dauersenden: läuft es schon, nur die Daten tauschen
		if (atomic_get(&s_adv_running)) {
			int err = bt_le_ext_adv_set_data(s_adv, s_ad, ARRAY_SIZE(s_ad), NULL, 0);

			if (err) {
				LOG_ERR("adv_set_data err=%d", err);
			}
		} else if (adv_start(0) == 0) {
			LOG_INF("Dauersenden gestartet (Konfigurationsmodus)");
		}
		return;
	}

	if (adv_start(TANKBEE_ADV_BURST_COUNT) == 0) {
		LOG_INF("Burst gestartet: seq=%u Flags=0x%02x", s_seq, adv->flags);
	}
}

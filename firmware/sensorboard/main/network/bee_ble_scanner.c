/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * bee_ble_scanner.c
 *
 * Dekodiert das Advertising-Format v1 von GasBee (firmware/gasbee_nrf) und
 * TankBee (firmware/tankbee_nrf). Registriert sich beim BLE-Manager – kein
 * eigenes NimBLE, kein Connect.
 *
 * Erkennung: Complete Local Name "GasBee"/"TankBee" + Manufacturer Data mit
 * Company-ID 0xFFFF und Format-Version 1. Unbekannte Version → verwerfen.
 *
 * Manufacturer Specific Data, gemeinsam:
 *   [0–1]  Company ID 0xFFFF (LE)
 *   [2]    Format-Version = 1
 * GasBee:
 *   [3–4]  Bruttogewicht int16 LE in 10 g      (0x8000 = ungültig)
 *   [5–6]  Akkuspannung  uint16 LE in mV       (0xFFFF = ungültig)
 *   [7]    Sequenzzähler
 *   [8]    Flags
 * TankBee:
 *   [3]    Tankart (0 nicht eingestellt, 1 Frisch, 2 Grau) – nicht ausgewertet, es gilt die MAC-Zuordnung
 *   [4–5]  Füllstand uint16 LE in Promille     (0xFFFF = ungültig)
 *   [6–11] 3 × Kapazität int16 LE in 10 fF     – nicht ausgewertet
 *   [12–13] Akkuspannung uint16 LE in mV       (0xFFFF = ungültig)
 *   [14]   Sequenzzähler
 *   [15]   Flags
 * Flags: Bit 0 Sensor ok, Bit 1 lädt, Bit 2 kalibriert, Bit 3 Konfigurationsmodus
 *        (USB, Sekundentakt), TankBee zusätzlich Bit 4 Messbereich überschritten
 *
 * Duplikate: Pro Zyklus kommen bis zu 10 Pakete mit gleicher seq – ausgewertet
 * wird nur das erste Paket einer neuen seq. Jede seq ≠ der zuletzt gesehenen
 * gilt als neu (funktioniert auch nach Neustart der Bee / Überlauf 255 → 0).
 */

#include "bee_ble_scanner.h"
#include "ble_manager.h"
#include "sensor_config.h"

#include <host/ble_hs.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <nvs.h>
#include <string.h>
#include <stdio.h>

static const char *TAG = "bee_ble";

#define BEE_WEIGHT_INVALID  ((int16_t)0x8000)
#define BEE_BATT_INVALID    0xFFFF
#define BEE_LEVEL_MAX       1000    // Promille, darüber (0xFFFF) ungültig
#define BEE_FLAG_SENSOR_OK  0x01
#define BEE_FLAG_CHARGING   0x02
#define BEE_FLAG_CALIBRATED 0x04
#define BEE_FLAG_CONFIG     0x08
#define BEE_FLAG_RANGE      0x10    // nur TankBee

// ── Bauarten und Slots ────────────────────────────────────────────────────

typedef struct {
    const char *name;        // Complete Local Name im Advertising
    uint8_t     mfg_len;     // Mindestlänge inkl. Company-ID
    const char *nvs_ns;
    bee_slot_t  first_slot;
    int         slots;
} bee_kind_def_t;

static const bee_kind_def_t s_kind[BEE_KIND_COUNT] = {
    [BEE_KIND_GAS]  = { "GasBee",   9, SENSOR_GASBEE_NVS_NAMESPACE,  BEE_SLOT_GAS_A,      BEE_GAS_SLOTS  },
    [BEE_KIND_TANK] = { "TankBee", 16, SENSOR_TANKBEE_NVS_NAMESPACE, BEE_SLOT_TANK_FRESH, BEE_TANK_SLOTS },
};

static const struct {
    const char *nvs_key;
    const char *label;       // nur Log
} s_slot_def[BEE_SLOT_COUNT] = {
    [BEE_SLOT_GAS_A]      = { SENSOR_GASBEE_NVS_KEY_A,      "Flasche A"   },
    [BEE_SLOT_GAS_B]      = { SENSOR_GASBEE_NVS_KEY_B,      "Flasche B"   },
    [BEE_SLOT_TANK_FRESH] = { SENSOR_TANKBEE_NVS_KEY_FRESH, "Tank Frisch" },
    [BEE_SLOT_TANK_GREY]  = { SENSOR_TANKBEE_NVS_KEY_GREY,  "Tank Grau"   },
    [BEE_SLOT_TANK_BLACK] = { SENSOR_TANKBEE_NVS_KEY_BLACK, "Tank Fäkal"  },
};

// ── Snapshots ─────────────────────────────────────────────────────────────

static bee_data_t        s_slot[BEE_SLOT_COUNT] = {0};
static uint8_t           s_slot_pkts[BEE_SLOT_COUNT] = {0}; // Pakete zur aktuellen seq (Coex-Diagnose)
static SemaphoreHandle_t s_mutex = NULL;

/* Mutex nehmen; vor scanner_init() (Mutex noch NULL) einfach „nicht bekommen“ statt Assert.
 * Abfragen können vor der Initialisierung kommen (ESP-NOW startet früher, OTA-Neustart 2026-12). */
static BaseType_t mutex_take(TickType_t ticks)
{
    return s_mutex ? xSemaphoreTake(s_mutex, ticks) : pdFALSE;
}

// ── Burst-Takt (Eco-Modus: Scan nur, wenn ein Burst erwartet wird) ──────────
// Die Bees messen in festem Takt ab Zyklusbeginn (main.c der nRF-Firmwares), daher
// lässt sich der nächste Burst aus dem letzten und dem gelernten Intervall
// vorhersagen. Bezug ist das erste empfangene Paket einer neuen seq.

typedef struct {
    bool    have_ref;
    int64_t ref_us;      // Empfang des ersten Pakets der letzten neuen seq
    uint8_t ref_seq;
    int64_t cycle_us;    // gelerntes Intervall, 0 = unbekannt → Dauer-Scan
} burst_phase_t;

static burst_phase_t s_phase[BEE_SLOT_COUNT] = {0};

// Aufruf mit gehaltenem Mutex, nur bei neuer seq
static void phase_update_locked(int slot, uint8_t seq, bool config_mode, int64_t now_us)
{
    burst_phase_t *ph = &s_phase[slot];
    if (config_mode) {
        // An USB sendet die Bee im Sekundentakt – kein Burst-Takt
        ph->cycle_us = 0;
    } else if (ph->have_ref) {
        // Verpasste Bursts mitzählen: Intervall = Abstand / seq-Differenz
        uint8_t k = (uint8_t)(seq - ph->ref_seq);
        int64_t cycle = (k > 0) ? (now_us - ph->ref_us) / k : 0;
        bool plausible = cycle >= (int64_t)SENSOR_ECO_BEE_CYCLE_MIN_S * 1000000LL &&
                         cycle <= (int64_t)SENSOR_ECO_BEE_CYCLE_MAX_S * 1000000LL;
        ph->cycle_us = plausible ? cycle : 0;
    }
    ph->have_ref = true;
    ph->ref_us   = now_us;
    ph->ref_seq  = seq;
}

// ── MAC-Filter ────────────────────────────────────────────────────────────

typedef struct {
    bool    active;
    uint8_t mac[6]; // MSB-first (wie Nutzereingabe "F7:8A:BE:C9:83:CB")
} mac_filter_t;

static mac_filter_t s_filter[BEE_SLOT_COUNT] = {0};

static void parse_mac_filter(const char *mac_str, mac_filter_t *out)
{
    if (!mac_str || mac_str[0] == '\0') {
        out->active = false;
        return;
    }
    unsigned int b[6];
    if (sscanf(mac_str, "%x:%x:%x:%x:%x:%x",
               &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) == 6) {
        for (int i = 0; i < 6; i++) out->mac[i] = (uint8_t)b[i];
        out->active = true;
    } else {
        out->active = false;
        ESP_LOGW(TAG, "MAC '%s' ungültig – kein Filter", mac_str);
    }
}

// BLE addr.val ist LSB-first, Filter MSB-first. Inaktiver Filter = Slot deaktiviert.
static bool mac_matches(const uint8_t val[6], const mac_filter_t *filter)
{
    if (!filter->active) return false;
    return (val[5] == filter->mac[0] && val[4] == filter->mac[1] &&
            val[3] == filter->mac[2] && val[2] == filter->mac[3] &&
            val[1] == filter->mac[4] && val[0] == filter->mac[5]);
}

// ── MAC-Konfiguration in NVS ──────────────────────────────────────────────

static esp_err_t save_macs_to_nvs(bee_kind_t kind, const char *const macs[])
{
    const bee_kind_def_t *k = &s_kind[kind];
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(k->nvs_ns, NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        for (int i = 0; i < k->slots && err == ESP_OK; i++) {
            err = nvs_set_str(nvs, s_slot_def[k->first_slot + i].nvs_key, macs[i] ? macs[i] : "");
        }
        if (err == ESP_OK) err = nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (err != ESP_OK) ESP_LOGE(TAG, "NVS: %s-MACs speichern fehlgeschlagen: %s", k->name, esp_err_to_name(err));
    return err;
}

// ── Akku-Kennlinie ────────────────────────────────────────────────────────

typedef struct { uint16_t mv; uint8_t pct; } lipo_point_t;
static const lipo_point_t s_lipo_curve[] = SENSOR_BEE_LIPO_CURVE;
#define LIPO_POINTS (sizeof(s_lipo_curve) / sizeof(s_lipo_curve[0]))

static uint8_t battery_pct(uint16_t mv)
{
    if (mv >= s_lipo_curve[0].mv) return s_lipo_curve[0].pct;
    for (size_t i = 1; i < LIPO_POINTS; i++) {
        const lipo_point_t *hi = &s_lipo_curve[i - 1];
        const lipo_point_t *lo = &s_lipo_curve[i];
        if (mv >= lo->mv) {
            return (uint8_t)(lo->pct + (uint32_t)(mv - lo->mv) * (hi->pct - lo->pct) / (hi->mv - lo->mv));
        }
    }
    return s_lipo_curve[LIPO_POINTS - 1].pct;
}

// ── Scan-Liste je Bauart (alle gesehenen Bees, unabhängig vom Filter) ──────

static bee_data_t s_scan_list[BEE_KIND_COUNT][SENSOR_BEE_SCAN_MAX_TAGS];
static size_t     s_scan_list_count[BEE_KIND_COUNT] = {0};

// Aufruf mit gehaltenem Mutex. Gibt true zurück, wenn die MAC neu in der Liste ist.
static bool scan_list_update_locked(const bee_data_t *e)
{
    bee_data_t *list = s_scan_list[e->kind];
    size_t     *cnt  = &s_scan_list_count[e->kind];
    bool is_new = false;
    size_t idx = *cnt;
    for (size_t i = 0; i < *cnt; i++) {
        if (memcmp(list[i].mac, e->mac, 6) == 0) { idx = i; break; }
    }
    if (idx == *cnt) {
        is_new = true;
        if (*cnt < SENSOR_BEE_SCAN_MAX_TAGS) {
            (*cnt)++;
        } else {
            // Voll: ältesten Eintrag verdrängen
            idx = 0;
            for (size_t i = 1; i < *cnt; i++) {
                if (list[i].last_seen_us < list[idx].last_seen_us) idx = i;
            }
        }
    }
    list[idx] = *e;
    return is_new;
}

// ── Advertisement-Handler ─────────────────────────────────────────────────

static uint16_t rd_le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

// Advertising auswerten. false = keine Bee bzw. unbekanntes Format.
static bool bee_decode(const struct ble_gap_disc_desc *disc, bee_data_t *e)
{
    struct ble_hs_adv_fields fields;
    if (ble_hs_adv_parse_fields(&fields, disc->data, disc->length_data) != 0) return false;
    if (!fields.name || !fields.mfg_data) return false;

    int kind;
    for (kind = 0; kind < BEE_KIND_COUNT; kind++) {
        size_t len = strlen(s_kind[kind].name);
        if (fields.name_len == len && memcmp(fields.name, s_kind[kind].name, len) == 0) break;
    }
    if (kind == BEE_KIND_COUNT || fields.mfg_data_len < s_kind[kind].mfg_len) return false;

    const uint8_t *m = fields.mfg_data;
    if (rd_le16(m) != SENSOR_BEE_COMPANY_ID) return false;
    if (m[2] != SENSOR_BEE_FORMAT_VERSION) {
        ESP_LOGD(TAG, "%s: unbekannte Format-Version %u – verworfen", s_kind[kind].name, m[2]);
        return false;
    }

    memset(e, 0, sizeof(*e));
    e->kind = (bee_kind_t)kind;
    uint16_t batt;
    uint8_t  flags;
    if (kind == BEE_KIND_GAS) {
        int16_t weight  = (int16_t)rd_le16(&m[3]);
        batt            = rd_le16(&m[5]);
        e->seq          = m[7];
        flags           = m[8];
        e->weight_valid = (flags & BEE_FLAG_SENSOR_OK) && weight != BEE_WEIGHT_INVALID;
        e->weight_kg    = e->weight_valid ? weight / 100.0f : 0.0f;
    } else {
        uint16_t level    = rd_le16(&m[4]);
        batt              = rd_le16(&m[12]);
        e->seq            = m[14];
        flags             = m[15];
        e->range_exceeded = (flags & BEE_FLAG_RANGE) != 0;
        // Bit 4 gilt auch für die Referenzelektrode, die nicht in den Füllstand eingeht.
        // Liegt eine LEVEL-Elektrode außerhalb, sendet die TankBee den Füllstand selbst als 0xFFFF.
        e->level_valid    = (flags & BEE_FLAG_SENSOR_OK) && (flags & BEE_FLAG_CALIBRATED) &&
                            level <= BEE_LEVEL_MAX;
        e->level_permille = e->level_valid ? level : 0;
    }
    memcpy(e->mac, disc->addr.val, 6);
    e->addr_type     = disc->addr.type;
    e->rssi          = disc->rssi;
    e->battery_valid = (batt != BEE_BATT_INVALID);
    e->battery_mv    = e->battery_valid ? batt : 0;
    e->battery_pct   = e->battery_valid ? battery_pct(batt) : 0;
    e->sensor_ok     = (flags & BEE_FLAG_SENSOR_OK) != 0;
    e->charging      = (flags & BEE_FLAG_CHARGING) != 0;
    e->calibrated    = (flags & BEE_FLAG_CALIBRATED) != 0;
    e->config_mode   = (flags & BEE_FLAG_CONFIG) != 0;
    e->valid         = true;
    e->last_seen_us  = esp_timer_get_time();
    e->timestamp_us  = e->last_seen_us;
    return true;
}

static void bee_on_adv(const struct ble_gap_disc_desc *disc)
{
    bee_data_t e;
    if (!bee_decode(disc, &e)) return;

    // Log-Infos sammeln und erst nach Freigabe des Mutex ausgeben
    // (Leser warten nur 10 ms – UART-Log unter Mutex würde sie aussperren)
    bool    log_new[BEE_SLOT_COUNT]   = {false};
    bool    log_prev[BEE_SLOT_COUNT]  = {false};
    uint8_t prev_seq[BEE_SLOT_COUNT]  = {0};
    uint8_t prev_pkts[BEE_SLOT_COUNT] = {0};

    if (mutex_take(pdMS_TO_TICKS(10)) != pdTRUE) return;

    // Scan-Liste: jede Bee wird erfasst (unabhängig vom Filter)
    bool first_seen = scan_list_update_locked(&e);

    const int first = s_kind[e.kind].first_slot;
    const int last  = first + s_kind[e.kind].slots;
    for (int slot = first; slot < last; slot++) {
        if (!mac_matches(e.mac, &s_filter[slot])) continue;
        bee_data_t *s = &s_slot[slot];

        if (s->valid && s->seq == e.seq) {
            // Duplikat desselben Messzyklus – nur mitzählen
            s->rssi         = e.rssi;
            s->last_seen_us = e.last_seen_us;
            if (s_slot_pkts[slot] < UINT8_MAX) s_slot_pkts[slot]++;
            continue;
        }

        // Neue seq: Paketzahl des vorigen Zyklus merken (Koexistenz-Diagnose Scan-Tastverhältnis)
        if (s->valid) {
            log_prev[slot]  = true;
            prev_seq[slot]  = s->seq;
            prev_pkts[slot] = s_slot_pkts[slot];
        }
        log_new[slot]     = true;
        s_slot_pkts[slot] = 1;
        phase_update_locked(slot, e.seq, e.config_mode, e.last_seen_us);
        *s = e;
    }
    xSemaphoreGive(s_mutex);

    if (first_seen) {
        ESP_LOGI(TAG, "%s gesehen: MAC=%02X:%02X:%02X:%02X:%02X:%02X  RSSI=%d", s_kind[e.kind].name,
                 e.mac[5], e.mac[4], e.mac[3], e.mac[2], e.mac[1], e.mac[0], e.rssi);
    }

    for (int slot = first; slot < last; slot++) {
        if (log_prev[slot]) {
            ESP_LOGI(TAG, "[%s] seq %u: %u/10 Pakete empfangen",
                     s_slot_def[slot].label, prev_seq[slot], prev_pkts[slot]);
        }
        if (log_new[slot]) {
            char val[32];
            if (!e.sensor_ok) {
                snprintf(val, sizeof(val), "Sensor-Fehler");
            } else if (e.kind == BEE_KIND_GAS) {
                snprintf(val, sizeof(val), "%.2f kg", e.weight_kg);
            } else if (e.level_valid) {
                snprintf(val, sizeof(val), "%u.%u %%", e.level_permille / 10, e.level_permille % 10);
            } else {
                snprintf(val, sizeof(val), "kein Füllstand");
            }
            ESP_LOGI(TAG, "[%s] seq=%u  %s  Akku=%umV (%u%%)%s%s%s  RSSI=%d",
                     s_slot_def[slot].label, e.seq, val, e.battery_mv, e.battery_pct,
                     e.charging ? " lädt" : "", e.calibrated ? "" : " unkalibriert",
                     e.range_exceeded ? " Messbereich" : "", e.rssi);
        }
    }
}

// ── Public API ────────────────────────────────────────────────────────────

void bee_ble_scanner_get(bee_slot_t slot, bee_data_t *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if ((unsigned)slot >= BEE_SLOT_COUNT) return;
    if (mutex_take(pdMS_TO_TICKS(10)) == pdTRUE) {
        *out = s_slot[slot];
        xSemaphoreGive(s_mutex);
    }
}

bool bee_ble_scanner_get_fresh(bee_slot_t slot, bee_data_t *out)
{
    bee_ble_scanner_get(slot, out);
    // timestamp_us in µs, STALE_MS in ms → umrechnen
    return out->valid && (esp_timer_get_time() - out->timestamp_us) <= SENSOR_BEE_STALE_MS * 1000LL;
}

esp_err_t bee_ble_scanner_set_macs(bee_kind_t kind, const char *const macs[])
{
    if ((unsigned)kind >= BEE_KIND_COUNT || !macs) return ESP_ERR_INVALID_ARG;
    const bee_kind_def_t *k = &s_kind[kind];

    esp_err_t err = save_macs_to_nvs(kind, macs);
    if (err != ESP_OK) return err;

    mac_filter_t new_filter[BEE_MAX_SLOTS_PER_KIND] = {0};
    for (int i = 0; i < k->slots; i++) parse_mac_filter(macs[i], &new_filter[i]);

    if (mutex_take(pdMS_TO_TICKS(50)) == pdTRUE) {
        for (int i = 0; i < k->slots; i++) {
            int slot = k->first_slot + i;
            // Bei Filteränderung alten Snapshot verwerfen – sonst würden Werte
            // der vorher zugeordneten Bee weiter gemeldet.
            if (memcmp(&new_filter[i], &s_filter[slot], sizeof(mac_filter_t)) != 0) {
                memset(&s_slot[slot], 0, sizeof(s_slot[slot]));
                memset(&s_phase[slot], 0, sizeof(s_phase[slot]));
                s_slot_pkts[slot] = 0;
            }
            s_filter[slot] = new_filter[i];
        }
        xSemaphoreGive(s_mutex);
    }

    for (int i = 0; i < k->slots; i++) {
        ESP_LOGI(TAG, "%s: %s", s_slot_def[k->first_slot + i].label,
                 new_filter[i].active ? macs[i] : "deaktiviert");
    }
    return ESP_OK;
}

bool bee_ble_scanner_get_filter(bee_slot_t slot, uint8_t mac[6])
{
    if ((unsigned)slot >= BEE_SLOT_COUNT) return false;
    bool active = false;
    if (mutex_take(pdMS_TO_TICKS(10)) == pdTRUE) {
        active = s_filter[slot].active;
        if (active) memcpy(mac, s_filter[slot].mac, 6);
        xSemaphoreGive(s_mutex);
    }
    return active;
}

bool bee_ble_scanner_burst_expected(int64_t now_us)
{
    if (!s_mutex) return true;
    if (mutex_take(pdMS_TO_TICKS(10)) != pdTRUE) return true;

    const int64_t pre  = (int64_t)SENSOR_ECO_BEE_PRE_S * 1000000LL;
    const int64_t tail = (int64_t)(SENSOR_BEE_BURST_S + SENSOR_ECO_BEE_POST_S) * 1000000LL;
    bool expected = false;
    for (int slot = 0; slot < BEE_SLOT_COUNT && !expected; slot++) {
        if (!s_filter[slot].active) continue;
        const burst_phase_t *ph = &s_phase[slot];
        if (!ph->have_ref || ph->cycle_us == 0) { expected = true; break; }

        int64_t since = now_us - ph->ref_us;
        // Abgelaufene Fenster ohne neue seq = verpasste Bursts → Dauer-Scan
        int64_t missed = (since > tail) ? (since - tail) / ph->cycle_us : 0;
        if (missed >= SENSOR_ECO_BEE_MISS_MAX) { expected = true; break; }

        // Fenster um den k-ten Burst (ref + k·cycle, k ≥ 1): [−pre, +tail]
        int64_t x = since + pre;
        int64_t k = x / ph->cycle_us;
        if (k >= 1 && (x - k * ph->cycle_us) <= pre + tail) expected = true;
    }
    xSemaphoreGive(s_mutex);
    return expected;
}

size_t bee_ble_scanner_get_scan_list(bee_kind_t kind, bee_data_t *out, size_t max_entries)
{
    if (!out || (unsigned)kind >= BEE_KIND_COUNT) return 0;

    size_t n = 0;
    int64_t now = esp_timer_get_time();
    int64_t max_age_us = (int64_t)SENSOR_BEE_SCAN_MAX_AGE_S * 1000000LL;

    if (mutex_take(pdMS_TO_TICKS(20)) == pdTRUE) {
        for (size_t i = 0; i < s_scan_list_count[kind] && n < max_entries; i++) {
            if ((now - s_scan_list[kind][i].last_seen_us) <= max_age_us) {
                out[n++] = s_scan_list[kind][i];
            }
        }
        xSemaphoreGive(s_mutex);
    }
    return n;
}

bool bee_ble_scanner_find(bee_kind_t kind, const char *mac_str, bee_data_t *out)
{
    mac_filter_t want;
    parse_mac_filter(mac_str, &want);
    if (!want.active || !out || (unsigned)kind >= BEE_KIND_COUNT) return false;

    bool found = false;
    if (mutex_take(pdMS_TO_TICKS(20)) == pdTRUE) {
        for (size_t i = 0; i < s_scan_list_count[kind]; i++) {
            if (mac_matches(s_scan_list[kind][i].mac, &want)) {
                *out  = s_scan_list[kind][i];
                found = true;
                break;
            }
        }
        xSemaphoreGive(s_mutex);
    }
    return found;
}

esp_err_t bee_ble_scanner_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    if (!s_mutex) return ESP_ERR_NO_MEM;

    for (int kind = 0; kind < BEE_KIND_COUNT; kind++) {
        const bee_kind_def_t *k = &s_kind[kind];
        nvs_handle_t nvs;
        bool have_nvs = (nvs_open(k->nvs_ns, NVS_READONLY, &nvs) == ESP_OK);
        for (int slot = k->first_slot; slot < k->first_slot + k->slots; slot++) {
            char mac[18] = "";
            size_t len = sizeof(mac);
            if (have_nvs && nvs_get_str(nvs, s_slot_def[slot].nvs_key, mac, &len) != ESP_OK) mac[0] = '\0';
            parse_mac_filter(mac, &s_filter[slot]);
            ESP_LOGI(TAG, "%s: %s", s_slot_def[slot].label,
                     s_filter[slot].active ? mac : "nicht konfiguriert");
        }
        if (have_nvs) nvs_close(nvs);
    }

    ble_manager_register_adv_handler(bee_on_adv);
    return ESP_OK;
}

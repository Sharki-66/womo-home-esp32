/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

/**
 * bee_ble_scanner.h
 *
 * Gemeinsamer passiver Scanner für alle „Bees“ (Advertising-Format v1):
 *   - GasBee  (firmware/gasbee_nrf):  Gaswaage, Flasche A/B
 *   - TankBee (firmware/tankbee_nrf): Füllstand, Frisch/Grau/Fäkal
 *
 * Kein Verbindungsaufbau – alle Werte kommen aus der Manufacturer Data.
 * Zuordnung ausschließlich per MAC. Die MACs konfiguriert das Display per ESP-NOW
 * (cmd "gasbee_config" / "tankbee_config"), abgelegt im NVS – leer = Slot deaktiviert.
 */

#include <esp_err.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BEE_KIND_GAS = 0,
    BEE_KIND_TANK,
    BEE_KIND_COUNT
} bee_kind_t;

typedef enum {
    BEE_SLOT_GAS_A = 0,
    BEE_SLOT_GAS_B,
    BEE_SLOT_TANK_FRESH,
    BEE_SLOT_TANK_GREY,
    BEE_SLOT_TANK_BLACK,
    BEE_SLOT_COUNT
} bee_slot_t;

#define BEE_GAS_SLOTS   2
#define BEE_TANK_SLOTS  3
#define BEE_MAX_SLOTS_PER_KIND 3

// Letzter Stand einer Bee – für Slots und für die Scan-Liste
typedef struct {
    bee_kind_t kind;
    uint8_t  mac[6];         // BLE-Adresse (LSB-first, wie vom Stack geliefert)
    uint8_t  addr_type;      // BLE-Adresstyp (für den Verbindungsaufbau zur Kalibrierung)
    int8_t   rssi;
    uint16_t battery_mv;     // nur gültig wenn battery_valid
    bool     battery_valid;  // false = 0xFFFF
    uint8_t  battery_pct;    // aus battery_mv per LiPo-Kennlinie (SENSOR_BEE_LIPO_CURVE)
    bool     sensor_ok;      // Flag Bit 0: HX711 bzw. FDC1004 ok
    bool     charging;       // Flag Bit 1: Akku lädt (nur mit USB)
    bool     calibrated;     // Flag Bit 2: Kalibrierung im NVS der Bee
    bool     config_mode;    // Flag Bit 3: Konfigurationsmodus (USB angesteckt)
    uint8_t  seq;            // Sequenzzähler des letzten Messzyklus
    bool     valid;          // true sobald mind. ein gültiges Paket empfangen
    int64_t  timestamp_us;   // Empfangszeit der letzten NEUEN seq (Basis für Veraltung)
    int64_t  last_seen_us;   // letztes Paket (im Konfigurationsmodus jede Sekunde)

    // nur GasBee
    float    weight_kg;      // Bruttogewicht (nur gültig wenn weight_valid)
    bool     weight_valid;   // false = HX711-Fehler (Flag Bit 0 / 0x8000)

    // nur TankBee
    uint16_t level_permille; // Füllstand 0–1000 (nur gültig wenn level_valid)
    bool     level_valid;    // false = unkalibriert, Messfehler oder Messbereich überschritten
    bool     range_exceeded; // Flag Bit 4: ein Kanal außerhalb des Messbereichs
} bee_data_t;

/**
 * @brief Mutex anlegen, MAC-Filter aus NVS laden + beim BLE-Manager als
 *        Advertisement-Handler registrieren. Muss nach ble_manager_init() aufgerufen werden.
 */
esp_err_t bee_ble_scanner_init(void);

/**
 * @brief Letzten Stand eines Slots thread-safe auslesen. valid wird hier NICHT
 *        auf Veraltung geprüft, siehe bee_ble_scanner_get_fresh().
 */
void bee_ble_scanner_get(bee_slot_t slot, bee_data_t *out);

/** @brief Wie bee_ble_scanner_get(), true nur wenn nicht älter als SENSOR_BEE_STALE_MS. */
bool bee_ble_scanner_get_fresh(bee_slot_t slot, bee_data_t *out);

/**
 * @brief MAC-Filter einer Bauart setzen und in NVS persistieren.
 * @param macs Texte "AA:BB:CC:DD:EE:FF" in Slot-Reihenfolge (GasBee: A, B;
 *             TankBee: Frisch, Grau, Fäkal), leer/NULL = Slot deaktiviert
 */
esp_err_t bee_ble_scanner_set_macs(bee_kind_t kind, const char *const macs[]);

/**
 * @brief Aktiven MAC-Filter eines Slots lesen (für die Prüfsumme im Topic "cfg").
 * @param mac  6 Byte MSB-first, nur gültig bei Rückgabe true
 * @return true, wenn der Slot zugeordnet ist
 */
bool bee_ble_scanner_get_filter(bee_slot_t slot, uint8_t mac[6]);

/**
 * @brief Eco-Modus: true, wenn für eine zugeordnete Bee gerade ein Burst erwartet
 *        wird – oder der Takt (noch) unbekannt ist bzw. zu viele Bursts verpasst
 *        wurden (dann Dauer-Scan). Ohne zugeordnete Bee false.
 */
bool bee_ble_scanner_burst_expected(int64_t now_us);

/**
 * @brief Zuletzt gesehene Bees einer Bauart (unabhängig vom Filter) für die Auswahl
 *        im Display kopieren. Gibt die Anzahl kopierter Einträge zurück.
 */
size_t bee_ble_scanner_get_scan_list(bee_kind_t kind, bee_data_t *out, size_t max_entries);

/**
 * @brief Eintrag der Scan-Liste per MAC suchen ("AA:BB:CC:DD:EE:FF", MSB-first).
 *        Gibt false zurück, wenn die Bee nicht (mehr) in der Liste steht.
 */
bool bee_ble_scanner_find(bee_kind_t kind, const char *mac_str, bee_data_t *out);

#ifdef __cplusplus
}
#endif

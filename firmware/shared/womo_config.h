/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file womo_config.h
 * @brief Gemeinsame Konfiguration für Display und Sensorboard.
 *
 * Liegt unter firmware/shared/ und wird von beiden Firmware-Zweigen eingebunden.
 * Änderungen hier betreffen BEIDE Seiten – nach jeder Änderung müssen
 * Display UND Sensorboard neu gebaut und geflasht werden.
 *
 * Hardware-spezifische Werte (GPIOs, UART-Port, Buffer-Größen) gehören
 * NICHT hierher, sondern in die jeweilige lokale Config.
 *
 * WiFi-Zugangsdaten stehen in womo_credentials.h (nicht im Git!).
 * Zum Einrichten: womo_credentials.h.example → womo_credentials.h kopieren.
 */
#pragma once

#include "womo_credentials.h"

// ═══════════════════════════════════════════════════════════════════════
//  Kategorie 1: Sensorboard-Protokoll (MUSS identisch sein)
// ═══════════════════════════════════════════════════════════════════════

/** Heartbeat-Intervall (ms): Display sendet alle X ms einen Heartbeat ans Sensorboard.
 *  Das Sensorboard erkennt daran den Display-Peer per ESP-NOW. */
#define WOMO_SENSOR_HEARTBEAT_INTERVAL_MS   2000

/** Timeout (ms) für ACK-Antwort auf ein Kommando (ESP-NOW). */
#define WOMO_SENSOR_COMMAND_TIMEOUT_MS      3000

/** Maximale Anzahl gleichzeitig wartender Kommandos. */
#define WOMO_SENSOR_MAX_PENDING_CMDS        4

// ═══════════════════════════════════════════════════════════════════════
//  Kategorie 2: Topic-Intervalle (Sensor sendet, Display erwartet)
// ═══════════════════════════════════════════════════════════════════════

// Kleinster Gasverbrauch (12-h-Durchschnitt), der sich von der Schwankung der Waagen
// unterscheiden lässt. Gemessen 2026-12-29 bis 2027-01-01: unbenutzte Flasche bis 25 g/h.
// Darunter sendet das Sensorboard rate 0, Anzeige "< 25 g/h" ohne Restlaufzeit.
#define WOMO_GAS_RATE_MIN_KGPH              0.025f

#define WOMO_TOPIC_CTRL_INTERVAL_MS         2000
#define WOMO_TOPIC_ELEC_INTERVAL_MS         1000
#define WOMO_TOPIC_IMU_INTERVAL_MS          2000
#define WOMO_TOPIC_BAT_INTERVAL_MS          5000
#define WOMO_TOPIC_TANK_INTERVAL_MS         10000
#define WOMO_TOPIC_HX_INTERVAL_MS           10000
#define WOMO_TOPIC_GAS_INTERVAL_MS          10000
#define WOMO_TOPIC_BME_INTERVAL_MS          10000

// Eco-Modus (Display-Hintergrundlicht aus, kein Landstrom): seltener senden.
// Alle deutlich unter dem Link-Timeout des Displays (5 min).
#define WOMO_TOPIC_CTRL_ECO_INTERVAL_MS     10000
#define WOMO_TOPIC_ELEC_ECO_INTERVAL_MS     10000
#define WOMO_TOPIC_IMU_ECO_INTERVAL_MS      60000
#define WOMO_TOPIC_BAT_ECO_INTERVAL_MS      30000
#define WOMO_TOPIC_TANK_ECO_INTERVAL_MS     60000
#define WOMO_TOPIC_HX_ECO_INTERVAL_MS       60000
#define WOMO_TOPIC_GAS_ECO_INTERVAL_MS      60000
#define WOMO_TOPIC_BME_ECO_INTERVAL_MS      60000

// Topic "tankbee": Status je Tank als Bitfeld "fl" (0 = zugeordnet, aber keine aktuellen Daten)
#define WOMO_TANKBEE_FL_PRESENT             0x01    // aktuelle Daten vorhanden
#define WOMO_TANKBEE_FL_CALIBRATED          0x02
#define WOMO_TANKBEE_FL_CHARGING            0x04
#define WOMO_TANKBEE_FL_USB                 0x08    // Konfigurationsmodus
#define WOMO_TANKBEE_FL_SENSOR_OK           0x10    // FDC1004 ok
#define WOMO_TANKBEE_FL_RANGE               0x20    // Messbereich überschritten

// Abgleich der Gerätezuordnung (womo_cfg_sync.h): Sensorboard meldet die
// Prüfsumme seiner GasBee-/TankBee-/Ruuvi-Zuordnung im Topic "cfg", Display sendet bei
// Abweichung gasbee_config, ruuvi_config und tankbee_config erneut, höchstens alle RETRY_MS.
#define WOMO_TOPIC_CFG_INTERVAL_MS          10000
#define WOMO_TOPIC_CFG_ECO_INTERVAL_MS      60000
#define WOMO_CFG_SYNC_RETRY_MS              30000

// ═══════════════════════════════════════════════════════════════════════
//  Kategorie 3: Netzwerk / Infrastruktur
// ═══════════════════════════════════════════════════════════════════════

// WOMO_WIFI_DEFAULT_SSID und WOMO_WIFI_DEFAULT_PASS werden aus
// womo_credentials.h eingebunden (siehe oben).

/** Mindestlänge WLAN-Passwort (WPA2-PSK-Passphrase: 8–63 Zeichen, IEEE 802.11i).
 *  Offene Netze sind als ESP32-WLAN nicht zulässig (Display AP-Tab + wifi_config). */
#define WOMO_WIFI_PASS_MIN_LEN              8

/** IP-Adresse des RUTX11 Routers im internen Netz. */
#define WOMO_ROUTER_IP                      "192.168.55.1"

/* ── WLAN-Wiederverbindung ohne Router (schont ESP-NOW) ───────────────────
 * ESP-NOW und WLAN teilen sich das Funkteil. Jeder Verbindungsversuch ohne
 * erreichbaren Router (esp_wifi_connect → Suche über alle Kanäle) holt es für
 * einige Sekunden vom ESP-NOW-Kanal → verlorene Topics, „keine Daten“-Meldungen
 * (beobachtet 2026-12-08 bei ausgeschaltetem RUTX11).
 * Deshalb: nach „Router nicht gefunden“ kein sofortiger Neuversuch. Ist der
 * Kanal des Routers bekannt (letzte Verbindung), wird nur dieser kurz abgesucht
 * und erst bei Treffer verbunden. Die Suche über alle Kanäle (Router mit anderem
 * Kanal, noch nie verbunden) höchstens alle ..._FULL_..._MS. */

/** Abstand der Suche auf dem bekannten Router-Kanal (ms). Display: Takt router_poll_task. */
#define WOMO_WIFI_PROBE_INTERVAL_MS         15000

/** Aktive Scanzeit auf dem einen Kanal (ms). */
#define WOMO_WIFI_PROBE_SCAN_MS             120

/** Mindestabstand der Suche über alle Kanäle, wenn der Router-Kanal bekannt ist (ms). */
#define WOMO_WIFI_FULL_SCAN_KNOWN_MS        (5 * 60 * 1000)

/** Dto., solange seit dem Start noch keine Verbindung bestand (ms). */
#define WOMO_WIFI_FULL_SCAN_UNKNOWN_MS      (2 * 60 * 1000)

// ═══════════════════════════════════════════════════════════════════════
//  Kategorie 4: ESP-NOW Transport (ersetzt RS485)
// ═══════════════════════════════════════════════════════════════════════

/** WiFi-Kanal wenn kein Router verbunden. MUSS auf beiden Boards identisch sein. */
#define WOMO_ESPNOW_CHANNEL_FALLBACK        6

/* ── Sensorboard folgt dem Display (seit 2026-12-18) ──────────────────────
 * ESP-NOW geht nur, wenn beide Boards auf demselben Funkkanal sind. Das Display
 * bestimmt Netz und Kanal: Es schickt im hb "ssid" (leer = kein WLAN) und "ch".
 * Das Sensorboard (network/wifi/sensor_wifi.c)
 *  - verbindet sich mit seinem WLAN nur auf dem Kanal des Displays (Netze aus
 *    mehreren APs gleichen Namens: sonst landen die Boards an verschiedenen APs),
 *  - fragt per wifi_pass_request nach den Zugangsdaten, wenn das Display in einem
 *    anderen Netz ist (z. B. verlorene Quittung beim WLAN-Wechsel),
 *  - sucht das Display auf allen Kanälen, wenn es länger nichts von ihm hört. */

/** Ohne Frame vom Display so lange → Kanalsuche nach dem Display (ms). */
#define WOMO_ESPNOW_SEARCH_AFTER_MS         30000

/** Verweildauer je Kanal bei der Suche (ms); > hb-Takt (2 s), damit ein hb ankommt. */
#define WOMO_ESPNOW_SEARCH_DWELL_MS         2600

/** Pause nach erfolgloser Suche, verdoppelt sich bis zum Maximum (ms). Ohne Display
 *  bleibt das WLAN dazwischen normal verbunden (Web-Dashboard). */
#define WOMO_ESPNOW_SEARCH_BACKOFF_MIN_MS   60000
#define WOMO_ESPNOW_SEARCH_BACKOFF_MAX_MS   (10 * 60 * 1000)

/** Mindestabstand der Zugangsdaten-Anfrage, wenn das Display in einem anderen Netz ist (ms). */
#define WOMO_WIFI_CRED_REQ_INTERVAL_MS      30000

/** Dto. nach wiederholt gescheiterter Anmeldung im eigenen Netz (ms). */
#define WOMO_WIFI_AUTHFAIL_REQ_INTERVAL_MS  (5 * 60 * 1000)

/** Probebetrieb neuer Zugangsdaten: spätestens nach dieser Zeit zurück auf die alten (ms). */
#define WOMO_WIFI_TRIAL_TIMEOUT_MS          45000

/** Hardware-Limit ESP-NOW Payload (Byte). Frames müssen darunter bleiben. */
#define WOMO_ESPNOW_MAX_PAYLOAD             250

/** Empfangs-Queue-Tiefe (Anzahl Frames). */
#define WOMO_ESPNOW_RECV_QUEUE_LEN          16

/* ── Kopplung + Verschlüsselung (E0/E1) ──────────────────────────────────
 * Jedes Board speichert die MAC der Gegenstelle im NVS (Namespace
 * WOMO_ESPNOW_PEER_NVS_NS) und nimmt Nutzdaten nur per verschlüsseltem
 * Unicast von ihr an. Gekoppelt wird über unverschlüsselte Broadcast-Beacons
 * (WOMO_ESPNOW_PAIR_BEACON, Broadcast kann ESP-NOW nicht verschlüsseln),
 * die ein Board nur sendet und annimmt, solange sein Kopplungsfenster offen ist:
 *   - beide: solange keine Gegenstelle gespeichert ist (Erstinbetriebnahme)
 *   - Display: WOMO_ESPNOW_PAIR_WINDOW_MS nach „Sensorboard neu koppeln“
 *   - Sensorboard: solange seit WOMO_ESPNOW_LINK_DEAD_MS nichts von der
 *     Gegenstelle kam (z. B. Display getauscht)
 * Schlüssel WOMO_ESPNOW_PMK/LMK in womo_credentials.h. */

/** Kopplungsfenster am Display nach Tastendruck (ms). */
#define WOMO_ESPNOW_PAIR_WINDOW_MS          60000

/** Ohne Frame der Gegenstelle so lange (ms) → Sensorboard öffnet Kopplung. */
#define WOMO_ESPNOW_LINK_DEAD_MS            10000

/** Sendeintervall der Kopplungs-Beacons (ms). */
#define WOMO_ESPNOW_PAIR_BEACON_MS          1000

/** Inhalt des Kopplungs-Beacons (Broadcast, unverschlüsselt). */
#define WOMO_ESPNOW_PAIR_BEACON             "{\"type\":\"pair\"}"

/** NVS-Namespace/-Key für die MAC der Gegenstelle. */
#define WOMO_ESPNOW_PEER_NVS_NS             "espnow_peer"
#define WOMO_ESPNOW_PEER_NVS_KEY            "mac"

#ifndef WOMO_ESPNOW_PMK
#error "WOMO_ESPNOW_PMK fehlt in womo_credentials.h (siehe womo_credentials.h.example)"
#endif
#ifndef WOMO_ESPNOW_LMK
#error "WOMO_ESPNOW_LMK fehlt in womo_credentials.h (siehe womo_credentials.h.example)"
#endif
_Static_assert(sizeof(WOMO_ESPNOW_PMK) == 17, "WOMO_ESPNOW_PMK muss genau 16 Zeichen haben");
_Static_assert(sizeof(WOMO_ESPNOW_LMK) == 17, "WOMO_ESPNOW_LMK muss genau 16 Zeichen haben");

/* ── OTA-Update (firmware/shared/OTA.md) ─────────────────────────────────
 * PULL von GitHub Releases. Das Display lädt das Manifest und installiert
 * auf Knopfdruck; das Sensorboard lädt sein Image selbst (Kommando
 * ota_start mit Version, Frame-Grenze 250 Byte → URL wird hier gebaut).
 * Release-Tag: "v<version>", Assets: manifest.json, display.bin, sensorboard.bin.
 * Die Images sind signiert, die Prüfung macht esp_https_ota. */
#define WOMO_OTA_RELEASES_URL               "https://github.com/Sharki-66/womo-home-esp32/releases"
#define WOMO_OTA_MANIFEST_URL               WOMO_OTA_RELEASES_URL "/latest/download/manifest.json"
#define WOMO_OTA_IMAGE_URL_FMT              WOMO_OTA_RELEASES_URL "/download/v%s/%s.bin"
#define WOMO_OTA_IMAGE_DISPLAY              "display"
#define WOMO_OTA_IMAGE_SENSORBOARD          "sensorboard"
/** Versionsstring "MAJOR.MINOR.PATCH", max. Länge inkl. '\0'. */
#define WOMO_OTA_VERSION_MAX_LEN            16
/** Display: Manifest prüfen nach dem Boot (sobald Internet) und dann alle 24 h. */
#define WOMO_OTA_CHECK_INTERVAL_MS          (24UL * 60 * 60 * 1000)
/** Abbruch, wenn der Download so lange (ms) keinen Fortschritt macht. */
#define WOMO_OTA_STALL_TIMEOUT_MS           30000
/** Display wartet so lange (ms) auf das Sensorboard-Update (Download + Neustart + erstes cfg). */
#define WOMO_OTA_SB_TIMEOUT_MS              (10UL * 60 * 1000)

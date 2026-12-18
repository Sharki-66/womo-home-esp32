/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * WiFi STA-Modul für das Sensorboard.
 *
 * Verbindet sich als Station mit dem RUTX11 Router.
 * SSID/Passwort werden aus NVS gelesen (Fallback: sensor_config.h Defaults).
 * mDNS registriert den Hostnamen "womo-sensor.local".
 */

/// Initialisiert WiFi-STA (netif, event-loop, NVS-Credentials, mDNS).
/// Startet die Verbindung automatisch.
esp_err_t sensor_wifi_init(void);

/// Stoppt WiFi und gibt Ressourcen frei.
esp_err_t sensor_wifi_deinit(void);

/// Gibt true zurück wenn WiFi verbunden und IP vorhanden.
bool sensor_wifi_is_connected(void);

/// Neue WiFi-Credentials testen: verbindet sofort mit den neuen Daten, ins NVS
/// gehen sie erst nach erfolgreicher Verbindung (GOT_IP). Nach
/// SENSOR_WIFI_RETRY_MAX Fehlversuchen zurück auf die gespeicherten Daten.
/// Gleiche Daten wie im laufenden Test bzw. wie verbunden → keine Aktion.
/// ssid/pass dürfen NULL sein (dann wird der jeweilige Wert nicht geändert).
esp_err_t sensor_wifi_set_credentials(const char *ssid, const char *pass);

/// true, solange neue Credentials getestet werden (noch nicht im NVS).
bool sensor_wifi_is_trial_active(void);

/// Netz und Funkkanal des Displays aus dessen hb (ssid "" = Display ohne WLAN).
/// Das Sensorboard folgt: verbindet nur auf diesem Kanal, holt bei anderem Netz
/// die Zugangsdaten (wifi_pass_request). Aus dem ESP-NOW-RX-Task, setzt nur Merker.
void sensor_wifi_display_info(uint8_t ch, const char *ssid);

/// Verbindung zum Display für die Kanalsuche: Zeitpunkt des letzten Frames
/// (esp_timer, us; 0 = nie), Display gekoppelt?, „beschäftigt“ (z. B. OTA → keine Suche).
void sensor_wifi_set_link_fns(int64_t (*last_rx_us)(void), bool (*peer_known)(void), bool (*busy)(void));

/// Ohne WLAN-Verbindung: Funkteil auf den ESP-NOW-Kanal setzen (Kanal der letzten
/// Verbindung aus NVS, sonst WOMO_ESPNOW_CHANNEL_FALLBACK). Verbunden: nichts tun.
void sensor_wifi_park_channel(void);

/// Eco-Modus: Verbindung zum Router trennen (true) bzw. wieder aufbauen (false).
/// Während der Pause keine Reconnects; der Kanal bleibt für ESP-NOW stehen.
void sensor_wifi_set_paused(bool paused);
bool sensor_wifi_is_paused(void);

/// Callback-Typ: wird aufgerufen wenn WiFi nach max. Retries nicht verbinden kann.
/// Nutzbar z.B. um per ESP-NOW das Passwort beim Display anzufragen.
typedef void (*sensor_wifi_auth_fail_cb_t)(void);

/// Registriert den Auth-Failure-Callback (nur einer, überschreibbar).
void sensor_wifi_set_auth_fail_cb(sensor_wifi_auth_fail_cb_t cb);

/// Liefert die aktuelle IP-Adresse als String (z.B. "192.168.1.120").
/// Gibt leeren String zurück wenn nicht verbunden.
const char *sensor_wifi_get_ip_str(void);

/// Liefert SSID und RSSI des verbundenen APs.
/// ssid_out: Buffer min. 33 Byte. rssi_out: RSSI-Wert (negativ). 
/// Gibt true zurück wenn verbunden, sonst false (Puffer werden auf 0/"" gesetzt).
bool sensor_wifi_get_ap_info(char *ssid_out, size_t ssid_len, int8_t *rssi_out);

#ifdef __cplusplus
}
#endif

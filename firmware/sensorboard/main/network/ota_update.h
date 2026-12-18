/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * ota_update.h – Firmware-Update des Sensorboards per HTTPS (GitHub Release).
 * Angestoßen vom Display (cmd "ota_start"), Fortschritt als Topic "ota".
 * Ablauf und Signatur: firmware/shared/OTA.md
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

typedef enum {
    OTA_UPD_IDLE = 0,
    OTA_UPD_RUNNING,    /* Download + Schreiben läuft */
    OTA_UPD_DONE,       /* geprüft, Neustart folgt */
    OTA_UPD_ERROR,
} ota_upd_state_t;

typedef struct {
    ota_upd_state_t state;
    int  pct;           /* 0–100, -1 = Größe unbekannt */
    char err[24];       /* kurzer Fehlercode, z. B. "no_wifi", "http", "verify" */
} ota_upd_status_t;

/* Nach dem Boot: Läuft ein frisch per OTA installiertes Image, das noch nicht
 * bestätigt ist, startet ein Timer. Ohne Bestätigung → Neustart → Rollback. */
void ota_update_boot_check(void);

/* Laufendes Image für gültig erklären (nach dem ersten Frame vom Display). */
void ota_update_confirm(void);

/* Update auf die angegebene Version starten (asynchron, eigener Task). */
esp_err_t ota_update_start(const char *version);

/* Aktueller Stand; true, wenn sich seit dem letzten Aufruf etwas geändert hat. */
bool ota_update_poll(ota_upd_status_t *out);

/* true, solange ein Update läuft oder der Neustart danach aussteht
 * (sensor_wifi: dann keine Kanalsuche, die die WLAN-Verbindung trennt). */
bool ota_update_is_busy(void);

/* Eigene Firmware-Version (PROJECT_VER). */
const char *ota_update_running_version(void);

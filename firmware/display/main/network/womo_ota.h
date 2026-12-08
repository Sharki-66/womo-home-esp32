/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_ota.h – Firmware-Update von Display und Sensorboard (PULL von GitHub).
 *
 * Prüfen: Task mit PSRAM-Stack lädt manifest.json des neuesten Releases
 * (nach dem Boot, dann alle WOMO_OTA_CHECK_INTERVAL_MS oder auf Knopfdruck).
 * Installieren: Task mit internem Stack (schreibt Flash) – erst das
 * Sensorboard (cmd ota_start, lädt selbst), dann das Display, Neustart.
 * Ablauf, Signatur, Release: firmware/shared/OTA.md
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "womo_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Hinweis vor dem Display-Download. Danach ist das Licht bis zum Neustart aus:
 * Beim Flash-Schreiben ist der Cache gesperrt, der RGB-Bounce-Interrupt kommt nicht an
 * die Bildspeicher im PSRAM → Bild zittert/verrutscht über den ganzen Download. */
#define WOMO_OTA_DARK_NOTICE_MS 4000

typedef enum {
    WOMO_OTA_IDLE = 0,
    WOMO_OTA_CHECKING,      /* Manifest wird geladen */
    WOMO_OTA_SB,            /* Sensorboard lädt (pct) */
    WOMO_OTA_SB_RESTART,    /* Sensorboard startet neu, warten auf neue Version im cfg */
    WOMO_OTA_DISPLAY_PREP,  /* Hinweis „Bildschirm bleibt dunkel“, WOMO_OTA_DARK_NOTICE_MS lang */
    WOMO_OTA_DISPLAY,       /* Display lädt (pct); main.c schaltet dafür das Licht aus */
    WOMO_OTA_DONE,          /* fertig; Display startet neu, falls es selbst aktualisiert wurde */
    WOMO_OTA_ERROR,
} womo_ota_phase_t;

typedef enum {
    WOMO_OTA_ERR_NONE = 0,
    WOMO_OTA_ERR_CHECK,     /* Manifest nicht ladbar (detail: esp_err bzw. HTTP-Code) */
    WOMO_OTA_ERR_NO_WIFI,   /* Display nicht mit dem Router verbunden */
    WOMO_OTA_ERR_TIME,      /* Uhrzeit ungültig → TLS-Zertifikate nicht prüfbar */
    WOMO_OTA_ERR_SB_LINK,   /* Sensorboard antwortet nicht / meldet keine Version */
    WOMO_OTA_ERR_SB,        /* Sensorboard meldet Fehler (sb_err) */
    WOMO_OTA_ERR_SB_TIMEOUT,/* Sensorboard kam nicht mit der neuen Version zurück (Rollback?) */
    WOMO_OTA_ERR_DOWNLOAD,  /* Display-Download abgebrochen */
    WOMO_OTA_ERR_VERIFY,    /* Image ungültig (Signatur/Prüfsumme) */
    WOMO_OTA_ERR_NO_MEM,
} womo_ota_err_t;

typedef struct {
    womo_ota_phase_t phase;
    womo_ota_err_t   err;
    int   pct;                                  /* Fortschritt der aktuellen Phase, -1 = unbekannt */
    char  sb_err[24];                           /* Fehlercode des Sensorboards bei ERR_SB */
    char  detail[40];                           /* technischer Grund (esp_err-Name, HTTP-Code) */
    bool  checked;                              /* Manifest mindestens einmal geladen */
    char  latest[WOMO_OTA_VERSION_MAX_LEN];     /* Version im Manifest ("" = unbekannt) */
} womo_ota_status_t;

/* Prüf-Task starten (nach womo_http_mutex_init) */
esp_err_t womo_ota_init(void);

/* Manifest sofort neu laden (Button „Nach Updates suchen“) */
void womo_ota_check_now(void);

/* Neuere Version für Display oder Sensorboard vorhanden (Hinweis-Punkt) */
bool womo_ota_update_available(void);

void womo_ota_get_status(womo_ota_status_t *out);

/* Installation starten; ESP_ERR_INVALID_STATE, wenn nichts zu tun ist oder schon läuft */
esp_err_t womo_ota_install(void);

/* Laufendes Image nach erfolgreichem Start bestätigen (sonst Rollback beim nächsten Neustart) */
void womo_ota_confirm(void);

/* Eigene Firmware-Version (PROJECT_VER aus firmware/VERSION) */
const char *womo_ota_running_version(void);

#ifdef __cplusplus
}
#endif

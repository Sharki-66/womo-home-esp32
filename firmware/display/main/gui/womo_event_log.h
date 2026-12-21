/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_event_log.h – Protokoll der Warn-/Alarmmeldungen
 *
 * RAM-Ringpuffer (neueste WOMO_EVT_RAM_MAX Einträge, Anzeige im Fenster
 * „Meldungen“, langer Druck auf die Statuszeile) plus Datei auf der SD-Karte
 * (/sdcard/logs/meldungen.csv, eine Zeile je Ereignis, ab 1 MB nach
 * meldungen.1.csv umbenannt). Die SD wird asynchron eingebunden: Ereignisse vor
 * dem Einbinden bleiben im RAM und werden danach geschrieben, die letzten
 * Einträge aus der Datei werden einmal geladen. Ohne SD nur RAM.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WOMO_EVT_RAM_MAX     200
#define WOMO_EVT_SRC_LEN     20
#define WOMO_EVT_TEXT_LEN    40

typedef enum {
    WOMO_EVT_RAISE = 0,   /* Warnung/Alarm kommt */
    WOMO_EVT_ESCALATE,    /* Warnung → Alarm */
    WOMO_EVT_ACK,         /* quittiert */
    WOMO_EVT_CLEAR,       /* wieder OK (nach Entprellung) */
    WOMO_EVT_BOOT,        /* Display gestartet (Text = Startgrund) */
    WOMO_EVT_TYPE_COUNT
} womo_evt_type_t;

typedef struct {
    int64_t  epoch;                     /* Unix-Zeit in s, 0 = Uhrzeit unbekannt */
    uint32_t uptime_s;                  /* Laufzeit seit Start (falls epoch 0) */
    uint8_t  type;                      /* womo_evt_type_t */
    uint8_t  level;                     /* womo_status_level_t */
    char     src[WOMO_EVT_SRC_LEN];     /* Quelle, z. B. „Gas“ */
    char     text[WOMO_EVT_TEXT_LEN];   /* Grund mit Wert, z. B. „Gas Vorne 8%“ */
} womo_evt_t;

/* Einmal beim Start (vor dem ersten Ereignis). Startet den SD-Schreib-Task. */
void womo_event_log_init(void);

/* Ereignis anhängen (aus dem LVGL-Task). Zeit wird hier gesetzt. */
void womo_event_log_add(womo_evt_type_t type, uint8_t level, const char *src, const char *text);

/* Anzahl im RAM und Eintrag idx (0 = neuester). */
size_t womo_event_log_count(void);
bool womo_event_log_get(size_t idx, womo_evt_t *out);

/* Alles löschen (RAM und Datei). */
void womo_event_log_clear(void);

/* true, sobald die Datei auf der SD-Karte genutzt wird. */
bool womo_event_log_sd_ok(void);

#ifdef __cplusplus
}
#endif

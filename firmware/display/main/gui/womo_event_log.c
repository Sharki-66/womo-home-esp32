/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_event_log.c – Protokoll der Warn-/Alarmmeldungen (RAM + SD-Karte)
 *
 * Dateiformat (/sdcard/logs/meldungen.csv), eine Zeile je Ereignis:
 *   epoch;uptime_s;type;level;src;text
 * ';' und Zeilenumbrüche in src/text werden beim Schreiben ersetzt.
 */
#include "womo_event_log.h"

#include "storage/womo_sd.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static const char *TAG = "event_log";

#define LOG_DIR        WOMO_SD_MOUNT_POINT "/logs"
#define LOG_FILE       LOG_DIR "/meldungen.csv"
#define LOG_FILE_OLD   LOG_DIR "/meldungen.1.csv"
#define LOG_MAX_BYTES  (1024 * 1024)
#define LOG_TAIL_BYTES (WOMO_EVT_RAM_MAX * 96)   /* großzügig für 200 Zeilen */
#define SD_WAIT_MS     120000                     /* so lange auf das Einbinden warten */
#define QUEUE_LEN      32

typedef enum { CMD_WRITE = 0, CMD_CLEAR } cmd_t;
typedef struct {
    cmd_t      cmd;
    womo_evt_t evt;
} queue_item_t;

static womo_evt_t       *s_ring = NULL;   /* PSRAM, Ringpuffer */
static size_t            s_head = 0;      /* nächster Schreibplatz */
static size_t            s_count = 0;
static SemaphoreHandle_t s_lock = NULL;
static QueueHandle_t     s_queue = NULL;
static volatile bool     s_sd_ok = false;

/* ── Ring (unter s_lock) ─────────────────────────────────── */

static void ring_push(const womo_evt_t *e)
{
    s_ring[s_head] = *e;
    s_head = (s_head + 1) % WOMO_EVT_RAM_MAX;
    if (s_count < WOMO_EVT_RAM_MAX) s_count++;
}

/* Ältere Einträge (aus der Datei) vor die vorhandenen setzen. */
static void ring_prepend(const womo_evt_t *older, size_t n)
{
    size_t keep = s_count;
    womo_evt_t *tmp = heap_caps_calloc(keep ? keep : 1, sizeof(womo_evt_t), MALLOC_CAP_SPIRAM);
    if (!tmp) return;
    for (size_t i = 0; i < keep; i++) {   /* vorhandene, älteste zuerst */
        tmp[i] = s_ring[(s_head + WOMO_EVT_RAM_MAX - keep + i) % WOMO_EVT_RAM_MAX];
    }
    s_head = 0;
    s_count = 0;
    size_t room = WOMO_EVT_RAM_MAX > keep ? WOMO_EVT_RAM_MAX - keep : 0;
    size_t from = n > room ? n - room : 0;
    for (size_t i = from; i < n; i++) ring_push(&older[i]);
    for (size_t i = 0; i < keep; i++) ring_push(&tmp[i]);
    heap_caps_free(tmp);
}

/* ── Datei (nur im Schreib-Task) ─────────────────────────── */

static void sanitize(char *s)
{
    for (; *s; s++) {
        if (*s == ';' || *s == '\n' || *s == '\r') *s = ',';
    }
}

static void file_append(const womo_evt_t *e)
{
    struct stat st;
    if (stat(LOG_FILE, &st) == 0 && st.st_size > LOG_MAX_BYTES) {
        remove(LOG_FILE_OLD);
        rename(LOG_FILE, LOG_FILE_OLD);
        ESP_LOGI(TAG, "Protokoll über 1 MB – nach meldungen.1.csv umbenannt");
    }
    FILE *f = fopen(LOG_FILE, "a");
    if (!f) {
        ESP_LOGW(TAG, "%s nicht beschreibbar (errno %d)", LOG_FILE, errno);
        return;
    }
    womo_evt_t c = *e;
    sanitize(c.src);
    sanitize(c.text);
    fprintf(f, "%lld;%lu;%u;%u;%s;%s\n", (long long)c.epoch, (unsigned long)c.uptime_s,
            c.type, c.level, c.src, c.text);
    fclose(f);
}

static bool parse_line(char *line, womo_evt_t *e)
{
    char *f[6];
    char *p = line;
    for (int i = 0; i < 5; i++) {     /* fünf ';' trennen sechs Felder */
        f[i] = p;
        char *sc = strchr(p, ';');
        if (!sc) return false;
        *sc = '\0';
        p = sc + 1;
    }
    f[5] = p;
    char *nl = strpbrk(f[5], "\r\n");
    if (nl) *nl = '\0';
    memset(e, 0, sizeof(*e));
    e->epoch    = strtoll(f[0], NULL, 10);
    e->uptime_s = (uint32_t)strtoul(f[1], NULL, 10);
    e->type     = (uint8_t)atoi(f[2]);
    e->level    = (uint8_t)atoi(f[3]);
    if (e->type >= WOMO_EVT_TYPE_COUNT) return false;
    strlcpy(e->src, f[4], sizeof(e->src));
    strlcpy(e->text, f[5], sizeof(e->text));
    return true;
}

/* Letzte Einträge der Datei laden (älteste zuerst) und vor den RAM-Inhalt setzen. */
static void file_load_tail(void)
{
    FILE *f = fopen(LOG_FILE, "r");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    long start = size > LOG_TAIL_BYTES ? size - LOG_TAIL_BYTES : 0;
    fseek(f, start, SEEK_SET);

    womo_evt_t *buf = heap_caps_calloc(WOMO_EVT_RAM_MAX, sizeof(womo_evt_t), MALLOC_CAP_SPIRAM);
    char *line = heap_caps_malloc(256, MALLOC_CAP_SPIRAM);
    size_t n = 0;
    if (buf && line) {
        if (start > 0) fgets(line, 256, f);   /* angeschnittene erste Zeile verwerfen */
        while (fgets(line, 256, f)) {
            womo_evt_t e;
            if (!parse_line(line, &e)) continue;
            if (n == WOMO_EVT_RAM_MAX) {      /* nur die letzten behalten */
                memmove(buf, buf + 1, (WOMO_EVT_RAM_MAX - 1) * sizeof(womo_evt_t));
                n--;
            }
            buf[n++] = e;
        }
        xSemaphoreTake(s_lock, portMAX_DELAY);
        ring_prepend(buf, n);
        xSemaphoreGive(s_lock);
        ESP_LOGI(TAG, "%u Meldungen aus %s geladen", (unsigned)n, LOG_FILE);
    }
    heap_caps_free(line);
    heap_caps_free(buf);
    fclose(f);
}

static void writer_task(void *arg)
{
    (void)arg;
    /* Auf das Einbinden der SD warten (läuft verzögert in einem eigenen Task) */
    int64_t t0 = esp_timer_get_time();
    while (!womo_sd_is_mounted() && (esp_timer_get_time() - t0) < (int64_t)SD_WAIT_MS * 1000) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    if (womo_sd_is_mounted()) {
        mkdir(LOG_DIR, 0777);   /* existiert evtl. schon */
        file_load_tail();
        s_sd_ok = true;
    } else {
        ESP_LOGW(TAG, "Keine SD-Karte – Meldungen nur im RAM");
    }

    queue_item_t it;
    for (;;) {
        if (xQueueReceive(s_queue, &it, portMAX_DELAY) != pdTRUE) continue;
        if (!s_sd_ok) continue;
        if (it.cmd == CMD_CLEAR) {
            FILE *f = fopen(LOG_FILE, "w");
            if (f) fclose(f);
            remove(LOG_FILE_OLD);
        } else {
            file_append(&it.evt);
        }
    }
}

/* ── Öffentliche API ─────────────────────────────────────── */

void womo_event_log_init(void)
{
    if (s_ring) return;
    s_ring  = heap_caps_calloc(WOMO_EVT_RAM_MAX, sizeof(womo_evt_t), MALLOC_CAP_SPIRAM);
    s_lock  = xSemaphoreCreateMutex();
    s_queue = xQueueCreate(QUEUE_LEN, sizeof(queue_item_t));
    if (!s_ring || !s_lock || !s_queue) {
        ESP_LOGE(TAG, "Kein Speicher für das Meldungsprotokoll");
        return;
    }
    /* Interner Stack: FATFS/SPI-SD aus einem Task mit PSRAM-Stack vermeiden */
    if (xTaskCreate(writer_task, "evt_log", 4096, NULL, 2, NULL) != pdPASS) {
        ESP_LOGW(TAG, "Schreib-Task nicht gestartet – nur RAM");
    }
}

void womo_event_log_add(womo_evt_type_t type, uint8_t level, const char *src, const char *text)
{
    if (!s_ring) return;
    womo_evt_t e = {0};
    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    e.epoch    = (tm_now.tm_year + 1900 >= 2024) ? (int64_t)now : 0;
    e.uptime_s = (uint32_t)(esp_timer_get_time() / 1000000);
    e.type     = (uint8_t)type;
    e.level    = level;
    strlcpy(e.src, src ? src : "", sizeof(e.src));
    strlcpy(e.text, text ? text : "", sizeof(e.text));

    xSemaphoreTake(s_lock, portMAX_DELAY);
    ring_push(&e);
    xSemaphoreGive(s_lock);

    queue_item_t it = { .cmd = CMD_WRITE, .evt = e };
    if (xQueueSend(s_queue, &it, 0) != pdTRUE) {
        ESP_LOGW(TAG, "Schreib-Warteschlange voll – Eintrag nur im RAM");
    }
}

size_t womo_event_log_count(void)
{
    if (!s_ring) return 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    size_t n = s_count;
    xSemaphoreGive(s_lock);
    return n;
}

bool womo_event_log_get(size_t idx, womo_evt_t *out)
{
    if (!s_ring || !out) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = idx < s_count;
    if (ok) *out = s_ring[(s_head + WOMO_EVT_RAM_MAX - 1 - idx) % WOMO_EVT_RAM_MAX];
    xSemaphoreGive(s_lock);
    return ok;
}

void womo_event_log_clear(void)
{
    if (!s_ring) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_head = 0;
    s_count = 0;
    xSemaphoreGive(s_lock);
    queue_item_t it = { .cmd = CMD_CLEAR };
    xQueueSend(s_queue, &it, 0);
    ESP_LOGI(TAG, "Meldungsprotokoll gelöscht");
}

bool womo_event_log_sd_ok(void)
{
    return s_sd_ok;
}

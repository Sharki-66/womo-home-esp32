/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_gas_log.c – VORÜBERGEHEND, siehe womo_gas_log.h
 *
 * Eine Zeile bei jeder Änderung von Gewicht oder Status, sonst alle 5 min.
 * Leeres Feld = kein gültiger Wert. Neigung im Eco-Modus eingefroren (BNO055 schläft).
 */
#include "womo_gas_log.h"

#include "sensorboard/womo_sensorboard.h"
#include "storage/womo_sd.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>

static const char *TAG = "gas_log";

#define LOG_DIR       WOMO_SD_MOUNT_POINT "/logs"
#define LOG_FILE      LOG_DIR "/gas.csv"
#define LOG_MAX_BYTES (4 * 1024 * 1024)             /* danach nicht weiter schreiben */
#define POLL_MS       10000
#define PERIOD_US     (5LL * 60 * 1000 * 1000)
#define STALE_US      (3LL * 60 * 1000 * 1000)      /* gas-Topic: 10 s, Eco 60 s */

static void put_num(FILE *f, bool valid, float v)
{
    if (valid) fprintf(f, ";%.2f", (double)v);
    else       fputc(';', f);
}

/* true = Zeile geschrieben */
static bool write_line(const womo_sensor_data_t *d)
{
    struct stat st;
    const bool exists = (stat(LOG_FILE, &st) == 0 && st.st_size > 0);
    if (exists && st.st_size > LOG_MAX_BYTES) return false;
    FILE *f = fopen(LOG_FILE, "a");
    if (!f) {
        ESP_LOGW(TAG, "%s nicht beschreibbar (errno %d)", LOG_FILE, errno);
        return false;
    }
    if (!exists) {
        fputs("epoch;uptime_s;a_kg;b_kg;active;sw;leak;rate1h;rate2h;t_out;t_in;roll;pitch;batt_a_mv;batt_b_mv\n", f);
    }
    const time_t now = time(NULL);
    fprintf(f, "%lld;%lld", now > 1704067200 ? (long long)now : 0LL,   /* vor 2024 = Uhrzeit fehlt */
            (long long)(esp_timer_get_time() / 1000000));
    put_num(f, !d->hx711.nc && !d->gas.nc_a, d->hx711.weight_a_kg);
    put_num(f, !d->hx711.nc && !d->gas.nc_b, d->hx711.weight_b_kg);
    fprintf(f, ";%d;%d;%d;%.4f;%.4f", d->gas.active_idx, d->gas.switched, d->gas.leak,
            (double)d->gas.rate_kgph_1h, (double)d->gas.rate_kgph_2h);
    put_num(f, d->bme680.valid, d->bme680.temperature_c);
    put_num(f, d->bme680_indoor.valid, d->bme680_indoor.temperature_c);
    put_num(f, d->bno.valid, d->bno.roll_deg);
    put_num(f, d->bno.valid, d->bno.pitch_deg);
    for (int i = 0; i < 2; i++) {
        if (d->hx711.bee[i].present && d->hx711.bee[i].batt_valid) fprintf(f, ";%u", (unsigned)d->hx711.bee[i].batt_mv);
        else fputc(';', f);
    }
    fputc('\n', f);
    return fclose(f) == 0;
}

static void gas_log_task(void *arg)
{
    (void)arg;
    static womo_sensor_data_t d;      /* groß, nicht auf den Stack */
    float   last_a = 0.0f, last_b = 0.0f;
    int     last_state = -1;
    int64_t last_us = 0;

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        if (!womo_sd_is_mounted() || !womo_sensorboard_get_latest_data(&d)) continue;
        const int64_t now_us = esp_timer_get_time();
        if (!d.gas.valid || !d.hx711.valid || d.gas_topic_rx_us == 0 ||
            now_us - d.gas_topic_rx_us > STALE_US) continue;

        const int state = (d.gas.active_idx + 1) | (d.gas.switched << 4) | (d.gas.leak << 5) |
                          (d.gas.nc_a << 6) | (d.gas.nc_b << 7);
        if (last_us != 0 && now_us - last_us < PERIOD_US && state == last_state &&
            d.hx711.weight_a_kg == last_a && d.hx711.weight_b_kg == last_b) continue;

        mkdir(LOG_DIR, 0777);          /* existiert evtl. schon */
        if (write_line(&d) && last_us == 0) ESP_LOGI(TAG, "Schreibe %s", LOG_FILE);
        /* auch nach einem Fehler merken: nächster Versuch bei Änderung oder in 5 min */
        last_a = d.hx711.weight_a_kg;
        last_b = d.hx711.weight_b_kg;
        last_state = state;
        last_us = now_us;
    }
}

void womo_gas_log_init(void)
{
    /* Interner Stack wie evt_log: FATFS/SPI-SD nicht aus einem PSRAM-Stack */
    if (xTaskCreate(gas_log_task, "gas_log", 5120, NULL, 1, NULL) != pdPASS) {
        ESP_LOGW(TAG, "Task nicht gestartet");
    }
}

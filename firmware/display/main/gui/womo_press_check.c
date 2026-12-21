/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_press_check.c – Plausibilitätsprüfung zweier Luftdrucksensoren
 * (gelernter Versatz, Abweichung > WOMO_PRESS_DEV_HPA über WOMO_PRESS_ALARM_MIN)
 */
#include "womo_press_check.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>

static const char *TAG = "press_check";

#define NVS_NS            "womo_press"
#define SAVE_EVERY_MIN    30

static float    s_offset = 0.0f;    /* gelernter Abstand innen − außen (hPa) */
static uint32_t s_n = 0;            /* Anzahl gelernter Minutenwerte */
static uint32_t s_bad_min = 0;      /* aufeinanderfolgende Minuten mit Abweichung */
static int64_t  s_next_us = 0;      /* nächster Minutenwert */
static uint32_t s_since_save = 0;
static bool     s_dirty = false;
static bool     s_alarm = false;
static float    s_last_in = 0.0f, s_last_out = 0.0f;

static void save(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_i32(h, "off_x1000", (int32_t)lroundf(s_offset * 1000.0f));
    nvs_set_u32(h, "n", s_n);
    nvs_commit(h);
    nvs_close(h);
    s_dirty = false;
    s_since_save = 0;
}

void womo_press_check_init(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
    int32_t off = 0;
    uint32_t n = 0;
    if (nvs_get_i32(h, "off_x1000", &off) == ESP_OK && nvs_get_u32(h, "n", &n) == ESP_OK) {
        s_offset = off / 1000.0f;
        s_n = n;
        ESP_LOGI(TAG, "Druck-Versatz aus NVS: %.3f hPa (%lu Minutenwerte)", s_offset, (unsigned long)s_n);
    }
    nvs_close(h);
}

void womo_press_check_reset(void)
{
    s_offset = 0.0f;
    s_n = 0;
    s_bad_min = 0;
    s_alarm = false;
    save();
    ESP_LOGW(TAG, "Druck-Versatz verworfen, wird neu gelernt");
}

static bool plausible(float hpa)
{
    return hpa > 800.0f && hpa < 1100.0f;
}

bool womo_press_check_update(bool in_ok, float in_hpa, bool out_ok, float out_hpa,
                             char *reason, size_t reason_len)
{
    const int64_t now = esp_timer_get_time();
    const bool both = in_ok && out_ok && plausible(in_hpa) && plausible(out_hpa);

    if (!both) {
        /* Ohne zwei echte Drucksensoren keine Prüfung (Zähler zurück) */
        s_bad_min = 0;
        s_alarm = false;
        return false;
    }

    if (now >= s_next_us) {   /* einmal pro Minute auswerten */
        s_next_us = now + 60LL * 1000000LL;
        const float diff = in_hpa - out_hpa;
        const bool learned = s_n >= WOMO_PRESS_LEARN_MIN;
        static bool s_first_logged = false;
        if (!s_first_logged) {   /* einmal je Start: Prüfung aktiv, mit Werten */
            s_first_logged = true;
            ESP_LOGI(TAG, "Druckvergleich aktiv: innen %.2f, außen %.2f, Abstand %.2f hPa "
                          "(Versatz %.2f, %lu/%u Minuten gelernt)",
                     in_hpa, out_hpa, diff, s_offset, (unsigned long)s_n, WOMO_PRESS_LEARN_MIN);
        }
        bool bad;
        if (learned) {
            bad = fabsf(diff - s_offset) > WOMO_PRESS_DEV_HPA;
        } else {
            bad = fabsf(diff) > WOMO_PRESS_ABS_HPA;
        }

        /* Lernen nur mit unauffälligen Werten (einen Fehler nicht „weglernen“) */
        if (!bad) {
            uint32_t k = (s_n + 1 < WOMO_PRESS_TAU_MIN) ? s_n + 1 : WOMO_PRESS_TAU_MIN;
            s_offset += (diff - s_offset) / (float)k;
            if (s_n < UINT32_MAX) s_n++;
            s_dirty = true;
            if (s_n == WOMO_PRESS_LEARN_MIN) {
                ESP_LOGI(TAG, "Druck-Versatz gelernt: %.3f hPa", s_offset);
            }
        }
        s_bad_min = bad ? s_bad_min + 1 : 0;
        s_last_in = in_hpa;
        s_last_out = out_hpa;

        bool alarm = s_bad_min >= WOMO_PRESS_ALARM_MIN;
        if (alarm != s_alarm) {
            s_alarm = alarm;
            if (alarm) {
                ESP_LOGW(TAG, "Drucksensoren weichen ab: innen %.2f, außen %.2f, Abstand %.2f (gelernt %.2f, %s)",
                         in_hpa, out_hpa, diff, s_offset, learned ? "gelernt" : "noch nicht gelernt");
            } else {
                ESP_LOGI(TAG, "Drucksensoren wieder plausibel");
            }
        }

        if (++s_since_save >= SAVE_EVERY_MIN && s_dirty) save();
    }

    if (s_alarm && reason && reason_len) {
        snprintf(reason, reason_len, "Druck %.1f/%.1f", s_last_in, s_last_out);
    }
    return s_alarm;
}

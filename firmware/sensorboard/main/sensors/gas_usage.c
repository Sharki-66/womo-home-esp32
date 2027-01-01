/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#include "gas_usage.h"
#include "sensor_config.h"

#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <string.h>

#define HOUR_SLOTS (GAS_USAGE_HOURS + 1)

static_assert(sizeof(gas_usage_nvs_t) == 128, "NVS-Blob gas2: Größe muss gleich bleiben");
static_assert(offsetof(gas_usage_nvs_t, selected) == 122 && offsetof(gas_usage_nvs_t, fmt) == 125,
              "NVS-Blob gas2: Lage von selected/fmt muss gleich bleiben");

void gas_usage_init(gas_usage_t *u)
{
    memset(u, 0, sizeof(*u));
    u->selected = -1;
}

void gas_usage_reset_bottle(gas_usage_t *u, int i)
{
    memset(&u->b[i], 0, sizeof(u->b[i]));
}

void gas_usage_select(gas_usage_t *u, int i)
{
    if (i < 0 || i > 1 || u->selected == i) return;
    u->selected = i;
    gas_usage_reset_bottle(u, i);   // die unbenutzte Zeit davor gehört nicht in den Durchschnitt
}

// Platz für n neue Werte vorn, 0 = kein Wert
static void shift(float *v, int len, int n)
{
    if (n > len) n = len;
    memmove(v + n, v, (size_t)(len - n) * sizeof(v[0]));
    memset(v, 0, (size_t)n * sizeof(v[0]));
}

// Median der Einzelwerte; 0, wenn weniger als die Hälfte vorliegt
static float smoothed(const gas_usage_bottle_t *b)
{
    float s[GAS_USAGE_SAMPLES];
    int n = 0;
    for (int i = 0; i < GAS_USAGE_SAMPLES; i++) {
        const float kg = b->sample[i];
        if (kg <= 0.0f) continue;
        int k = n++;
        for (; k > 0 && s[k - 1] > kg; k--) s[k] = s[k - 1];
        s[k] = kg;
    }
    if (n < GAS_USAGE_SAMPLES / 2) return 0.0f;
    return (n % 2) ? s[n / 2] : (s[n / 2 - 1] + s[n / 2]) / 2.0f;
}

// Aktuelles geglättetes Gewicht und seine Zeit; nach einem Neustart zunächst der letzte Stundenwert
static float current(const gas_usage_t *u, int i, double *t)
{
    const float kg = smoothed(&u->b[i]);
    if (kg > 0.0f) {
        *t = u->sample_t;
        return kg;
    }
    for (int k = 0; u->hour_valid && k < HOUR_SLOTS; k++) {
        if (u->b[i].hour[k] > 0.0f) {
            *t = u->hour_t - k * 3600.0;
            return u->b[i].hour[k];
        }
    }
    return 0.0f;
}

// Sprung gegen den letzten Stundenwert: Flasche getauscht oder etwas abgestellt, kein Verbrauch
static bool jumped(const gas_usage_t *u, int i, float kg, double now)
{
    for (int k = 0; u->hour_valid && k < HOUR_SLOTS; k++) {
        const float old = u->b[i].hour[k];
        if (old <= 0.0f) continue;
        const double hours = fmax(1.0, (now - u->hour_t) / 3600.0 + k);
        const double diff  = kg - old;
        return diff >= SENSOR_GAS_JUMP_KG ||
               (-diff >= SENSOR_GAS_JUMP_KG && -diff / hours > SENSOR_GAS_JUMP_RATE_KGPH);
    }
    return false;
}

bool gas_usage_update(gas_usage_t *u, const gas_usage_in_t in[2], double now)
{
    if (u->started && now - u->sample_t < GAS_USAGE_SAMPLE_S) return false;
    u->started  = true;
    u->sample_t = now;

    bool  dirty = false;
    float kg[2];
    for (int i = 0; i < 2; i++) {
        shift(u->b[i].sample, GAS_USAGE_SAMPLES, 1);
        if (in[i].ok) u->b[i].sample[0] = (float)in[i].kg;
        kg[i] = smoothed(&u->b[i]);
        if (kg[i] > 0.0f && jumped(u, i, kg[i], now)) {
            gas_usage_reset_bottle(u, i);
            kg[i] = 0.0f;
            dirty = true;
        }
    }

    // Stundenwerte; nach einer Ausschalt-Lücke bleiben die Plätze dazwischen leer
    int n = HOUR_SLOTS;
    if (u->hour_valid) {
        const double hours = (now - u->hour_t) / 3600.0;
        if (hours < 1.0) return dirty;
        n = (hours < HOUR_SLOTS) ? (int)(hours + 0.5) : HOUR_SLOTS;
    }
    if (kg[0] <= 0.0f && kg[1] <= 0.0f) return dirty;   // erste Stunde nach dem Start: noch nichts geglättet
    for (int i = 0; i < 2; i++) {
        shift(u->b[i].hour, HOUR_SLOTS, n);
        u->b[i].hour[0] = kg[i];
    }
    u->hour_valid = true;
    u->hour_t = now;
    return true;
}

bool gas_usage_rate(const gas_usage_t *u, int i, double now, double *rate)
{
    *rate = 0.0;
    if (i < 0 || i > 1 || !u->hour_valid) return false;
    double t = 0.0;
    const float cur = current(u, i, &t);
    if (cur <= 0.0f || now - t > GAS_USAGE_MIN_HOURS * 3600.0) return false;   // Stand zu alt

    // Ältester Stundenwert innerhalb des Zeitraums
    for (int k = GAS_USAGE_HOURS; k >= 0; k--) {
        const float old = u->b[i].hour[k];
        if (old <= 0.0f) continue;
        const double hours = (t - u->hour_t) / 3600.0 + k;
        if (hours > GAS_USAGE_HOURS + 0.5) continue;
        if (hours < GAS_USAGE_MIN_HOURS) return false;
        *rate = fmax(0.0, (old - cur) / hours);
        return true;
    }
    return false;
}

void gas_usage_export(const gas_usage_t *u, double now, double epoch_now, gas_usage_nvs_t *out)
{
    memset(out, 0, sizeof(*out));
    out->fmt      = GAS_USAGE_NVS_FMT;
    out->selected = (int8_t)u->selected;
    if (epoch_now <= 0.0 || !u->hour_valid) return;   // ohne Uhrzeit nur die gewählte Flasche
    out->hour_e = u->hour_t + (epoch_now - now);
    for (int i = 0; i < 2; i++) memcpy(out->hour[i], u->b[i].hour, sizeof(out->hour[i]));
}

void gas_usage_import(gas_usage_t *u, double now, double epoch_now, const gas_usage_nvs_t *in)
{
    gas_usage_init(u);
    if (in->fmt >= GAS_USAGE_NVS_FMT_SELECTED && (in->selected == 0 || in->selected == 1)) {
        u->selected = in->selected;
    }
    if (in->fmt != GAS_USAGE_NVS_FMT || in->hour_e <= 0.0 || epoch_now < in->hour_e) return;
    u->hour_valid = true;
    u->hour_t = now - (epoch_now - in->hour_e);
    for (int i = 0; i < 2; i++) memcpy(u->b[i].hour, in->hour[i], sizeof(in->hour[i]));
}

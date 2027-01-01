/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#include "gas_usage.h"
#include "sensor_config.h"

#include <math.h>
#include <string.h>

void gas_usage_init(gas_usage_t *u)
{
    memset(u, 0, sizeof(*u));
    u->selected = -1;
}

void gas_usage_reset_bottle(gas_usage_t *u, int i)
{
    memset(&u->b[i], 0, sizeof(u->b[i]));
}

static void bottle_anchor(gas_usage_bottle_t *b, double kg, double t)
{
    b->has_ref    = true;
    b->ref_kg     = kg;
    b->start_kg   = kg;
    b->start_t    = t;
}

static void bottle_remember(gas_usage_bottle_t *b, double kg, double t)
{
    b->prev_valid = true;
    b->prev_kg    = kg;
    b->prev_t     = t;
}

static double smooth(double old, double rate, double dt_s, double tau_s)
{
    if (old <= 0.0) return rate;   // Entnahme beginnt: direkt übernehmen
    const double a = 1.0 - exp(-dt_s / tau_s);
    return old + (rate - old) * a;
}

// Wertet eine Messung aus und führt Bezug und Rate nach.
static void bottle_update(gas_usage_bottle_t *b, double kg, double t, bool *dirty)
{
    const double eps = SENSOR_GAS_ACTIVE_EPS_KG;

    if (!b->has_ref) {
        bottle_anchor(b, kg, t);
        bottle_remember(b, kg, t);
        *dirty = true;
        return;
    }

    // Vergleichspunkt: vorige Messung, nach einem Neustart der gespeicherte Punkt
    const double cmp_kg = b->prev_valid ? b->prev_kg : b->start_kg;
    const double cmp_t  = b->prev_valid ? b->prev_t  : b->start_t;
    const double dt     = t - cmp_t;
    if (dt < SENSOR_GAS_RATE_MIN_DT_SEC) {
        if (!b->prev_valid && dt >= 0.0) bottle_remember(b, kg, t);
        return;
    }

    // Großer Sprung: Flasche getauscht, angehoben oder etwas abgestellt – kein Verbrauch
    const double jump = kg - cmp_kg;
    if (fabs(jump) >= SENSOR_GAS_JUMP_KG &&
        (jump > 0.0 || -jump / dt * 3600.0 > SENSOR_GAS_JUMP_RATE_KGPH)) {
        bottle_anchor(b, kg, t);
        bottle_remember(b, kg, t);
        b->rate1h = b->rate2h = 0.0;
        *dirty = true;
        return;
    }

    if (!b->prev_valid) {            // erste Messung nach dem Laden: noch unbestätigt
        bottle_remember(b, kg, t);
        return;
    }

    // Nur werten, was zwei Messungen hintereinander zeigen (Erschütterung, Fahrt)
    const double hi   = fmax(b->prev_kg, kg);
    const double hi_t = (b->prev_kg > kg) ? b->prev_t : t;
    const double lo   = fmin(b->prev_kg, kg);

    if (lo - b->ref_kg >= eps) {                 // schwerer geworden → neuer Bezug
        bottle_anchor(b, lo, t);
        *dirty = true;
    } else if (b->ref_kg - hi >= eps) {
        const double span = hi_t - b->start_t;
        if (span > 0.0) {
            const double rate = (b->start_kg - hi) / span * 3600.0;
            b->rate1h = smooth(b->rate1h, rate, span, 3600.0);
            b->rate2h = smooth(b->rate2h, rate, span, 7200.0);
        }
        bottle_anchor(b, hi, hi_t);
        b->step_t = t;
        *dirty = true;
    } else if (kg >= b->ref_kg - eps / 4.0) {    // noch keine Abnahme → Beginn nachführen
        b->start_kg = kg;
        b->start_t  = t;
    }

    bottle_remember(b, kg, t);
}

bool gas_usage_update(gas_usage_t *u, const gas_usage_in_t in[2])
{
    bool dirty = false;
    for (int i = 0; i < 2; i++) {
        if (in[i].ok) bottle_update(&u->b[i], in[i].kg, in[i].t, &dirty);
    }
    return dirty;
}

void gas_usage_rates(const gas_usage_t *u, int i, double now, double *rate1h, double *rate2h)
{
    *rate1h = *rate2h = 0.0;
    if (i < 0 || i > 1) return;
    const gas_usage_bottle_t *b = &u->b[i];
    // Seit dem letzten Schritt fehlt weniger als eps → Obergrenze der Rate.
    // Abzug: Messabstand der GasBee plus Bestätigung durch die zweite Messung.
    const double idle = now - b->step_t;
    if (idle > SENSOR_GAS_IDLE_S) return;
    double cap = 1e9;
    if (idle > SENSOR_GAS_RATE_SLACK_S) {
        cap = SENSOR_GAS_ACTIVE_EPS_KG / (idle - SENSOR_GAS_RATE_SLACK_S) * 3600.0;
    }
    *rate1h = fmin(b->rate1h, cap);
    *rate2h = fmin(b->rate2h, cap);
}

void gas_usage_select(gas_usage_t *u, int i)
{
    if (i < 0 || i > 1 || u->selected == i) return;
    u->selected = i;
    // Schwankungen vor dem Umschalten nicht als Verbrauch mitnehmen
    gas_usage_bottle_t *b = &u->b[i];
    b->rate1h = b->rate2h = 0.0;
    if (b->has_ref && b->prev_valid) bottle_anchor(b, b->prev_kg, b->prev_t);
}

void gas_usage_export(const gas_usage_t *u, double now, double epoch_now, gas_usage_nvs_t *out)
{
    memset(out, 0, sizeof(*out));
    out->fmt  = GAS_USAGE_NVS_FMT;
    out->selected = (int8_t)u->selected;
    if (epoch_now <= 0.0) return;   // ohne Uhrzeit nur die gewählte Flasche

    const double ofs = epoch_now - now;
    for (int i = 0; i < 2; i++) {
        const gas_usage_bottle_t *b = &u->b[i];
        out->has_ref[i]  = b->has_ref;
        out->ref_kg[i]   = b->ref_kg;
        out->start_kg[i] = b->start_kg;
        out->start_e[i]  = b->start_t + ofs;
        out->step_e[i]   = b->step_t + ofs;
        out->rate1h[i]   = b->rate1h;
        out->rate2h[i]   = b->rate2h;
    }
}

void gas_usage_import(gas_usage_t *u, double now, double epoch_now, const gas_usage_nvs_t *in)
{
    gas_usage_init(u);
    if (in->fmt == GAS_USAGE_NVS_FMT && (in->selected == 0 || in->selected == 1)) {
        u->selected = in->selected;
    }
    if (epoch_now <= 0.0) return;

    const double ofs = epoch_now - now;
    for (int i = 0; i < 2; i++) {
        const double age = epoch_now - in->start_e[i];
        if (!in->has_ref[i] || age < 0.0 || age > SENSOR_GAS_GAP_MAX_S) continue;
        gas_usage_bottle_t *b = &u->b[i];
        b->has_ref  = true;
        b->ref_kg   = in->ref_kg[i];
        b->start_kg = in->start_kg[i];
        b->start_t  = in->start_e[i] - ofs;
        b->step_t   = in->step_e[i] - ofs;
        b->rate1h   = in->rate1h[i];
        b->rate2h   = in->rate2h[i];
    }
}

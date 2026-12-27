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
    u->last = -1;
}

void gas_usage_reset_bottle(gas_usage_t *u, int i)
{
    memset(&u->b[i], 0, sizeof(u->b[i]));
}

void gas_usage_clear_changes(gas_usage_t *u)
{
    u->chg_n = 0;
    u->leak  = false;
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

// Wertet eine Messung aus. Rückgabe true = Schritt (Flasche hat Gas abgegeben).
static bool bottle_update(gas_usage_bottle_t *b, double kg, double t, bool *dirty)
{
    const double eps = SENSOR_GAS_ACTIVE_EPS_KG;

    if (!b->has_ref) {
        bottle_anchor(b, kg, t);
        bottle_remember(b, kg, t);
        *dirty = true;
        return false;
    }

    // Vergleichspunkt: vorige Messung, nach einem Neustart der gespeicherte Punkt
    const double cmp_kg = b->prev_valid ? b->prev_kg : b->start_kg;
    const double cmp_t  = b->prev_valid ? b->prev_t  : b->start_t;
    const double dt     = t - cmp_t;
    if (dt < SENSOR_GAS_RATE_MIN_DT_SEC) {
        if (!b->prev_valid && dt >= 0.0) bottle_remember(b, kg, t);
        return false;
    }

    // Großer Sprung: Flasche getauscht, angehoben oder etwas abgestellt – kein Verbrauch
    const double jump = kg - cmp_kg;
    if (fabs(jump) >= SENSOR_GAS_JUMP_KG &&
        (jump > 0.0 || -jump / dt * 3600.0 > SENSOR_GAS_JUMP_RATE_KGPH)) {
        bottle_anchor(b, kg, t);
        bottle_remember(b, kg, t);
        b->rate1h = b->rate2h = 0.0;
        *dirty = true;
        return false;
    }

    if (!b->prev_valid) {            // erste Messung nach dem Laden: noch unbestätigt
        bottle_remember(b, kg, t);
        return false;
    }

    // Nur werten, was zwei Messungen hintereinander zeigen (Erschütterung, Fahrt)
    const double hi   = fmax(b->prev_kg, kg);
    const double hi_t = (b->prev_kg > kg) ? b->prev_t : t;
    const double lo   = fmin(b->prev_kg, kg);
    bool step = false;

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
        step = true;
    } else if (kg >= b->ref_kg - eps / 4.0) {    // noch keine Abnahme → Beginn nachführen
        b->start_kg = kg;
        b->start_t  = t;
    }

    bottle_remember(b, kg, t);
    return step;
}

bool gas_usage_update(gas_usage_t *u, const gas_usage_in_t in[2], double now)
{
    bool dirty = false;
    // Zuletzt benutzte Flasche zuerst, sonst zählt ein gleichzeitiger Schritt als zwei Wechsel
    const int first = (u->last == 1) ? 1 : 0;

    for (int k = 0; k < 2; k++) {
        const int i = k ? 1 - first : first;
        if (!in[i].ok) continue;
        if (!bottle_update(&u->b[i], in[i].kg, in[i].t, &dirty)) continue;

        if (u->last >= 0 && u->last != i) {
            for (int c = GAS_USAGE_CHANGES - 1; c > 0; c--) u->chg_t[c] = u->chg_t[c - 1];
            u->chg_t[0] = now;
            if (u->chg_n < GAS_USAGE_CHANGES) u->chg_n++;
            if (u->chg_n == GAS_USAGE_CHANGES &&
                now - u->chg_t[GAS_USAGE_CHANGES - 1] <= SENSOR_GAS_LEAK_WINDOW_S) {
                u->leak = true;
            }
            gas_usage_bottle_t *o = &u->b[1 - i];
            // Angefangenen Rest (< eps) von vor dem Umschalten verwerfen, sonst reicht
            // später Rauschen für einen scheinbaren weiteren Wechsel
            if (o->has_ref && o->prev_valid) bottle_anchor(o, o->prev_kg, o->prev_t);
            // Umgeschaltet: Verbrauch der bisherigen Flasche ist beendet
            if (!u->leak) o->rate1h = o->rate2h = 0.0;
        }
        u->last = i;
    }

    if (u->leak && now - u->chg_t[0] > SENSOR_GAS_LEAK_HOLD_S) {
        u->leak = false;
        dirty = true;
    }
    return dirty;
}

void gas_usage_rates(const gas_usage_t *u, double now, double *rate1h, double *rate2h)
{
    *rate1h = *rate2h = 0.0;
    for (int i = 0; i < 2; i++) {
        const gas_usage_bottle_t *b = &u->b[i];
        // Seit dem letzten Schritt fehlt weniger als eps → Obergrenze der Rate.
        // Abzug: Messabstand der GasBee plus Bestätigung durch die zweite Messung.
        const double idle = now - b->step_t;
        if (idle > SENSOR_GAS_IDLE_S) continue;
        double cap = 1e9;
        if (idle > SENSOR_GAS_RATE_SLACK_S) {
            cap = SENSOR_GAS_ACTIVE_EPS_KG / (idle - SENSOR_GAS_RATE_SLACK_S) * 3600.0;
        }
        *rate1h += fmin(b->rate1h, cap);
        *rate2h += fmin(b->rate2h, cap);
    }
}

bool gas_usage_switched(const gas_usage_t *u, double now)
{
    return u->chg_n > 0 && now - u->chg_t[0] <= SENSOR_GAS_SWITCH_HOLD_S;
}

void gas_usage_export(const gas_usage_t *u, double now, double epoch_now, gas_usage_nvs_t *out)
{
    memset(out, 0, sizeof(*out));
    out->last = (int8_t)u->last;
    if (epoch_now <= 0.0) return;   // ohne Uhrzeit nur die zuletzt benutzte Flasche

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
    out->chg_n = (uint8_t)u->chg_n;
    out->leak  = u->leak;
    for (int c = 0; c < u->chg_n; c++) out->chg_e[c] = u->chg_t[c] + ofs;
}

void gas_usage_import(gas_usage_t *u, double now, double epoch_now, const gas_usage_nvs_t *in)
{
    gas_usage_init(u);
    if (in->last == 0 || in->last == 1) u->last = in->last;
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
    if (in->chg_n <= GAS_USAGE_CHANGES && (in->chg_n == 0 || in->chg_e[0] <= epoch_now)) {
        u->chg_n = in->chg_n;
        for (int c = 0; c < u->chg_n; c++) u->chg_t[c] = in->chg_e[c] - ofs;
        u->leak = in->leak && u->chg_n > 0;
    }
}

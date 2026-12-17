/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_version.h – Firmware-Versionen "MAJOR.MINOR.PATCH" vergleichen (OTA).
 * Gemeinsam für Display und Sensorboard, Version kommt aus firmware/VERSION.
 */
#pragma once

#include <stdbool.h>
#include <stdio.h>

/* "1.2.3" → true und Teile; alles andere (auch git-describe-Strings) → false */
static inline bool womo_version_parse(const char *s, unsigned v[3])
{
    if (!s) return false;
    char tail;
    return sscanf(s, "%u.%u.%u%c", &v[0], &v[1], &v[2], &tail) == 3;
}

/* <0: a älter, 0: gleich, >0: a neuer. Ungültige Version gilt als älteste. */
static inline int womo_version_cmp(const char *a, const char *b)
{
    unsigned va[3], vb[3];
    bool oka = womo_version_parse(a, va);
    bool okb = womo_version_parse(b, vb);
    if (!oka || !okb) return (int)oka - (int)okb;
    for (int i = 0; i < 3; i++) {
        if (va[i] != vb[i]) return va[i] < vb[i] ? -1 : 1;
    }
    return 0;
}

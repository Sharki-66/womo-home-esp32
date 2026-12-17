/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_place_dialog.h – Dialog „Standort“ (Ortssuche, aus dem Wetter-Modal)
 *
 * Eingabe mit QWERTZ-Tastatur → womo_place_search_start() → Trefferliste →
 * Auswahl speichert per womo_place_set(). Nur aus dem LVGL-Task aufrufen.
 */
#pragma once

#include "lvgl.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void womo_place_dialog_show(lv_obj_t *parent);
void womo_place_dialog_close(void);
bool womo_place_dialog_is_open(void);

#ifdef __cplusplus
}
#endif

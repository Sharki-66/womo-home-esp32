/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_keyboard.h – gemeinsame QWERTZ-Belegung für lv_keyboard
 * (Konnektivitäts-Modal, Einstellungen > AP, Ortssuche im Wetter-Modal)
 */
#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Setzt QWERTZ für Klein-/Großschreibung und schaltet auf Kleinbuchstaben */
void womo_keyboard_apply_qwertz(lv_obj_t *kb);

#ifdef __cplusplus
}
#endif

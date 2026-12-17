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

/* Setzt QWERTZ für Klein-/Großschreibung und schaltet auf Kleinbuchstaben.
 * Prüft beim ersten Aufruf, ob Tasten und Steuerwerte zusammenpassen (Log-Fehler). */
void womo_keyboard_apply_qwertz(lv_obj_t *kb);

/* Augen-Knopf rechts im Passwortfeld: Klartext ein/aus (Start: verborgen).
 * Der Knopf nimmt keinen Fokus, die Tastatur bleibt offen. */
void womo_keyboard_add_pw_toggle(lv_obj_t *ta);

/* Passwort wieder verbergen (z. B. wenn das Feld neu gezeigt wird) */
void womo_keyboard_pw_toggle_reset(lv_obj_t *ta);

#ifdef __cplusplus
}
#endif

/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_keyboard.c – gemeinsame QWERTZ-Belegung (vorher je eine Kopie in
 * womo_connectivity_modal.c und womo_settings_modal.c)
 */
#include "womo_keyboard.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "keyboard";

/* Je Taste genau ein Steuerwert (Breite, grau = CHECKED), Zeile für Zeile wie die
 * Map. Bis 2026-12-17 hatten Reihe 3 und 4 je einen Wert zu viel → alles danach
 * verschoben („y“ grau, „_“ breit wie eine Leertaste). womo_keyboard_apply_qwertz()
 * prüft die Anzahl beim Start. */
#define WOMO_KB_BTN(w)  (LV_BTNMATRIX_CTRL_POPOVER | (w))
#define WOMO_KB_GREY(w) (LV_BTNMATRIX_CTRL_CHECKED | LV_BTNMATRIX_CTRL_POPOVER | (w))

static const char *s_keyboard_map_lc[] = {
    "1#", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", LV_SYMBOL_BACKSPACE, "\n",
    "q", "w", "e", "r", "t", "z", "u", "i", "o", "p", "\n",
    "ABC", "a", "s", "d", "f", "g", "h", "j", "k", "l", LV_SYMBOL_NEW_LINE, "\n",
    "_", "-", "y", "x", "c", "v", "b", "n", "m", ".", ",", ":", "\n",
    LV_SYMBOL_KEYBOARD, LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, LV_SYMBOL_OK, ""
};
static const lv_btnmatrix_ctrl_t s_keyboard_ctrl_lc[] = {
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 5,
    WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4),
    WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4),
    LV_BTNMATRIX_CTRL_CHECKED | 7,
    WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4),
    WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4),
    /* Reihe 3: ABC + 9 Buchstaben + Enter (Summe 6 + 27 + 7 = 40 wie Reihe 2) */
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 6,
    WOMO_KB_BTN(3), WOMO_KB_BTN(3), WOMO_KB_BTN(3), WOMO_KB_BTN(3), WOMO_KB_BTN(3),
    WOMO_KB_BTN(3), WOMO_KB_BTN(3), WOMO_KB_BTN(3), WOMO_KB_BTN(3),
    LV_BTNMATRIX_CTRL_CHECKED | 7,
    /* Reihe 4: _ - (grau) + 7 Buchstaben + . , : (grau) */
    WOMO_KB_GREY(3), WOMO_KB_GREY(3),
    WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4),
    WOMO_KB_BTN(4), WOMO_KB_BTN(4),
    WOMO_KB_GREY(3), WOMO_KB_GREY(3), WOMO_KB_GREY(3),
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 2, LV_BTNMATRIX_CTRL_CHECKED | 2, 6,
    LV_BTNMATRIX_CTRL_CHECKED | 2, LV_KEYBOARD_CTRL_BUTTON_FLAGS | 2
};
static const char *s_keyboard_map_uc[] = {
    "1#", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", LV_SYMBOL_BACKSPACE, "\n",
    "Q", "W", "E", "R", "T", "Z", "U", "I", "O", "P", "\n",
    "abc", "A", "S", "D", "F", "G", "H", "J", "K", "L", LV_SYMBOL_NEW_LINE, "\n",
    "_", "-", "Y", "X", "C", "V", "B", "N", "M", ".", ",", ":", "\n",
    LV_SYMBOL_KEYBOARD, LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, LV_SYMBOL_OK, ""
};
static const lv_btnmatrix_ctrl_t s_keyboard_ctrl_uc[] = {
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 5,
    WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4),
    WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4),
    LV_BTNMATRIX_CTRL_CHECKED | 7,
    WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4),
    WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4),
    /* Reihe 3: ABC + 9 Buchstaben + Enter (Summe 6 + 27 + 7 = 40 wie Reihe 2) */
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 6,
    WOMO_KB_BTN(3), WOMO_KB_BTN(3), WOMO_KB_BTN(3), WOMO_KB_BTN(3), WOMO_KB_BTN(3),
    WOMO_KB_BTN(3), WOMO_KB_BTN(3), WOMO_KB_BTN(3), WOMO_KB_BTN(3),
    LV_BTNMATRIX_CTRL_CHECKED | 7,
    /* Reihe 4: _ - (grau) + 7 Buchstaben + . , : (grau) */
    WOMO_KB_GREY(3), WOMO_KB_GREY(3),
    WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4), WOMO_KB_BTN(4),
    WOMO_KB_BTN(4), WOMO_KB_BTN(4),
    WOMO_KB_GREY(3), WOMO_KB_GREY(3), WOMO_KB_GREY(3),
    LV_KEYBOARD_CTRL_BUTTON_FLAGS | 2, LV_BTNMATRIX_CTRL_CHECKED | 2, 6,
    LV_BTNMATRIX_CTRL_CHECKED | 2, LV_KEYBOARD_CTRL_BUTTON_FLAGS | 2
};
#undef WOMO_KB_BTN
#undef WOMO_KB_GREY

/* Tasten einer Map zählen ("\n" trennt Zeilen, "" beendet) */
static size_t kb_map_count(const char *const map[])
{
    size_t n = 0;
    for (size_t i = 0; map[i][0] != '\0'; i++) {
        if (strcmp(map[i], "\n") != 0) n++;
    }
    return n;
}

static void kb_check(const char *name, const char *const map[], size_t ctrl_cnt)
{
    size_t keys = kb_map_count(map);
    if (keys != ctrl_cnt) {
        ESP_LOGE(TAG, "Tastatur %s: %u Tasten, aber %u Steuerwerte – Belegung verschoben",
                 name, (unsigned)keys, (unsigned)ctrl_cnt);
    }
}

/* Einmal-Shift: Nach „ABC“ gilt Großschreibung nur für den nächsten Buchstaben,
 * danach automatisch zurück auf Kleinbuchstaben (wie bei Handy-Tastaturen).
 * Läuft nach lv_keyboard_def_event_cb (dort wurde das Zeichen schon eingefügt). */
static void kb_one_shot_shift_cb(lv_event_t *e)
{
    lv_obj_t *kb = lv_event_get_target(e);
    if (lv_keyboard_get_mode(kb) != LV_KEYBOARD_MODE_TEXT_UPPER) return;
    uint32_t id = lv_buttonmatrix_get_selected_button(kb);
    if (id == LV_BUTTONMATRIX_BUTTON_NONE) return;
    const char *txt = lv_buttonmatrix_get_button_text(kb, id);
    if (!txt || txt[0] < 'A' || txt[0] > 'Z' || txt[1] != '\0') return;   /* nur Buchstaben */
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
}

void womo_keyboard_apply_qwertz(lv_obj_t *kb)
{
    if (!kb) return;
    static bool s_checked = false;
    if (!s_checked) {
        s_checked = true;
        kb_check("klein", s_keyboard_map_lc, sizeof(s_keyboard_ctrl_lc) / sizeof(s_keyboard_ctrl_lc[0]));
        kb_check("groß",  s_keyboard_map_uc, sizeof(s_keyboard_ctrl_uc) / sizeof(s_keyboard_ctrl_uc[0]));
    }
    lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_TEXT_LOWER, s_keyboard_map_lc, s_keyboard_ctrl_lc);
    lv_keyboard_set_map(kb, LV_KEYBOARD_MODE_TEXT_UPPER, s_keyboard_map_uc, s_keyboard_ctrl_uc);
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_obj_add_event_cb(kb, kb_one_shot_shift_cb, LV_EVENT_VALUE_CHANGED, NULL);
}

/* ── Passwort anzeigen (Auge) ─────────────────────────────────── */

#define PW_TOGGLE_W  34

static lv_obj_t *pw_toggle_find(lv_obj_t *ta)
{
    uint32_t n = lv_obj_get_child_count(ta);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t *c = lv_obj_get_child(ta, i);
        if (lv_obj_check_type(c, &lv_button_class)) return c;
    }
    return NULL;
}

/* Geschlossenes Auge = verborgen, offenes Auge = Klartext */
static void pw_toggle_show(lv_obj_t *btn, bool hidden)
{
    lv_obj_t *lbl = btn ? lv_obj_get_child(btn, 0) : NULL;
    if (lbl) lv_label_set_text(lbl, hidden ? LV_SYMBOL_EYE_CLOSE : LV_SYMBOL_EYE_OPEN);
}

static void pw_toggle_cb(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_current_target(e);
    lv_obj_t *ta  = lv_obj_get_parent(btn);
    bool hidden = !lv_textarea_get_password_mode(ta);
    lv_textarea_set_password_mode(ta, hidden);
    pw_toggle_show(btn, hidden);
}

void womo_keyboard_add_pw_toggle(lv_obj_t *ta)
{
    if (!ta || pw_toggle_find(ta)) return;
    lv_obj_t *btn = lv_button_create(ta);
    /* schwebt rechts im Feld, unabhängig von Scrollen und Flex-Layout */
    lv_obj_add_flag(btn, LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_IGNORE_LAYOUT);
    /* Fokus bleibt im Feld → Tastatur bleibt offen */
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_CLICK_FOCUSABLE);
    lv_obj_set_size(btn, PW_TOGGLE_W, LV_PCT(100));
    /* Ausrichtung gilt im Inhaltsbereich; das Polster rechts (unten gesetzt) ist
     * PW_TOGGLE_W + 4 breit → um PW_TOGGLE_W nach rechts ins Polster schieben */
    lv_obj_align(btn, LV_ALIGN_RIGHT_MID, PW_TOGGLE_W, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_20, LV_STATE_PRESSED);
    lv_obj_t *lbl = lv_label_create(btn);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0x555555), 0);
    lv_obj_center(lbl);
    lv_obj_add_event_cb(btn, pw_toggle_cb, LV_EVENT_CLICKED, NULL);
    /* Platz für den Knopf, damit der Text nicht darunter läuft */
    lv_obj_set_style_pad_right(ta, PW_TOGGLE_W + 4, 0);
    pw_toggle_show(btn, lv_textarea_get_password_mode(ta));
}

void womo_keyboard_pw_toggle_reset(lv_obj_t *ta)
{
    if (!ta) return;
    lv_textarea_set_password_mode(ta, true);
    pw_toggle_show(pw_toggle_find(ta), true);
}

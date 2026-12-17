/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_place_dialog.c – Dialog „Standort“ (Ortssuche über Open-Meteo)
 *
 * Layout 640×420 wie die anderen Modals. Die Suche läuft in womo_place
 * (eigene Task), das Ergebnis wird im LVGL-Timer abgeholt – kein
 * lvgl_port_lock() in fremden Tasks.
 */
#include "womo_place_dialog.h"
#include "womo_keyboard.h"
#include "womo_locale.h"
#include "womo_fonts_german.h"
#include "../network/womo_place.h"
#include "../network/womo_wifi.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "place_dlg";

#define DLG_W        640
#define DLG_H        420
#define DLG_HDR_H     48
#define DLG_PAD       16
#define DLG_POLL_MS  200
#define DLG_ROW_H     42

static lv_obj_t   *s_overlay   = NULL;
static lv_obj_t   *s_cur_lbl   = NULL;   /* aktueller Standort von Hand */
static lv_obj_t   *s_clear_btn = NULL;
static lv_obj_t   *s_ta        = NULL;   /* Eingabe */
static lv_obj_t   *s_search_btn = NULL;
static lv_obj_t   *s_status_lbl = NULL;
static lv_obj_t   *s_hint_lbl  = NULL;
static lv_obj_t   *s_list      = NULL;   /* Trefferliste */
static lv_obj_t   *s_kb        = NULL;
static lv_timer_t *s_timer     = NULL;
static womo_place_search_result_t s_res;

static void cur_label_refresh(void)
{
    if (!s_cur_lbl) return;
    womo_place_t p;
    if (womo_place_get(&p)) {
        char buf[WOMO_PLACE_NAME_LEN + 40];
        snprintf(buf, sizeof(buf), womo_locale_get_string(STR_PLACE_CURRENT_FMT), p.name);
        lv_label_set_text(s_cur_lbl, buf);
        lv_obj_clear_state(s_clear_btn, LV_STATE_DISABLED);
    } else {
        lv_label_set_text(s_cur_lbl, womo_locale_get_string(STR_PLACE_CURRENT_NONE));
        lv_obj_add_state(s_clear_btn, LV_STATE_DISABLED);
    }
}

static void set_status(womo_string_id_t id)
{
    if (s_status_lbl) lv_label_set_text(s_status_lbl, womo_locale_get_string(id));
}

static void keyboard_show(bool show)
{
    if (!s_kb) return;
    if (show) {
        lv_keyboard_set_textarea(s_kb, s_ta);
        lv_obj_clear_flag(s_kb, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(s_kb);
    } else {
        lv_keyboard_set_textarea(s_kb, NULL);
        lv_obj_add_flag(s_kb, LV_OBJ_FLAG_HIDDEN);
    }
}

static void result_btn_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= s_res.count) return;
    womo_place_set(&s_res.items[idx]);   /* NVS + Change-Callback (main.c) */
    womo_place_dialog_close();
}

static void list_fill(void)
{
    lv_obj_clean(s_list);
    for (int i = 0; i < s_res.count; i++) {
        lv_obj_t *btn = lv_btn_create(s_list);
        lv_obj_set_size(btn, LV_PCT(100), DLG_ROW_H - 4);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0xE3F2FD), 0);
        lv_obj_set_style_radius(btn, 6, 0);
        lv_obj_set_style_border_width(btn, 0, 0);
        lv_obj_set_style_shadow_width(btn, 0, 0);
        lv_obj_add_event_cb(btn, result_btn_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *lbl = lv_label_create(btn);
        char buf[WOMO_PLACE_NAME_LEN + 8];
        if (s_res.country[i][0]) {
            snprintf(buf, sizeof(buf), "%s (%s)", s_res.items[i].name, s_res.country[i]);
        } else {
            snprintf(buf, sizeof(buf), "%s", s_res.items[i].name);
        }
        lv_label_set_text(lbl, buf);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16_german, 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(0x0D47A1), 0);
        lv_obj_set_width(lbl, LV_PCT(100));
        lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
        lv_obj_align(lbl, LV_ALIGN_LEFT_MID, 0, 0);
    }
    if (s_res.count > 0) {
        lv_obj_add_flag(s_hint_lbl, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(s_hint_lbl, LV_OBJ_FLAG_HIDDEN);
    }
}

static void search_start(void)
{
    const char *q = lv_textarea_get_text(s_ta);
    if (!q || !q[0] || womo_place_search_busy()) return;
    if (!womo_wifi_is_connected()) {
        set_status(STR_PLACE_NO_WIFI);
        return;
    }
    const char *lang = (womo_locale_get() == WOMO_LOCALE_DE) ? "de" : "en";
    if (womo_place_search_start(q, lang) != ESP_OK) {
        set_status(STR_PLACE_ERROR);
        return;
    }
    keyboard_show(false);
    set_status(STR_PLACE_SEARCHING);
    lv_obj_add_state(s_search_btn, LV_STATE_DISABLED);
    memset(&s_res, 0, sizeof(s_res));
    list_fill();
}

static void poll_timer_cb(lv_timer_t *t)
{
    (void)t;
    if (!womo_place_search_take(&s_res)) return;
    lv_obj_clear_state(s_search_btn, LV_STATE_DISABLED);
    if (s_res.err != ESP_OK) {
        s_res.count = 0;
        set_status(STR_PLACE_ERROR);
    } else if (s_res.count == 0) {
        set_status(STR_PLACE_NONE_FOUND);
    } else {
        set_status(STR_PLACE_SELECT);
    }
    list_fill();
}

static void search_btn_cb(lv_event_t *e)
{
    (void)e;
    search_start();
}

static void ta_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_CLICKED) {
        keyboard_show(true);
    } else if (code == LV_EVENT_READY) {          /* OK-Taste */
        search_start();
    } else if (code == LV_EVENT_CANCEL) {         /* Tastatur-Taste */
        keyboard_show(false);
    }
}

static void clear_btn_cb(lv_event_t *e)
{
    (void)e;
    womo_place_set(NULL);
    cur_label_refresh();
}

static void close_btn_cb(lv_event_t *e)
{
    (void)e;
    womo_place_dialog_close();
}

bool womo_place_dialog_is_open(void)
{
    return s_overlay != NULL;
}

void womo_place_dialog_close(void)
{
    if (!s_overlay) return;
    if (s_timer) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    lv_obj_delete_async(s_overlay);
    s_overlay = s_cur_lbl = s_clear_btn = s_ta = s_search_btn = NULL;
    s_status_lbl = s_hint_lbl = s_list = s_kb = NULL;
    /* Eine laufende Suche endet von selbst, das Ergebnis wird beim nächsten Öffnen verworfen */
}

static lv_obj_t *make_btn(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color,
                          const char *text, lv_event_cb_t cb)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_size(btn, w, h);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_style_bg_color(btn, lv_color_hex(color), 0);
    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14_german, 0);
    lv_obj_center(lbl);
    return btn;
}

void womo_place_dialog_show(lv_obj_t *parent)
{
    if (s_overlay) {
        lv_obj_move_foreground(s_overlay);
        return;
    }
    womo_place_search_take(NULL);   /* altes Ergebnis verwerfen */
    memset(&s_res, 0, sizeof(s_res));

    s_overlay = lv_obj_create(parent ? parent : lv_screen_active());
    lv_obj_set_size(s_overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(s_overlay, 0, 0);
    lv_obj_set_style_bg_color(s_overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_overlay, LV_OPA_50, 0);
    lv_obj_set_style_border_width(s_overlay, 0, 0);
    lv_obj_set_style_radius(s_overlay, 0, 0);
    lv_obj_set_style_pad_all(s_overlay, 0, 0);
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_CLICKABLE);   /* Klicks nicht zum Wetter-Modal durchlassen */
    lv_obj_clear_flag(s_overlay, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *panel = lv_obj_create(s_overlay);
    lv_obj_set_size(panel, DLG_W, DLG_H);
    lv_obj_align(panel, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0xF5F5F5), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(panel, 12, 0);
    lv_obj_set_style_border_width(panel, 1, 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(0xBBBBBB), 0);
    lv_obj_set_style_pad_all(panel, 0, 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);

    /* Kopfzeile */
    lv_obj_t *header = lv_obj_create(panel);
    lv_obj_set_size(header, DLG_W, DLG_HDR_H);
    lv_obj_set_pos(header, 0, 0);
    lv_obj_set_style_bg_color(header, lv_color_hex(0x1565C0), 0);
    lv_obj_set_style_bg_opa(header, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(header, 0, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_pad_all(header, 0, 0);
    lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *title = lv_label_create(header);
    lv_label_set_text(title, womo_locale_get_string(STR_PLACE_TITLE));
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20_german, 0);
    lv_obj_set_style_text_color(title, lv_color_white(), 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, DLG_PAD, 0);

    lv_obj_t *close_btn = lv_btn_create(header);
    lv_obj_set_size(close_btn, 36, 32);
    lv_obj_align(close_btn, LV_ALIGN_RIGHT_MID, -8, 0);
    lv_obj_set_style_bg_color(close_btn, lv_color_hex(0xC62828), 0);
    lv_obj_set_style_radius(close_btn, 4, 0);
    lv_obj_set_style_border_width(close_btn, 0, 0);
    lv_obj_set_style_pad_all(close_btn, 0, 0);
    lv_obj_add_event_cb(close_btn, close_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *close_lbl = lv_label_create(close_btn);
    lv_label_set_text(close_lbl, LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_color(close_lbl, lv_color_white(), 0);
    lv_obj_center(close_lbl);

    const int inner_w = DLG_W - 2 * DLG_PAD;
    const int btn_w   = 110;

    /* Aktueller Standort von Hand + Löschen */
    s_cur_lbl = lv_label_create(panel);
    lv_obj_set_style_text_font(s_cur_lbl, &lv_font_montserrat_14_german, 0);
    lv_obj_set_style_text_color(s_cur_lbl, lv_color_hex(0x333333), 0);
    lv_obj_set_pos(s_cur_lbl, DLG_PAD, DLG_HDR_H + 16);
    lv_obj_set_width(s_cur_lbl, inner_w - btn_w - 10);
    lv_label_set_long_mode(s_cur_lbl, LV_LABEL_LONG_DOT);
    s_clear_btn = make_btn(panel, DLG_W - DLG_PAD - btn_w, DLG_HDR_H + 8, btn_w, 32, 0x757575,
                           womo_locale_get_string(STR_PLACE_CLEAR), clear_btn_cb);

    /* Eingabe + Suchen */
    s_ta = lv_textarea_create(panel);
    lv_textarea_set_one_line(s_ta, true);
    lv_textarea_set_max_length(s_ta, WOMO_PLACE_QUERY_LEN - 1);
    lv_textarea_set_placeholder_text(s_ta, womo_locale_get_string(STR_PLACE_PLACEHOLDER));
    lv_obj_set_style_text_font(s_ta, &lv_font_montserrat_16_german, 0);
    lv_obj_set_size(s_ta, inner_w - btn_w - 10, 40);
    lv_obj_set_pos(s_ta, DLG_PAD, DLG_HDR_H + 50);
    lv_obj_add_event_cb(s_ta, ta_event_cb, LV_EVENT_ALL, NULL);
    s_search_btn = make_btn(panel, DLG_W - DLG_PAD - btn_w, DLG_HDR_H + 50, btn_w, 40, 0x1565C0,
                            womo_locale_get_string(STR_PLACE_SEARCH), search_btn_cb);

    /* Status */
    s_status_lbl = lv_label_create(panel);
    lv_label_set_text(s_status_lbl, "");
    lv_obj_set_style_text_font(s_status_lbl, &lv_font_montserrat_14_german, 0);
    lv_obj_set_style_text_color(s_status_lbl, lv_color_hex(0x444444), 0);
    lv_obj_set_pos(s_status_lbl, DLG_PAD, DLG_HDR_H + 100);
    lv_obj_set_width(s_status_lbl, inner_w);

    /* Hinweis (sichtbar, solange keine Treffer da sind) */
    s_hint_lbl = lv_label_create(panel);
    lv_label_set_text(s_hint_lbl, womo_locale_get_string(STR_PLACE_HINT));
    lv_obj_set_style_text_font(s_hint_lbl, &lv_font_montserrat_12_german, 0);
    lv_obj_set_style_text_color(s_hint_lbl, lv_color_hex(0x666666), 0);
    lv_obj_set_pos(s_hint_lbl, DLG_PAD, DLG_HDR_H + 126);
    lv_obj_set_width(s_hint_lbl, inner_w);
    lv_label_set_long_mode(s_hint_lbl, LV_LABEL_LONG_WRAP);

    /* Trefferliste (WOMO_PLACE_SEARCH_MAX Zeilen) */
    s_list = lv_obj_create(panel);
    lv_obj_remove_style_all(s_list);
    lv_obj_set_size(s_list, inner_w, WOMO_PLACE_SEARCH_MAX * DLG_ROW_H);
    lv_obj_set_pos(s_list, DLG_PAD, DLG_HDR_H + 126);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_list, 4, 0);
    lv_obj_clear_flag(s_list, LV_OBJ_FLAG_SCROLLABLE);

    /* QWERTZ-Tastatur auf dem Overlay, beim Öffnen gleich sichtbar */
    s_kb = lv_keyboard_create(s_overlay);
    lv_obj_set_size(s_kb, LV_PCT(90), 180);
    lv_obj_align(s_kb, LV_ALIGN_BOTTOM_MID, 0, -10);
    womo_keyboard_apply_qwertz(s_kb);
    keyboard_show(true);

    cur_label_refresh();
    s_timer = lv_timer_create(poll_timer_cb, DLG_POLL_MS, NULL);
    ESP_LOGI(TAG, "Standort-Dialog geöffnet");
}

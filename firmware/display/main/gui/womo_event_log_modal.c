/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_event_log_modal.c – Fenster „Meldungen“
 *
 * 640×420 wie die anderen Modals. Je Eintrag eine Zeile: Zeit (oder Laufzeit
 * seit dem Start, wenn die Uhrzeit noch fehlte), Art in Stufenfarbe, Quelle und
 * Grund mit Messwert. Neueste oben, scrollbar. „Löschen“ mit Rückfrage.
 * Zeilen entstehen in Blöcken (ROWS_STEP) beim Scrollen: 200 auf einmal (je vier
 * LVGL-Objekte) blockierten die Oberfläche spürbar. Grundlage ist eine Kopie der
 * Einträge beim Öffnen, damit neue Meldungen die Liste nicht verschieben.
 */
#include "womo_event_log_modal.h"
#include "womo_event_log.h"
#include "womo_locale.h"
#include "womo_fonts_german.h"
#include "womo_theme.h"
#include "esp_heap_caps.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

#define DLG_W     640
#define DLG_H     420
#define DLG_HDR_H  48
#define DLG_PAD    12
#define ROWS_STEP  20    /* Zeilen je Block, mehr als eine Fensterhöhe (ca. 13) */
#define ROWS_AHEAD 120   /* px vor dem Listenende den nächsten Block anhängen */

static lv_obj_t *s_overlay = NULL;
static lv_obj_t *s_list    = NULL;
static lv_obj_t *s_confirm = NULL;
static womo_evt_t *s_snap = NULL;   /* PSRAM, Einträge beim Füllen, neueste zuerst */
static size_t s_snap_n = 0;
static size_t s_shown  = 0;         /* davon schon als Zeile vorhanden */

static void fill_list(void);

static void close_cb(lv_event_t *e) { (void)e; womo_event_log_modal_close(); }

static void confirm_cb(lv_event_t *e)
{
    bool yes = (bool)(uintptr_t)lv_event_get_user_data(e);
    if (s_confirm) {
        lv_msgbox_close_async(s_confirm);
        s_confirm = NULL;
    }
    if (yes) {
        womo_event_log_clear();
        fill_list();
    }
}

static void clear_cb(lv_event_t *e)
{
    (void)e;
    if (s_confirm || !s_overlay) return;
    s_confirm = lv_msgbox_create(s_overlay);
    lv_obj_set_style_text_font(s_confirm, &lv_font_montserrat_14_german, 0);
    lv_msgbox_add_text(s_confirm, womo_locale_get_string(STR_EVT_CLEAR_CONFIRM));
    lv_obj_t *yes = lv_msgbox_add_footer_button(s_confirm, womo_locale_get_string(STR_EVT_YES));
    lv_obj_t *no  = lv_msgbox_add_footer_button(s_confirm, womo_locale_get_string(STR_EVT_NO));
    lv_obj_set_style_bg_color(yes, lv_color_hex(0xC62828), 0);
    lv_obj_add_event_cb(yes, confirm_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)true);
    lv_obj_add_event_cb(no,  confirm_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)false);
    lv_obj_center(s_confirm);
}

/* Art des Ereignisses → Text und Farbe */
static const char *evt_kind(const womo_evt_t *e, lv_color_t *c)
{
    switch (e->type) {
    case WOMO_EVT_RAISE:
    case WOMO_EVT_ESCALATE:
        if (e->level >= WOMO_STATUS_CRITICAL) {
            *c = lv_color_hex(0xC62828);
            return womo_locale_get_string(STR_EVT_ALARM);
        }
        *c = lv_color_hex(0xE08A00);
        return womo_locale_get_string(STR_EVT_WARN);
    case WOMO_EVT_ACK:
        *c = lv_color_hex(0x1565C0);
        return womo_locale_get_string(STR_EVT_ACK);
    case WOMO_EVT_CLEAR:
        *c = lv_color_hex(0x2E7D32);
        return womo_locale_get_string(STR_EVT_OK);
    default:
        *c = lv_color_hex(0x666666);
        return "";
    }
}

static void fmt_time(const womo_evt_t *e, char *buf, size_t len)
{
    if (e->epoch > 0) {
        time_t t = (time_t)e->epoch;
        struct tm tm;
        localtime_r(&t, &tm);
        strftime(buf, len, "%d.%m. %H:%M", &tm);
    } else {
        snprintf(buf, len, womo_locale_get_string(STR_EVT_UPTIME_FMT),
                 (unsigned long)(e->uptime_s / 3600), (unsigned long)(e->uptime_s / 60 % 60));
    }
}

static void add_row(const womo_evt_t *e)
{
    lv_obj_t *row = lv_obj_create(s_list);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_ver(row, 3, 0);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(0xDDDDDD), 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    char tbuf[24];
    fmt_time(e, tbuf, sizeof(tbuf));
    lv_obj_t *lt = lv_label_create(row);
    lv_label_set_text(lt, tbuf);
    lv_obj_set_style_text_font(lt, &lv_font_montserrat_14_german, 0);
    lv_obj_set_style_text_color(lt, lv_color_hex(0x555555), 0);
    lv_obj_set_pos(lt, 0, 0);

    lv_color_t c;
    const char *kind = evt_kind(e, &c);
    lv_obj_t *lk = lv_label_create(row);
    lv_label_set_text(lk, kind);
    lv_obj_set_style_text_font(lk, &lv_font_montserrat_14_german, 0);
    lv_obj_set_style_text_color(lk, c, 0);
    lv_obj_set_pos(lk, 110, 0);

    char mbuf[WOMO_EVT_SRC_LEN + WOMO_EVT_TEXT_LEN + 8];
    if (e->type == WOMO_EVT_BOOT) {
        snprintf(mbuf, sizeof(mbuf), womo_locale_get_string(STR_EVT_BOOT_FMT), e->text);
    } else if (e->text[0] && strcmp(e->text, e->src) != 0) {
        snprintf(mbuf, sizeof(mbuf), "%s: %s", e->src, e->text);
    } else {
        snprintf(mbuf, sizeof(mbuf), "%s", e->src);
    }
    lv_obj_t *lm = lv_label_create(row);
    lv_label_set_text(lm, mbuf);
    lv_obj_set_style_text_font(lm, &lv_font_montserrat_14_german, 0);
    lv_obj_set_style_text_color(lm, lv_color_hex(0x222222), 0);
    lv_obj_set_width(lm, DLG_W - 2 * DLG_PAD - 210 - 16);
    lv_label_set_long_mode(lm, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(lm, 210, 0);
}

static void add_rows(void)
{
    const size_t end = (s_snap_n - s_shown > ROWS_STEP) ? s_shown + ROWS_STEP : s_snap_n;
    while (s_shown < end) add_row(&s_snap[s_shown++]);
}

static void list_scroll_cb(lv_event_t *e)
{
    (void)e;
    if (!s_list || !s_snap || s_shown >= s_snap_n) return;
    if (lv_obj_get_scroll_bottom(s_list) > ROWS_AHEAD) return;
    add_rows();
    lv_obj_update_layout(s_list);   /* sonst zählt das alte Listenende gleich noch einmal */
}

static void snap_free(void)
{
    heap_caps_free(s_snap);
    s_snap = NULL;
    s_snap_n = s_shown = 0;
}

static void fill_list(void)
{
    if (!s_list) return;
    snap_free();
    lv_obj_clean(s_list);
    if (!womo_event_log_sd_ok()) {
        lv_obj_t *l = lv_label_create(s_list);
        lv_label_set_text(l, womo_locale_get_string(STR_EVT_NO_SD));
        lv_obj_set_style_text_font(l, &lv_font_montserrat_12_german, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(0x888888), 0);
    }
    size_t n = womo_event_log_count();
    if (n == 0) {
        lv_obj_t *l = lv_label_create(s_list);
        lv_label_set_text(l, womo_locale_get_string(STR_EVT_EMPTY));
        lv_obj_set_style_text_font(l, &lv_font_montserrat_14_german, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(0x666666), 0);
        return;
    }
    s_snap = heap_caps_malloc(n * sizeof(womo_evt_t), MALLOC_CAP_SPIRAM);
    if (!s_snap) return;
    while (s_snap_n < n && womo_event_log_get(s_snap_n, &s_snap[s_snap_n])) s_snap_n++;
    add_rows();
}

bool womo_event_log_modal_is_open(void)
{
    return s_overlay != NULL;
}

void womo_event_log_modal_close(void)
{
    if (!s_overlay) return;
    lv_obj_delete_async(s_overlay);
    s_overlay = NULL;
    s_list = NULL;
    s_confirm = NULL;
    snap_free();
}

void womo_event_log_modal_show(lv_obj_t *parent)
{
    if (s_overlay) {
        lv_obj_move_foreground(s_overlay);
        fill_list();
        return;
    }
    s_overlay = lv_obj_create(parent ? parent : lv_screen_active());
    lv_obj_set_size(s_overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(s_overlay, 0, 0);
    lv_obj_set_style_bg_color(s_overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_overlay, LV_OPA_50, 0);
    lv_obj_set_style_border_width(s_overlay, 0, 0);
    lv_obj_set_style_radius(s_overlay, 0, 0);
    lv_obj_set_style_pad_all(s_overlay, 0, 0);
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_CLICKABLE);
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
    lv_label_set_text(title, womo_locale_get_string(STR_EVT_TITLE));
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20_german, 0);
    lv_obj_set_style_text_color(title, lv_color_white(), 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 16, 0);

    lv_obj_t *clear_btn = lv_btn_create(header);
    lv_obj_set_size(clear_btn, 100, 32);
    lv_obj_align(clear_btn, LV_ALIGN_RIGHT_MID, -56, 0);
    lv_obj_set_style_bg_color(clear_btn, lv_color_hex(0x0D47A1), 0);
    lv_obj_set_style_radius(clear_btn, 4, 0);
    lv_obj_set_style_border_width(clear_btn, 0, 0);
    lv_obj_add_event_cb(clear_btn, clear_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *cl = lv_label_create(clear_btn);
    lv_label_set_text(cl, womo_locale_get_string(STR_EVT_CLEAR));
    lv_obj_set_style_text_font(cl, &lv_font_montserrat_14_german, 0);
    lv_obj_set_style_text_color(cl, lv_color_white(), 0);
    lv_obj_center(cl);

    lv_obj_t *close_btn = lv_btn_create(header);
    lv_obj_set_size(close_btn, 36, 32);
    lv_obj_align(close_btn, LV_ALIGN_RIGHT_MID, -8, 0);
    lv_obj_set_style_bg_color(close_btn, lv_color_hex(0xC62828), 0);
    lv_obj_set_style_radius(close_btn, 4, 0);
    lv_obj_set_style_border_width(close_btn, 0, 0);
    lv_obj_set_style_pad_all(close_btn, 0, 0);
    lv_obj_add_event_cb(close_btn, close_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *xl = lv_label_create(close_btn);
    lv_label_set_text(xl, LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_color(xl, lv_color_white(), 0);
    lv_obj_center(xl);

    s_list = lv_obj_create(panel);
    lv_obj_remove_style_all(s_list);
    lv_obj_set_size(s_list, DLG_W - 2 * DLG_PAD, DLG_H - DLG_HDR_H - 2 * DLG_PAD);
    lv_obj_set_pos(s_list, DLG_PAD, DLG_HDR_H + DLG_PAD);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_list, 2, 0);
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
    lv_obj_add_flag(s_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_list, list_scroll_cb, LV_EVENT_SCROLL, NULL);

    fill_list();
}

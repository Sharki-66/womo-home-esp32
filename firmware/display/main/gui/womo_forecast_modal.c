/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_forecast_modal.c – 5-Tage Wetter-Vorhersage Modal
 *
 * Layout: 640×420 px Panel (identisch mit anderen Modals).
 * 5 Tages-Spalten à 118 px + 8 px Rand beiderseits.
 * Jede Spalte: Wochentag, Datum, Wetter-Icon (64×64), Max/Min-Temp,
 * Niederschlag, Wind.
 */

#include "womo_forecast_modal.h"
#include "womo_locale.h"
#include "womo_place_dialog.h"
#include "storage/womo_sd.h"
#include "network/womo_weather_warn.h"
#include "misc/cache/instance/lv_image_cache.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_heap_caps.h"
#include "womo_fonts_german.h"

static const char *TAG = "forecast_modal";

/* ── Dimensionen ──────────────────────────────────────────── */
#define MODAL_W     640
#define MODAL_H     420
#define HDR_H        48
#define COL_COUNT     5
#define COL_W       118   /* Spaltenbreite */
#define COL_GAP       5   /* Abstand zwischen Spalten */
#define SIDE_PAD      8   /* Rand links + rechts */
#define ICON_SIZE    64

/* ── Warnbereich (unterhalb der 5 Spalten) ──────────────────── */
#define WARN_MAX_DISPLAY   3
#define WARN_Y0            280   /* HDR_H(48) + COL_CONTENT_Y0(12) + COL_CONTENT_H(252) - 20px */
#define WARN_DOT_SZ        12
#define WARN_ROW_H         24

#define WEATHER_ICON_DIR "/sdcard/images/weather-icons/black"

/* ── Interne Zustandsvariablen ───────────────────────────── */
static lv_obj_t *s_overlay   = NULL;
static lv_obj_t *s_panel     = NULL;
static lv_obj_t *s_title_lbl = NULL;
static lv_obj_t *s_loc_lbl   = NULL;  /* Ortsname im Header */
/* Header-Sonnenzeiten: [☀-sym] [↑-sym] [SR-Label] [↓-sym] [SS-Label]
 * ☀ = Material wb_sunny U+E430, ↑ = arrow_upward U+E5D8, ↓ = arrow_downward U+E5DB */
static lv_obj_t *s_hdr_ico_sun = NULL;  /* Material-Label wb_sunny (Outlined) */
static lv_obj_t *s_hdr_ico_up  = NULL;  /* Material-Label arrow_upward (Outlined) */
static lv_obj_t *s_hdr_lbl_sr  = NULL;  /* "HH:MM" Sonnenaufgang */
static lv_obj_t *s_hdr_ico_dn  = NULL;  /* Material-Label arrow_downward (Outlined) */
static lv_obj_t *s_hdr_lbl_ss  = NULL;  /* "HH:MM" Sonnenuntergang */

/* Gespeicherte Standort-/Sonnenwerte für nachträgliches Öffnen */
static char    s_location[64] = "";
static uint8_t s_sr_h = 0, s_sr_m = 0, s_ss_h = 0, s_ss_m = 0;

/* Pro Spalte: Icon-Objekt und Temp/Prec/Wind-Labels */
static lv_obj_t *s_day_lbl  [COL_COUNT];
static lv_obj_t *s_date_lbl [COL_COUNT];
static lv_obj_t *s_icon_img [COL_COUNT];
static lv_obj_t *s_tmax_lbl [COL_COUNT];
static lv_obj_t *s_tmin_lbl [COL_COUNT];
static lv_obj_t *s_prec_lbl [COL_COUNT];
static lv_obj_t *s_wind_lbl [COL_COUNT];
static lv_obj_t *s_rain_lbl [COL_COUNT];
static lv_obj_t *s_sun_lbl  [COL_COUNT];

/* PNG-Puffer für Icons (wird beim Schließen freigegeben) */
typedef struct {
    uint8_t       *png_buf;
    lv_image_dsc_t img_dsc;
} day_icon_t;
static day_icon_t s_icons[COL_COUNT];

/* Kleine Daten-Icons (einmal geladen, alle Spalten teilen sich das Bild)
 * SD-Dateien: WEATHER_ICON_DIR/ic_rain_prob.png  – Regentropfen (Wahrscheinlichkeit)
 *                              ic_precip.png      – Regen mm
 *                              ic_sun_h.png       – Sonne (Stunden)
 *                              ic_wind.png        – Wind
 * Empfohlene Größe: 16×16 px, RGBA-PNG */

/* Icon-Label für Sonnenstunden pro Spalte (Material-Font wb_sunny Outlined) */
static lv_obj_t *s_sunh_ico [COL_COUNT];
static lv_obj_t *s_rain_ico [COL_COUNT];  /* water_drop vor Regenwahrscheinlichkeit */
static lv_obj_t *s_wind_ico [COL_COUNT];  /* air vor Windgeschwindigkeit */

/* ── Warnbereich ────────────────────────────────────────────── */
static womo_weather_warn_result_t s_warn_result  = {0};
static lv_obj_t *s_warn_src_lbl                  = NULL;
static lv_obj_t *s_warn_hdr_lbl                  = NULL;
static lv_obj_t *s_warn_dot [WARN_MAX_DISPLAY]   = {0};
static lv_obj_t *s_warn_text[WARN_MAX_DISPLAY]   = {0};
static lv_obj_t *s_warn_more_lbl                 = NULL;

/* ── WMO-Code → Icon-Dateiname ──────────────────────────── */
static const char *forecast_wmo_icon(int code)
{
    if (code == 0)                        return "sunny.png";
    if (code <= 2)                        return "partlycloudy.png";
    if (code == 3)                        return "cloudy.png";
    if (code == 45 || code == 48)         return "fog.png";
    if (code >= 51 && code <= 57)         return "chancerain.png";
    if (code >= 61 && code <= 65)         return "rain.png";
    if (code == 66 || code == 67)         return "sleet.png";
    if (code == 71)                       return "chancesnow.png";
    if (code >= 73 && code <= 77)         return "snow.png";
    if (code >= 80 && code <= 82)         return "rain.png";
    if (code == 85)                       return "chancesnow.png";
    if (code == 86)                       return "snow.png";
    if (code >= 95)                       return "tstorms.png";
    return "unknown.png";
}

/* ── Datum "YYYY-MM-DD" → Wochentag (0=So…6=Sa) ─────────── */
static int date_weekday(const char *date)
{
    if (!date || strlen(date) < 10) return -1;
    struct tm tm = {0};
    int y, m, d;
    if (sscanf(date, "%d-%d-%d", &y, &m, &d) != 3) return -1;
    tm.tm_year = y - 1900;
    tm.tm_mon  = m - 1;
    tm.tm_mday = d;
    time_t t = mktime(&tm);
    if (t == (time_t)-1) return -1;
    return (int)tm.tm_wday;   /* mktime füllt tm_wday */
}

/* ── Icon vom SD-Laufwerk laden ─────────────────────────── */
static void load_icon(int col, const char *filename)
{
    if (col < 0 || col >= COL_COUNT) return;

    /* Alten Puffer freigeben */
    if (s_icons[col].png_buf) {
        lv_image_cache_drop(&s_icons[col].img_dsc);
        heap_caps_free(s_icons[col].png_buf);
        s_icons[col].png_buf = NULL;
    }

    if (!womo_sd_is_mounted() || !filename) {
        lv_obj_add_flag(s_icon_img[col], LV_OBJ_FLAG_HIDDEN);
        return;
    }

    char path[128];
    snprintf(path, sizeof(path), "%s/%s", WEATHER_ICON_DIR, filename);

    FILE *fp = fopen(path, "rb");
    if (!fp) {
        /* Retry einmal (SPIFFS/FatFS busy) */
        vTaskDelay(pdMS_TO_TICKS(50));
        fp = fopen(path, "rb");
    }
    if (!fp) {
        ESP_LOGW(TAG, "Icon not found: %s", path);
        lv_obj_add_flag(s_icon_img[col], LV_OBJ_FLAG_HIDDEN);
        return;
    }

    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    rewind(fp);

    if (sz <= 0 || sz > 32768) {
        ESP_LOGW(TAG, "Unexpected icon size: %ld", sz);
        fclose(fp);
        lv_obj_add_flag(s_icon_img[col], LV_OBJ_FLAG_HIDDEN);
        return;
    }

    uint8_t *buf = heap_caps_malloc((size_t)sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) {
        buf = malloc((size_t)sz);
    }
    if (!buf) {
        ESP_LOGE(TAG, "OOM for icon %s", filename);
        fclose(fp);
        lv_obj_add_flag(s_icon_img[col], LV_OBJ_FLAG_HIDDEN);
        return;
    }

    if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        ESP_LOGW(TAG, "Short read: %s", path);
        free(buf);
        fclose(fp);
        lv_obj_add_flag(s_icon_img[col], LV_OBJ_FLAG_HIDDEN);
        return;
    }
    fclose(fp);

    s_icons[col].png_buf              = buf;
    s_icons[col].img_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    s_icons[col].img_dsc.header.w     = 0;
    s_icons[col].img_dsc.header.h     = 0;
    s_icons[col].img_dsc.data_size    = (uint32_t)sz;
    s_icons[col].img_dsc.header.cf    = LV_COLOR_FORMAT_RAW_ALPHA;
    s_icons[col].img_dsc.data         = buf;

    lv_img_set_src(s_icon_img[col], &s_icons[col].img_dsc);
    lv_obj_clear_flag(s_icon_img[col], LV_OBJ_FLAG_HIDDEN);
}

/* ── Puffer aller Icons freigeben ───────────────────────── */
static void free_icons(void)
{
    for (int i = 0; i < COL_COUNT; i++) {
        if (s_icons[i].png_buf) {
            lv_image_cache_drop(&s_icons[i].img_dsc);
            heap_caps_free(s_icons[i].png_buf);
            s_icons[i].png_buf = NULL;
        }
    }
}



/* ── Spalten mit Forecast-Daten füllen ─────────────────── */
static void fill_columns(const womo_weather_forecast_t *forecast)
{
    for (int i = 0; i < COL_COUNT; i++) {
        if (!forecast || !forecast->valid || !forecast->day[i].valid) {
            lv_label_set_text(s_day_lbl[i],  "--");
            lv_label_set_text(s_date_lbl[i], "--");
            lv_label_set_text(s_tmax_lbl[i], "--°");
            lv_label_set_text(s_tmin_lbl[i], "--°");
            lv_label_set_text(s_prec_lbl[i], "--");
            lv_label_set_text(s_wind_lbl[i], "--");
            lv_label_set_text(s_rain_lbl[i], "--");
            lv_label_set_text(s_sun_lbl[i],  "--");
            lv_obj_add_flag(s_icon_img[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }

        const womo_weather_forecast_day_t *d = &forecast->day[i];

        /* Wochentag */
        int wd = date_weekday(d->date);
        if (wd >= 0) {
            lv_label_set_text(s_day_lbl[i], womo_locale_get_string(STR_WEEKDAY_SUN + wd));
        } else {
            lv_label_set_text(s_day_lbl[i], d->date);
        }

        /* Datum "TT.MM" */
        {
            int y, m, day;
            char date_buf[8] = "--";
            if (sscanf(d->date, "%d-%d-%d", &y, &m, &day) == 3) {
                snprintf(date_buf, sizeof(date_buf), "%02d.%02d.", day, m);
            }
            lv_label_set_text(s_date_lbl[i], date_buf);
        }

        /* Temperaturen */
        {
            char buf[10];
            snprintf(buf, sizeof(buf), "%.0f°", d->temp_max_c);
            lv_label_set_text(s_tmax_lbl[i], buf);
            snprintf(buf, sizeof(buf), "%.0f°", d->temp_min_c);
            lv_label_set_text(s_tmin_lbl[i], buf);
        }

        /* Regenwahrscheinlichkeit */
        {
            char buf[8];
            snprintf(buf, sizeof(buf), "%d %%", d->rain_prob_pct);
            lv_label_set_text(s_rain_lbl[i], buf);
        }

        /* Niederschlag */
        {
            char buf[12];
            if (d->precip_mm >= 0.1f) {
                snprintf(buf, sizeof(buf), "%.1f mm", d->precip_mm);
            } else {
                snprintf(buf, sizeof(buf), "0 mm");
            }
            lv_label_set_text(s_prec_lbl[i], buf);
        }

        /* Sonnenstunden */
        {
            char buf[10];
            snprintf(buf, sizeof(buf), "%.1f h", d->sunshine_h);
            lv_label_set_text(s_sun_lbl[i], buf);
        }

        /* Wind */
        {
            char buf[12];
            snprintf(buf, sizeof(buf), "%.1f m/s", d->wind_max_ms);
            lv_label_set_text(s_wind_lbl[i], buf);
        }

        /* Icon */
        load_icon(i, forecast_wmo_icon(d->weather_code));
    }
}

/* ── Hilfsfunktion: Modal schließen ─────────────────────── */
static void close_modal(void)
{
    if (!s_overlay) return;
    womo_place_dialog_close();
    free_icons();
    lv_obj_del_async(s_overlay);
    s_overlay      = NULL;
    s_panel        = NULL;
    s_title_lbl    = NULL;
    s_loc_lbl      = NULL;
    s_hdr_ico_sun  = NULL;
    s_hdr_ico_up   = NULL;
    s_hdr_lbl_sr   = NULL;
    s_hdr_ico_dn   = NULL;
    s_hdr_lbl_ss   = NULL;
    s_warn_hdr_lbl = NULL;
    s_warn_more_lbl = NULL;
    s_warn_src_lbl = NULL;
    for (int i = 0; i < WARN_MAX_DISPLAY; i++) {
        s_warn_dot[i]  = NULL;
        s_warn_text[i] = NULL;
    }
    for (int i = 0; i < COL_COUNT; i++) {
        s_day_lbl[i] = s_date_lbl[i] = s_icon_img[i] = NULL;
        s_tmax_lbl[i] = s_tmin_lbl[i] = s_prec_lbl[i] = s_wind_lbl[i] = NULL;
        s_rain_lbl[i] = s_sun_lbl[i] = NULL;
        s_sunh_ico[i] = s_rain_ico[i] = s_wind_ico[i] = NULL;
    }
}

static void close_btn_cb(lv_event_t *e)   { (void)e; close_modal(); }
/* Ortsname oder Stift-Knopf → Dialog „Standort“ (Ortssuche) */
static void place_btn_cb(lv_event_t *e)   { (void)e; womo_place_dialog_show(lv_screen_active()); }

/* Farben nach DWD-Stufen: 1 gelb, 2 orange, 3 rot, 4 violett */
static uint32_t warn_level_color(uint8_t sev)
{
    switch (sev) {
    case WOMO_WARN_SEV_EXTREME:  return 0x8E24AA;
    case WOMO_WARN_SEV_SEVERE:   return 0xC62828;
    case WOMO_WARN_SEV_MODERATE: return 0xFB8C00;
    default:                     return 0xFDD835;
    }
}

/* ── Warnbereich: Widgets aufbauen ──────────────────────────── */
static void build_warn_section(lv_obj_t *col_frame)
{
    /* Trennlinie */
    lv_obj_t *sep = lv_obj_create(col_frame);
    lv_obj_set_size(sep, MODAL_W - 16, 1);
    lv_obj_set_pos(sep, 8, WARN_Y0 + 4);
    lv_obj_set_style_bg_color(sep, lv_color_hex(0x999999), 0);
    lv_obj_set_style_bg_opa(sep, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sep, 0, 0);
    lv_obj_set_style_pad_all(sep, 0, 0);
    lv_obj_set_style_radius(sep, 0, 0);
    lv_obj_clear_flag(sep, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    /* Kopfzeile ("Keine Wetterwarnungen" / "⚠ N Warnung(en)") */
    s_warn_hdr_lbl = lv_label_create(col_frame);
    lv_label_set_text(s_warn_hdr_lbl, womo_locale_get_string(STR_WARN_NONE));
    lv_obj_set_style_text_font(s_warn_hdr_lbl, &lv_font_montserrat_14_german, 0);
    lv_obj_set_style_text_color(s_warn_hdr_lbl, lv_color_hex(0x546E7A), 0);
    lv_obj_set_size(s_warn_hdr_lbl, MODAL_W - 20, 16);
    lv_obj_set_pos(s_warn_hdr_lbl, 10, WARN_Y0 + 14);

    /* Warnung-Zeilen */
    for (int i = 0; i < WARN_MAX_DISPLAY; i++) {
        int row_y = WARN_Y0 + 34 + i * WARN_ROW_H;

        /* Severity-Indikator (gefüllter Kreis) */
        s_warn_dot[i] = lv_obj_create(col_frame);
        lv_obj_remove_style_all(s_warn_dot[i]);
        lv_obj_set_size(s_warn_dot[i], WARN_DOT_SZ, WARN_DOT_SZ);
        lv_obj_set_pos(s_warn_dot[i], 10, row_y + (WARN_ROW_H - WARN_DOT_SZ) / 2);
        lv_obj_set_style_radius(s_warn_dot[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(s_warn_dot[i], LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(s_warn_dot[i], lv_color_hex(0xFB8C00), 0);
        lv_obj_clear_flag(s_warn_dot[i], LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(s_warn_dot[i], LV_OBJ_FLAG_HIDDEN);

        /* Text: "Titel  |  von - bis" */
        s_warn_text[i] = lv_label_create(col_frame);
        lv_label_set_text(s_warn_text[i], "");
        lv_label_set_long_mode(s_warn_text[i], LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(s_warn_text[i], &lv_font_montserrat_12_german, 0);
        lv_obj_set_style_text_color(s_warn_text[i], lv_color_hex(0x333333), 0);
        lv_obj_set_size(s_warn_text[i], MODAL_W - 36, 16);
        lv_obj_set_pos(s_warn_text[i], 28, row_y + (WARN_ROW_H - 16) / 2);
        lv_obj_add_flag(s_warn_text[i], LV_OBJ_FLAG_HIDDEN);
    }

    /* "+ N weitere..." Label */
    s_warn_more_lbl = lv_label_create(col_frame);
    lv_label_set_text(s_warn_more_lbl, "");
    lv_obj_set_style_text_font(s_warn_more_lbl, &lv_font_montserrat_12_german, 0);
    lv_obj_set_style_text_color(s_warn_more_lbl, lv_color_hex(0x757575), 0);
    lv_obj_set_size(s_warn_more_lbl, 140, 14);
    lv_obj_set_pos(s_warn_more_lbl, 28, WARN_Y0 + 34 + WARN_MAX_DISPLAY * WARN_ROW_H + 2);
    lv_obj_add_flag(s_warn_more_lbl, LV_OBJ_FLAG_HIDDEN);

    /* Herkunftshinweis: eigene Auswertung, keine amtliche Warnung */
    s_warn_src_lbl = lv_label_create(col_frame);
    lv_label_set_text(s_warn_src_lbl, womo_locale_get_string(STR_WARN_SOURCE));
    lv_label_set_long_mode(s_warn_src_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(s_warn_src_lbl, &lv_font_montserrat_12_german, 0);
    lv_obj_set_style_text_color(s_warn_src_lbl, lv_color_hex(0x757575), 0);
    lv_obj_set_style_text_align(s_warn_src_lbl, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_size(s_warn_src_lbl, MODAL_W - 180, 14);
    lv_obj_set_pos(s_warn_src_lbl, 170, WARN_Y0 + 34 + WARN_MAX_DISPLAY * WARN_ROW_H + 2);
    lv_obj_add_flag(s_warn_src_lbl, LV_OBJ_FLAG_HIDDEN);
}

/* ── Warnbereich: Daten einsetzen ───────────────────────────── */
static void update_warn_section(void)
{
    if (!s_warn_hdr_lbl) return;

    uint8_t count = s_warn_result.valid ? s_warn_result.count : 0;

    if (count == 0) {
        lv_label_set_text(s_warn_hdr_lbl, womo_locale_get_string(STR_WARN_NONE));
        lv_obj_set_style_text_color(s_warn_hdr_lbl, lv_color_hex(0x546E7A), 0);
        for (int i = 0; i < WARN_MAX_DISPLAY; i++) {
            if (s_warn_dot[i])  lv_obj_add_flag(s_warn_dot[i],  LV_OBJ_FLAG_HIDDEN);
            if (s_warn_text[i]) lv_obj_add_flag(s_warn_text[i], LV_OBJ_FLAG_HIDDEN);
        }
        if (s_warn_more_lbl) lv_obj_add_flag(s_warn_more_lbl, LV_OBJ_FLAG_HIDDEN);
        if (s_warn_src_lbl)  lv_obj_add_flag(s_warn_src_lbl,  LV_OBJ_FLAG_HIDDEN);
        return;
    }

    /* Kopfzeile mit Anzahl; Gelb ist auf hellem Grund schlecht lesbar → dunkles Gelb */
    {
        char hdr[48];
        snprintf(hdr, sizeof(hdr),
                 womo_locale_get_string(count == 1 ? STR_WARN_HDR_ONE : STR_WARN_HDR_MANY),
                 count);
        lv_label_set_text(s_warn_hdr_lbl, hdr);
        uint32_t hdr_color = (s_warn_result.max_severity <= WOMO_WARN_SEV_MINOR)
                             ? 0xF57F17 : warn_level_color(s_warn_result.max_severity);
        lv_obj_set_style_text_color(s_warn_hdr_lbl, lv_color_hex(hdr_color), 0);
    }

    /* Bis zu WARN_MAX_DISPLAY Zeilen (Liste ist absteigend nach Stufe sortiert) */
    int shown = (count < WARN_MAX_DISPLAY) ? count : WARN_MAX_DISPLAY;
    for (int i = 0; i < shown; i++) {
        const womo_weather_warning_t *w = &s_warn_result.warnings[i];

        lv_obj_set_style_bg_color(s_warn_dot[i], lv_color_hex(warn_level_color(w->severity)), 0);
        lv_obj_clear_flag(s_warn_dot[i],  LV_OBJ_FLAG_HIDDEN);

        char title[64], when[32], row_buf[112];
        womo_weather_warn_format(w, title, sizeof(title), when, sizeof(when));
        snprintf(row_buf, sizeof(row_buf), "%s  |  %s", title, when);
        lv_label_set_text(s_warn_text[i], row_buf);
        lv_obj_clear_flag(s_warn_text[i], LV_OBJ_FLAG_HIDDEN);
    }
    if (s_warn_src_lbl) {
        lv_label_set_text(s_warn_src_lbl, womo_locale_get_string(STR_WARN_SOURCE));
        lv_obj_clear_flag(s_warn_src_lbl, LV_OBJ_FLAG_HIDDEN);
    }

    /* Restliche Zeilen ausblenden */
    for (int i = shown; i < WARN_MAX_DISPLAY; i++) {
        if (s_warn_dot[i])  lv_obj_add_flag(s_warn_dot[i],  LV_OBJ_FLAG_HIDDEN);
        if (s_warn_text[i]) lv_obj_add_flag(s_warn_text[i], LV_OBJ_FLAG_HIDDEN);
    }

    /* "+ N weitere" wenn mehr als WARN_MAX_DISPLAY Warnungen */
    if (count > WARN_MAX_DISPLAY) {
        char more_buf[32];
        snprintf(more_buf, sizeof(more_buf), womo_locale_get_string(STR_WARN_MORE),
                 (unsigned)(count - WARN_MAX_DISPLAY));
        lv_label_set_text(s_warn_more_lbl, more_buf);
        lv_obj_clear_flag(s_warn_more_lbl, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_warn_more_lbl, LV_OBJ_FLAG_HIDDEN);
    }
}

/* ─────────────────────────────────────────────────────────── */
/*  Public API                                                 */
/* ─────────────────────────────────────────────────────────── */

bool womo_forecast_modal_is_open(void)
{
    return s_overlay != NULL;
}

void womo_forecast_modal_close(void)
{
    close_modal();
}

void womo_forecast_modal_update(const womo_weather_forecast_t *forecast)
{
    if (!s_overlay) return;
    fill_columns(forecast);
}

void womo_forecast_modal_set_warnings(const womo_weather_warn_result_t *result)
{
    if (result) {
        s_warn_result = *result;
    } else {
        memset(&s_warn_result, 0, sizeof(s_warn_result));
    }
    /* Wenn das Modal gerade offen ist → sofort aktualisieren */
    if (s_overlay) {
        update_warn_section();
    }
}

void womo_forecast_modal_set_location(const char *location,
                                      uint8_t sr_h, uint8_t sr_m,
                                      uint8_t ss_h, uint8_t ss_m)
{
    /* Werte immer speichern (auch wenn Modal noch nicht offen).
     * NULL = Ortsname behalten, "" = Ortsname löschen */
    if (location) {
        strlcpy(s_location, location, sizeof(s_location));
    }
    s_sr_h = sr_h; s_sr_m = sr_m;
    s_ss_h = ss_h; s_ss_m = ss_m;

    if (!s_overlay) return;

    if (s_loc_lbl) {
        lv_label_set_text(s_loc_lbl, s_location);
    }
    /* Zeitlabels im Header aktualisieren */
    if (s_hdr_lbl_sr) {
        char tbuf[8];
        snprintf(tbuf, sizeof(tbuf), "%02u:%02u", sr_h, sr_m);
        lv_label_set_text(s_hdr_lbl_sr, tbuf);
    }
    if (s_hdr_lbl_ss) {
        char tbuf[8];
        snprintf(tbuf, sizeof(tbuf), "%02u:%02u", ss_h, ss_m);
        lv_label_set_text(s_hdr_lbl_ss, tbuf);
    }
}

void womo_forecast_modal_show(lv_obj_t *parent, const womo_weather_forecast_t *forecast)
{
    if (s_overlay) {
        lv_obj_move_foreground(s_overlay);
        fill_columns(forecast);
        return;
    }

    /* ── Overlay ────────────────────────────────────────── */
    s_overlay = lv_obj_create(parent);
    lv_obj_set_size(s_overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(s_overlay, 0, 0);
    lv_obj_set_style_bg_color(s_overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_overlay, LV_OPA_50, 0);
    lv_obj_set_style_border_width(s_overlay, 0, 0);
    lv_obj_set_style_pad_all(s_overlay, 0, 0);
    lv_obj_clear_flag(s_overlay, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    /* ── Panel ──────────────────────────────────────────── */
    s_panel = lv_obj_create(s_overlay);
    lv_obj_set_size(s_panel, MODAL_W, MODAL_H);
    lv_obj_align(s_panel, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(s_panel, lv_color_hex(0xF5F5F5), 0);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_panel, 12, 0);
    lv_obj_set_style_border_width(s_panel, 1, 0);
    lv_obj_set_style_border_color(s_panel, lv_color_hex(0xBBBBBB), 0);
    lv_obj_set_style_pad_all(s_panel, 0, 0);
    lv_obj_clear_flag(s_panel, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    /* ── Kopfzeile ──────────────────────────────────────── */
    lv_obj_t *header = lv_obj_create(s_panel);
    lv_obj_set_size(header, MODAL_W, HDR_H);
    lv_obj_set_pos(header, 0, 0);
    lv_obj_set_style_bg_color(header, lv_color_hex(0x1565C0), 0);
    lv_obj_set_style_bg_opa(header, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(header, 0, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_pad_all(header, 0, 0);
    lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    /* Titel "5-Tage Vorhersage" links im Header – wie Sonnenzeiten: feste Höhe + manuelles Y */
    s_title_lbl = lv_label_create(header);
    lv_label_set_text(s_title_lbl, womo_locale_get_string(STR_FORECAST_TITLE));
    lv_obj_set_style_text_color(s_title_lbl, lv_color_white(), 0);
    lv_obj_set_style_text_font(s_title_lbl, &lv_font_montserrat_16_german, 0);
    lv_obj_set_size(s_title_lbl, 200, 20);
    lv_obj_set_style_text_align(s_title_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_opa(s_title_lbl, LV_OPA_COVER, 0);
    lv_obj_set_pos(s_title_lbl, 16, (HDR_H - 20) / 2);

    /* Ortsname mittig im Header – wie Sonnenzeiten: feste Höhe + manuelles Y */
    s_loc_lbl = lv_label_create(header);
    lv_label_set_text(s_loc_lbl, s_location[0] ? s_location : "");
    lv_obj_set_style_text_color(s_loc_lbl, lv_color_white(), 0);
    lv_obj_set_style_text_font(s_loc_lbl, &lv_font_montserrat_20_german, 0);
    lv_obj_set_size(s_loc_lbl, 220, 24);
    lv_obj_set_style_text_align(s_loc_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(s_loc_lbl, (MODAL_W - 220) / 2 - 20, (HDR_H - 24) / 2);
    lv_label_set_long_mode(s_loc_lbl, LV_LABEL_LONG_DOT);
    lv_obj_add_flag(s_loc_lbl, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_loc_lbl, place_btn_cb, LV_EVENT_CLICKED, NULL);

    /* Stift-Knopf rechts neben dem Ortsnamen (endet vor dem Sonnen-Symbol bei x=448) */
    lv_obj_t *place_btn = lv_btn_create(header);
    lv_obj_set_size(place_btn, 30, 30);
    lv_obj_set_pos(place_btn, (MODAL_W - 220) / 2 - 20 + 220 + 2, (HDR_H - 30) / 2);
    lv_obj_set_style_bg_color(place_btn, lv_color_hex(0x0D47A1), 0);
    lv_obj_set_style_radius(place_btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(place_btn, 0, 0);
    lv_obj_set_style_shadow_width(place_btn, 0, 0);
    lv_obj_set_style_pad_all(place_btn, 0, 0);
    lv_obj_add_event_cb(place_btn, place_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *place_lbl = lv_label_create(place_btn);
    lv_label_set_text(place_lbl, LV_SYMBOL_EDIT);
    lv_obj_set_style_text_font(place_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(place_lbl, lv_color_white(), 0);
    lv_obj_center(place_lbl);

    /* Sonnenzeiten rechts im Header: [☀] [↑] [SR] [↓] [SS]
     * Layout von rechts (Close-Btn endet bei x=632):
     * SS-Zeit x=554 | ↓-sym x=538 | SR-Zeit x=498 | ↑-sym x=482 | ☀-sym x=466
     * Symbole: Material-Font 16 px Outlined (wb_sunny U+E430, arrow_upward U+E5D8, arrow_downward U+E5DB) */
    #define HDR_LBL_Y   ((HDR_H - 16) / 2)

    s_hdr_ico_sun = lv_label_create(header);
    lv_label_set_text(s_hdr_ico_sun, "\xee\x90\xb0");  /* Material Outlined: wb_sunny U+E430 */
    lv_obj_set_style_text_color(s_hdr_ico_sun, lv_color_hex(0xFFEE88), 0);
    lv_obj_set_style_text_font(s_hdr_ico_sun, &Material, 0);
    lv_obj_set_pos(s_hdr_ico_sun, MODAL_W - 192, HDR_LBL_Y);

    s_hdr_ico_up = lv_label_create(header);
    lv_label_set_text(s_hdr_ico_up, "\xee\x97\x98");   /* Material Outlined: arrow_upward U+E5D8 */
    lv_obj_set_style_text_color(s_hdr_ico_up, lv_color_hex(0xFFEE88), 0);
    lv_obj_set_style_text_font(s_hdr_ico_up, &Material, 0);
    lv_obj_set_pos(s_hdr_ico_up, MODAL_W - 174, HDR_LBL_Y);

    s_hdr_lbl_sr = lv_label_create(header);
    { char tbuf[8]; snprintf(tbuf, sizeof(tbuf), "%02u:%02u", s_sr_h, s_sr_m); lv_label_set_text(s_hdr_lbl_sr, tbuf); }
    lv_obj_set_style_text_color(s_hdr_lbl_sr, lv_color_hex(0xFFEE88), 0);
    lv_obj_set_style_text_font(s_hdr_lbl_sr, &lv_font_montserrat_14, 0);
    lv_obj_set_pos(s_hdr_lbl_sr, MODAL_W - 156, HDR_LBL_Y);

    s_hdr_ico_dn = lv_label_create(header);
    lv_label_set_text(s_hdr_ico_dn, "\xee\x97\x9b");   /* Material Outlined: arrow_downward U+E5DB */
    lv_obj_set_style_text_color(s_hdr_ico_dn, lv_color_hex(0xFFEE88), 0);
    lv_obj_set_style_text_font(s_hdr_ico_dn, &Material, 0);
    lv_obj_set_pos(s_hdr_ico_dn, MODAL_W - 114, HDR_LBL_Y);

    s_hdr_lbl_ss = lv_label_create(header);
    { char tbuf[8]; snprintf(tbuf, sizeof(tbuf), "%02u:%02u", s_ss_h, s_ss_m); lv_label_set_text(s_hdr_lbl_ss, tbuf); }
    lv_obj_set_style_text_color(s_hdr_lbl_ss, lv_color_hex(0xFFEE88), 0);
    lv_obj_set_style_text_font(s_hdr_lbl_ss, &lv_font_montserrat_14, 0);
    lv_obj_set_pos(s_hdr_lbl_ss, MODAL_W - 96, HDR_LBL_Y);

    /* Schliessen-Button */
    lv_obj_t *close_btn = lv_btn_create(header);
    lv_obj_set_size(close_btn, 36, 32);
    lv_obj_align(close_btn, LV_ALIGN_RIGHT_MID, -8, 0);
    lv_obj_set_style_bg_color(close_btn, lv_color_hex(0xC62828), 0);
    lv_obj_set_style_radius(close_btn, 4, 0);
    lv_obj_set_style_border_width(close_btn, 0, 0);
    lv_obj_set_style_pad_all(close_btn, 0, 0);
    lv_obj_t *close_lbl = lv_label_create(close_btn);
    lv_label_set_text(close_lbl, LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_color(close_lbl, lv_color_white(), 0);
    lv_obj_center(close_lbl);
    lv_obj_add_event_cb(close_btn, close_btn_cb, LV_EVENT_CLICKED, NULL);

    /* ── Inhaltsbereich: exakt wie Header aufgebaut (lv_obj_set_pos, radius=0, pad=0) ── */
    /* Inhaltshöhe: Summe aller y-Schritte + letzte Elementhöhe = 252 px              */
    #define COL_CONTENT_H    252
    #define COL_CONTENT_Y0   12   /* direkt unter dem Header */
    /* col_frame: direkt auf s_panel, identische Struktur wie header */
    lv_obj_t *col_frame = lv_obj_create(s_panel);
    lv_obj_set_size(col_frame, MODAL_W, MODAL_H - HDR_H);
    lv_obj_set_pos(col_frame, 0, HDR_H);
    lv_obj_set_style_bg_opa(col_frame, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(col_frame, 0, 0);
    lv_obj_set_style_pad_all(col_frame, 0, 0);
    lv_obj_set_style_radius(col_frame, 0, 0);
    lv_obj_clear_flag(col_frame, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    ESP_LOGI(TAG, "col_frame: HDR_H=%d COL_CONTENT_Y0=%d COL_CONTENT_H=%d",
             HDR_H, COL_CONTENT_Y0, COL_CONTENT_H);

    /* ── Trennlinien zwischen Spalten ── */
    for (int i = 1; i < COL_COUNT; i++) {
        int x_div = SIDE_PAD + i * (COL_W + COL_GAP) - COL_GAP / 2 - 1;
        lv_obj_t *div = lv_obj_create(col_frame);
        lv_obj_set_size(div, 1, COL_CONTENT_H);
        lv_obj_set_pos(div, x_div, COL_CONTENT_Y0);
        lv_obj_set_style_bg_color(div, lv_color_hex(0xCCCCCC), 0);
        lv_obj_set_style_bg_opa(div, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(div, 0, 0);
        lv_obj_set_style_pad_all(div, 0, 0);
        lv_obj_set_style_radius(div, 0, 0);
        lv_obj_clear_flag(div, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    }

    /* ── 5 Tages-Spalten aufbauen ── */
    for (int i = 0; i < COL_COUNT; i++) {
        int x = SIDE_PAD + i * (COL_W + COL_GAP);
        int y = COL_CONTENT_Y0;

        /* Heute-Highlight */
        if (i == 0) {
            lv_obj_t *hl = lv_obj_create(col_frame);
            lv_obj_set_size(hl, COL_W + 2, COL_CONTENT_H + 4);
            lv_obj_set_pos(hl, x - 1, COL_CONTENT_Y0 - 2);
            lv_obj_set_style_bg_color(hl, lv_color_hex(0xE3F2FD), 0);
            lv_obj_set_style_bg_opa(hl, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(hl, 4, 0);
            lv_obj_set_style_border_width(hl, 1, 0);
            lv_obj_set_style_border_color(hl, lv_color_hex(0x90CAF9), 0);
            lv_obj_set_style_pad_all(hl, 0, 0);
            lv_obj_clear_flag(hl, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        }

        /* Wochentag */
        s_day_lbl[i] = lv_label_create(col_frame);
        lv_label_set_text(s_day_lbl[i], "--");
        lv_obj_set_style_text_font(s_day_lbl[i], &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(s_day_lbl[i], lv_color_hex(0x1565C0), 0);
        lv_obj_set_size(s_day_lbl[i], COL_W, 20);
        lv_obj_set_style_text_align(s_day_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(s_day_lbl[i], x, y);
        y += 22;

        /* Datum */
        s_date_lbl[i] = lv_label_create(col_frame);
        lv_label_set_text(s_date_lbl[i], "--");
        lv_obj_set_style_text_font(s_date_lbl[i], &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(s_date_lbl[i], lv_color_hex(0x757575), 0);
        lv_obj_set_size(s_date_lbl[i], COL_W, 16);
        lv_obj_set_style_text_align(s_date_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(s_date_lbl[i], x, y);
        y += 20;

        /* Icon */
        s_icon_img[i] = lv_img_create(col_frame);
        lv_obj_set_size(s_icon_img[i], ICON_SIZE, ICON_SIZE);
        lv_obj_set_pos(s_icon_img[i], x + (COL_W - ICON_SIZE) / 2, y);
        lv_obj_add_flag(s_icon_img[i], LV_OBJ_FLAG_HIDDEN);
        y += ICON_SIZE + 6;

        /* Max-Temperatur */
        s_tmax_lbl[i] = lv_label_create(col_frame);
        lv_label_set_text(s_tmax_lbl[i], "--°");
        lv_obj_set_style_text_font(s_tmax_lbl[i], &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(s_tmax_lbl[i], lv_color_hex(0xC62828), 0);
        lv_obj_set_size(s_tmax_lbl[i], COL_W, 20);
        lv_obj_set_style_text_align(s_tmax_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(s_tmax_lbl[i], x, y);
        y += 22;

        /* Min-Temperatur */
        s_tmin_lbl[i] = lv_label_create(col_frame);
        lv_label_set_text(s_tmin_lbl[i], "--°");
        lv_obj_set_style_text_font(s_tmin_lbl[i], &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(s_tmin_lbl[i], lv_color_hex(0x1565C0), 0);
        lv_obj_set_size(s_tmin_lbl[i], COL_W, 20);
        lv_obj_set_style_text_align(s_tmin_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(s_tmin_lbl[i], x, y);
        y += 22;

        /* ── Horizontale Trennlinie zwischen Temp-Block und Daten-Block ── */
        {
            lv_obj_t *hdiv = lv_obj_create(col_frame);
            lv_obj_set_size(hdiv, COL_W - 8, 1);
            lv_obj_set_pos(hdiv, x + 4, y + 2);
            lv_obj_set_style_bg_color(hdiv, lv_color_hex(0xBBBBBB), 0);
            lv_obj_set_style_bg_opa(hdiv, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(hdiv, 0, 0);
            lv_obj_set_style_pad_all(hdiv, 0, 0);
            lv_obj_set_style_radius(hdiv, 0, 0);
            lv_obj_clear_flag(hdiv, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        }
        y += 8;

        /* Regenwahrscheinlichkeit – water_drop Icon + Wert */
        s_rain_ico[i] = lv_label_create(col_frame);
        lv_label_set_text(s_rain_ico[i], "\xee\x9e\x98");  /* Material Outlined: water_drop U+E798 */
        lv_obj_set_style_text_font(s_rain_ico[i], &Material, 0);
        lv_obj_set_style_text_color(s_rain_ico[i], lv_color_hex(0x0277BD), 0);
        lv_obj_set_pos(s_rain_ico[i], x + 4, y);
        s_rain_lbl[i] = lv_label_create(col_frame);
        lv_label_set_text(s_rain_lbl[i], "--");
        lv_obj_set_style_text_font(s_rain_lbl[i], &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(s_rain_lbl[i], lv_color_hex(0x0277BD), 0);
        lv_obj_set_size(s_rain_lbl[i], COL_W - 26, 18);
        lv_obj_set_style_text_align(s_rain_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(s_rain_lbl[i], x + 22, y);
        y += 20;

        /* Niederschlag mm – eingerückt wie mit Icon (gleiche Position wie rain/wind) */
        s_prec_lbl[i] = lv_label_create(col_frame);
        lv_label_set_text(s_prec_lbl[i], "--");
        lv_obj_set_style_text_font(s_prec_lbl[i], &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(s_prec_lbl[i], lv_color_hex(0x0277BD), 0);
        lv_obj_set_size(s_prec_lbl[i], COL_W - 26, 18);
        lv_obj_set_style_text_align(s_prec_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(s_prec_lbl[i], x + 22, y);
        y += 20;

        /* Trennstrich Wasser | Sonne */
        { lv_obj_t *d = lv_obj_create(col_frame);
          lv_obj_set_size(d, COL_W - 8, 1);
          lv_obj_set_pos(d, x + 4, y + 2);
          lv_obj_set_style_bg_color(d, lv_color_hex(0xBBBBBB), 0);
          lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
          lv_obj_set_style_border_width(d, 0, 0);
          lv_obj_set_style_pad_all(d, 0, 0);
          lv_obj_set_style_radius(d, 0, 0);
          lv_obj_clear_flag(d, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE); }
        y += 8;

        /* Sonnenstunden – Material Outlined wb_sunny als festes Icon */
        s_sunh_ico[i] = lv_label_create(col_frame);
        lv_label_set_text(s_sunh_ico[i], "\xee\x90\xb0");  /* Material Outlined: wb_sunny U+E430 */
        lv_obj_set_style_text_font(s_sunh_ico[i], &Material, 0);
        lv_obj_set_style_text_color(s_sunh_ico[i], lv_color_hex(0xF9A825), 0);
        lv_obj_set_pos(s_sunh_ico[i], x + 4, y);
        s_sun_lbl[i] = lv_label_create(col_frame);
        lv_label_set_text(s_sun_lbl[i], "--");
        lv_obj_set_style_text_font(s_sun_lbl[i], &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(s_sun_lbl[i], lv_color_hex(0xF57F17), 0);
        lv_obj_set_size(s_sun_lbl[i], COL_W - 26, 18);
        lv_obj_set_style_text_align(s_sun_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(s_sun_lbl[i], x + 22, y);
        y += 20;

        /* Trennstrich Sonne | Wind */
        { lv_obj_t *d = lv_obj_create(col_frame);
          lv_obj_set_size(d, COL_W - 8, 1);
          lv_obj_set_pos(d, x + 4, y + 2);
          lv_obj_set_style_bg_color(d, lv_color_hex(0xBBBBBB), 0);
          lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
          lv_obj_set_style_border_width(d, 0, 0);
          lv_obj_set_style_pad_all(d, 0, 0);
          lv_obj_set_style_radius(d, 0, 0);
          lv_obj_clear_flag(d, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE); }
        y += 8;

        /* Wind – air Icon + Wert */
        s_wind_ico[i] = lv_label_create(col_frame);
        lv_label_set_text(s_wind_ico[i], "\xee\xbf\x98");  /* Material Outlined: air U+EFD8 */
        lv_obj_set_style_text_font(s_wind_ico[i], &Material, 0);
        lv_obj_set_style_text_color(s_wind_ico[i], lv_color_hex(0x546E7A), 0);
        lv_obj_set_pos(s_wind_ico[i], x + 4, y);
        s_wind_lbl[i] = lv_label_create(col_frame);
        lv_label_set_text(s_wind_lbl[i], "--");
        lv_obj_set_style_text_font(s_wind_lbl[i], &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(s_wind_lbl[i], lv_color_hex(0x546E7A), 0);
        lv_obj_set_size(s_wind_lbl[i], COL_W - 26, 18);
        lv_obj_set_style_text_align(s_wind_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(s_wind_lbl[i], x + 22, y);
    }

    /* Daten einsetzen */
    fill_columns(forecast);
    /* Warnbereich aufbauen und mit letzten bekannten Warnungen füllen */
    build_warn_section(col_frame);
    update_warn_section();


}

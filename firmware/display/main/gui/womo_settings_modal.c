/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_settings_modal.c – Einstellungs-Modal mit 5 Tabs
 *
 * Tabs: AP | Sensoren | Grenzwerte | LTE | System
 * Größe: 640×420 px, Header 48 px, Tabview 372 px (Tabbar 38 px, Inhalt 334 px).
 */

#include "womo_settings_modal.h"
#include "womo_locale.h"
#include "womo_thresholds.h"
#include "womo_tariff.h"
#include "womo_fonts_german.h"
#include "../time/womo_time.h"
#include "../sensorboard/womo_sensorboard.h"
#include "../espnow/womo_espnow.h"
#include "womo_display_cfg.h"
#include "womo_keyboard.h"
#include "womo_press_check.h"
#include "../network/womo_router_cfg.h"
#include "../hardware/buzzer.h"
#include "../hardware/lvgl_port.h"
#include "../network/womo_wifi.h"
#include "womo_config.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "womo_ota.h"
#include "womo_version.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

static const char *TAG = "settings_modal";

/* ── Dimensionen ────────────────────────────────────────────── */
#define MODAL_W      640
#define MODAL_H      420
#define HDR_H         48
#define TAB_BAR_H     38
#define PAD           16
#define NVS_AP_NS    "womo_ap_cfg"
#define NVS_RUUVI_NS  WOMO_NVS_RUUVI_NS
#define NVS_GASBEE_NS WOMO_NVS_GASBEE_NS
#define NVS_TANKBEE_NS WOMO_NVS_TANKBEE_NS
#define MAX_AP_SCAN   16
#define AP_TASK_STACK 4096
#define AP_TASK_PRIO  5
#define AP_PWCHK_MAX_FAILS  3       /* Fehlversuche bis zur Sperre */
#define AP_PWCHK_LOCK_MS    60000   /* Sperrdauer nach AP_PWCHK_MAX_FAILS */
#define SVC_LONGPRESS_MS    5000    /* Titel so lange drücken → Service-PIN */

#ifndef WOMO_SERVICE_PIN
#error "WOMO_SERVICE_PIN fehlt in womo_credentials.h (siehe womo_credentials.h.example)"
#endif
_Static_assert(sizeof(WOMO_SERVICE_PIN) == 5, "WOMO_SERVICE_PIN muss genau 4 Zeichen haben");

/* ── Statische Objekte ──────────────────────────────────────── */
static lv_obj_t *s_overlay  = NULL;
static lv_obj_t *s_panel    = NULL;

/* Grenzwert-Arbeitskopie */
static womo_thresholds_t s_te;
static lv_obj_t *s_title_lbl     = NULL;
static lv_obj_t *s_thr_title_lbl = NULL;
static lv_obj_t *s_warn_hdr_lbl  = NULL;
static lv_obj_t *s_row_lbl[3]    = {NULL, NULL, NULL};
static bool      s_locale_cb_reg  = false;

/* Tab-Reihenfolge = Reihenfolge in der Tab-Leiste, erster Tab = Starttab */
/* Normale Tabs; der Service-Tab wird erst nach der Service-PIN als Index TAB_COUNT angehängt */
enum { TAB_THRESH = 0, TAB_SENSORS, TAB_LTE, TAB_AP, TAB_SYSTEM, TAB_SOFTWARE, TAB_COUNT };
static lv_obj_t *s_tabview = NULL;

/* Ton-Buttons */
static lv_obj_t *s_btn_tones = NULL;
static lv_obj_t *s_btn_touch = NULL;

/* System-Tab: übersetzbare Labels */
static lv_obj_t *s_sound_title_lbl = NULL;
static lv_obj_t *s_tones_lbl       = NULL;
static lv_obj_t *s_touch_lbl       = NULL;
static lv_obj_t *s_lang_title_lbl  = NULL;
static lv_obj_t *s_time_title_lbl  = NULL;
static lv_obj_t *s_time_info_lbl   = NULL;

/* Sensoren-Tab: übersetzbare Labels (Zeilennamen 0=Innen, 1=Außen, 2=Flasche A, 3=Flasche B) */
static lv_obj_t *s_ruuvi_title_lbl  = NULL;
static lv_obj_t *s_gasbee_title_lbl = NULL;
static lv_obj_t *s_tankbee_title_lbl = NULL;
static lv_obj_t *s_sens_row_lbl[7]  = {NULL};

/* LTE-Tab: Mobilfunk-Tarif (Werte in womo_tariff, hier nur Anzeige) */
static struct {
    lv_obj_t *title;
    lv_obj_t *name[4];     /* Vorlauf, Restvolumen, Termin, Rhythmus */
    lv_obj_t *val[3];      /* Werte der −/+-Zeilen */
    lv_obj_t *period_btn;
    lv_obj_t *today_btn;
    lv_obj_t *auto_lbl;
    lv_obj_t *next_lbl;
    lv_obj_t *no_router;   /* Abdeckung mit Hinweis, wenn kein RUTX11 eingestellt */
    lv_obj_t *no_router_lbl;
} s_lte;

/* AP-Tab: Router-Typ (womo_router_cfg) */
static lv_obj_t *s_rtr_title_lbl = NULL;
static lv_obj_t *s_rtr_btn[WOMO_ROUTER_TYPE_COUNT]     = {NULL};
static lv_obj_t *s_rtr_btn_lbl[WOMO_ROUTER_TYPE_COUNT] = {NULL};
static const womo_string_id_t s_rtr_str[WOMO_ROUTER_TYPE_COUNT] = {
    STR_ROUTER_TYPE_RUTX11, STR_ROUTER_TYPE_NONE,
};

/* AP-Tab */
static lv_obj_t *s_ap_keyboard        = NULL;
static lv_obj_t *s_ap_saved_lbl       = NULL;  /* Gespeicherte SSID anzeigen */
static lv_obj_t *s_ap_sb_lbl          = NULL;  /* WLAN-Verbindung des Sensorboards */
static lv_obj_t *s_disp_title_lbl     = NULL;  /* System-Tab: Abschnitt Display */
static lv_obj_t *s_disp_auto_lbl      = NULL;
static lv_obj_t *s_disp_auto_val_lbl  = NULL;
static lv_obj_t *s_disp_auto_btn      = NULL;   /* EIN/AUS */
static lv_obj_t *s_disp_auto_minus    = NULL;   /* − / Wert / + nur bei EIN */
static lv_obj_t *s_disp_auto_plus     = NULL;
static lv_obj_t *s_disp_wake_lbl      = NULL;
static lv_obj_t *s_disp_wake_btn[WOMO_DISP_WAKE_COUNT];
static lv_obj_t *s_disp_wake_btn_lbl[WOMO_DISP_WAKE_COUNT];
static lv_obj_t *s_disp_quiet_lbl     = NULL;
static lv_obj_t *s_disp_quiet_btn     = NULL;
static lv_obj_t *s_disp_shore_lbl     = NULL;   /* „Bei Landstrom immer an“ */
static lv_obj_t *s_disp_shore_btn     = NULL;

/* Software-Tab (Firmware-Update, network/womo_ota.c) */
static lv_obj_t *s_sw_title_lbl       = NULL;
static lv_obj_t *s_sw_name_lbl[3]     = { NULL };   /* Display | Sensorboard | Neueste Version */
static lv_obj_t *s_sw_val_lbl[3]      = { NULL };
static lv_obj_t *s_sw_check_btn       = NULL;
static lv_obj_t *s_sw_install_btn     = NULL;
static lv_obj_t *s_sw_bar             = NULL;
static lv_obj_t *s_sw_status_lbl      = NULL;
static lv_obj_t *s_sw_hint_lbl        = NULL;
static uint32_t  s_sw_confirm_tick    = 0;          /* 0 = keine Rückfrage offen */
static lv_obj_t *s_pair_title_lbl     = NULL;  /* Service-Tab: ESP-NOW-Kopplung */
static lv_obj_t *s_pair_status_lbl    = NULL;
static lv_obj_t *s_pair_btn_lbl       = NULL;
static lv_obj_t *s_ap_scan_btn        = NULL;
static lv_obj_t *s_ap_scan_spinner    = NULL;
static lv_obj_t *s_ap_scan_status_lbl = NULL;
static lv_obj_t *s_ap_password_lbl    = NULL;
static lv_obj_t *s_ap_password_area   = NULL;
static lv_obj_t *s_ap_save_btn        = NULL;
static lv_obj_t *s_ap_scan_popup      = NULL;
static lv_obj_t *s_ap_scan_list       = NULL;
static bool      s_ap_scan_in_progress = false;
static char      s_ap_selected_ssid[33];
static womo_wifi_scan_result_t s_ap_scan_results[MAX_AP_SCAN];
static size_t    s_ap_scan_result_count = 0;
static TaskHandle_t s_ap_connect_task  = NULL;
/* Rückfrage „Sensorboard nicht erreicht – trotzdem wechseln?“ (ap_confirm_switch) */
static TaskHandle_t s_ap_confirm_task  = NULL;   /* wartet auf die Antwort */
static lv_obj_t    *s_ap_confirm_box   = NULL;
#define AP_CONFIRM_SWITCH      1u
#define AP_CONFIRM_CANCEL      2u
#define AP_CONFIRM_TIMEOUT_MS  120000   /* ohne Antwort: abbrechen */
/* Sicherheitsabfrage: bisheriges Passwort vor dem Netzwechsel */
static lv_obj_t *s_ap_pwchk_popup     = NULL;
static lv_obj_t *s_ap_pwchk_area      = NULL;
static lv_obj_t *s_ap_pwchk_msg       = NULL;
static char      s_ap_pending_ssid[33] = "";  /* neues Netz bis zur Bestätigung */
static char      s_ap_pending_pwd[65] = "";   /* neues Passwort bis zur Bestätigung */
/* Fehlversuche/Sperre bleiben über Schließen des Modals hinweg erhalten */
typedef struct {
    uint8_t  fails;
    bool     locked;
    uint32_t lock_tick;
} pwchk_lock_t;
typedef enum {
    PWCHK_AP,    /* bisheriges AP-Passwort (alternativ Service-PIN) */
    PWCHK_SVC,   /* Service-PIN für den Servicebereich */
} pwchk_mode_t;
static pwchk_lock_t s_pwchk_lock[2]   = {0};   /* je Modus eigene Sperre */
static pwchk_mode_t s_pwchk_mode      = PWCHK_AP;
static lv_obj_t    *s_ap_pwchk_ok_btn = NULL;  /* „Bestätigen“, während der Sperre deaktiviert */
static uint32_t     s_pwchk_shown_s   = 0;     /* zuletzt angezeigte Restsperre (Countdown) */
/* Servicebereich: Tab erst nach PIN angelegt, mit dem Modal wieder weg */
static lv_obj_t *s_svc_tab            = NULL;
static uint32_t  s_svc_press_tick     = 0;
static bool      s_svc_press_fired    = false;
static void svc_open(void);

/* ── Ruuvi-Tag: MAC-Konfiguration ───────────────────────────── */
static lv_obj_t   *s_ruuvi_indoor_lbl    = NULL;
static lv_obj_t   *s_ruuvi_outdoor_lbl   = NULL;
static lv_obj_t   *s_ruuvi_sens_lbl[2]   = {NULL, NULL};   /* 2. Zeile: Wettersensoren des Tags (innen/außen) */
static lv_obj_t   *s_ruuvi_status_lbl    = NULL;
static lv_obj_t   *s_ruuvi_scan_btn_in   = NULL;
static lv_obj_t   *s_ruuvi_scan_btn_out  = NULL;
static lv_obj_t   *s_ruuvi_scan_popup    = NULL;
static lv_obj_t   *s_ruuvi_scan_list     = NULL;
static lv_timer_t *s_ruuvi_scan_timeout_timer = NULL;
static bool        s_ruuvi_scan_in_progress   = false;
static int         s_ruuvi_scan_target        = 0;  /* 0=Innen, 1=Aussen */
#define RUUVI_SCAN_MAX_RETRY 2
static int         s_ruuvi_scan_retry         = 0;  /* Wiederholungen bei ausbleibender Antwort */
static char        s_ruuvi_indoor_mac[18]     = "";
static char        s_ruuvi_outdoor_mac[18]    = "";
static womo_ruuvi_scan_entry_t s_ruuvi_scan_results[WOMO_RUUVI_SCAN_MAX_TAGS];
static size_t       s_ruuvi_scan_result_count = 0;

/* ── GasBee (BLE-Gaswaage): Zuordnung Flasche A/B per Einrichten-Assistent ── */
static lv_obj_t   *s_gasbee_lbl[2]       = {NULL, NULL};  /* 0=A, 1=B */
static lv_obj_t   *s_gasbee_scan_btn[2]  = {NULL, NULL};  /* Button "Einrichten" */
static char        s_gasbee_mac[2][18]   = {"", ""};

/* ── TankBee (BLE-Füllstandssensor): Zuordnung Frisch/Grau/Fäkal, Index WOMO_TANKBEE_* ── */
static lv_obj_t   *s_tankbee_lbl[WOMO_TANKBEE_COUNT]      = {NULL};
static lv_obj_t   *s_tankbee_scan_btn[WOMO_TANKBEE_COUNT] = {NULL};
static char        s_tankbee_mac[WOMO_TANKBEE_COUNT][18]  = {"", "", ""};
static const womo_string_id_t s_tankbee_name[WOMO_TANKBEE_COUNT] = {
    STR_TANK_FRESH, STR_TANK_GREY, STR_TANK_BLACK
};

/* Abholfach für Ergebnisse aus dem ESP-NOW-RX- bzw. esp_timer-Task. Ausgewertet wird
 * nur im LVGL-Task (s_rtc_poll_timer) – kein lvgl_port_lock() in fremden Tasks. */
static portMUX_TYPE s_inbox_lock = portMUX_INITIALIZER_UNLOCKED;
static bool        s_ruuvi_inbox_ready = false;
static womo_ruuvi_scan_entry_t s_ruuvi_inbox[WOMO_RUUVI_SCAN_MAX_TAGS];
static size_t      s_ruuvi_inbox_count = 0;
static bool        s_gasbee_inbox_ready = false;
static womo_gasbee_scan_entry_t s_gasbee_inbox[WOMO_GASBEE_SCAN_MAX_TAGS];
static size_t      s_gasbee_inbox_count = 0;
static bool        s_gbcal_inbox_ready = false;
static bool        s_gbcal_inbox_zero  = false;
static bool        s_gbcal_inbox_ok    = false;
static int         s_gbcal_inbox_err   = 0;
static lv_timer_t *s_rtc_poll_timer    = NULL;   /* 100 ms, nur solange das Modal offen ist */

/* Zustand des Einrichten-Assistenten für GasBee und TankBee (Ablauf siehe gbw_render).
 * TankBee nutzt nur SEARCH, NOT_FOUND, FOUND und DONE. */
typedef enum {
    GBW_OFF = 0,
    GBW_SEARCH,       /* wartet auf genau eine Gaswaage im Konfigurationsmodus */
    GBW_NOT_FOUND,
    GBW_FOUND,        /* Übernehmen? */
    GBW_CAL_ASK,      /* Jetzt kalibrieren? */
    GBW_ZERO,         /* Waage leeren, Weiter */
    GBW_ZERO_BUSY,
    GBW_REF,          /* Gewicht auflegen + eingeben */
    GBW_REF_BUSY,
    GBW_VERIFY,       /* nächste Messung mit Flag "kalibriert" abwarten */
    GBW_ERROR,        /* Fehler eines Schritts, Wiederholen möglich */
    GBW_DONE,
} gbw_state_t;

static gbw_state_t s_gbw_state = GBW_OFF;
#define GBW_SLOT_TANK  2                      /* ab hier TankBee: 2 = Frisch, 3 = Grau, 4 = Fäkal */
static int         s_gbw_slot = 0;            /* 0 = Flasche A, 1 = Flasche B, sonst GBW_SLOT_TANK + n */
static womo_gasbee_scan_entry_t s_gbw_cand;   /* gefundene Gaswaage bzw. TankBee */
static uint32_t    s_gbw_t0 = 0;              /* Beginn des aktuellen Zustands (lv_tick) */
static uint32_t    s_gbw_last_poll = 0;
static bool        s_gbw_session = false;     /* gasbee_cal_start gesendet */
static uint32_t    s_gbw_ref_g = 0;
static uint8_t     s_gbw_seq_ref = 0;         /* letzte bekannte bee_seq vor dem Referenz-Write */
static gbw_state_t s_gbw_retry_state = GBW_ZERO;
static char        s_gbw_msg[200] = "";
static lv_obj_t   *s_gbw_popup = NULL;
static lv_obj_t   *s_gbw_text  = NULL;
static lv_obj_t   *s_gbw_ta    = NULL;        /* Gewichtseingabe (Gramm) */
static lv_obj_t   *s_gbw_kb    = NULL;

/* ── thresh_ud_t ────────────────────────────────────────────── */
typedef struct {
    uint8_t *val;
    uint8_t *partner;
    bool     val_gt_partner;
    uint8_t  abs_min;
    uint8_t  abs_max;
    int8_t   step;
    lv_obj_t *lbl;
} thresh_ud_t;

static thresh_ud_t s_tud[12];
static int         s_tud_cnt = 0;

/* QWERTZ-Belegung: gui/womo_keyboard.c */

/* ── NVS-Helfer ─────────────────────────────────────────────── */

esp_err_t womo_ap_cfg_load(char *ssid, size_t ssid_sz, char *pass, size_t pass_sz)
{
    if (!ssid || !pass) return ESP_ERR_INVALID_ARG;
    ssid[0] = '\0';
    pass[0] = '\0';

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_AP_NS, NVS_READONLY, &h);
    if (err != ESP_OK) return err;

    err = nvs_get_str(h, "ssid", ssid, &ssid_sz);
    if (err == ESP_OK) {
        err = nvs_get_str(h, "pass", pass, &pass_sz);
        if (err == ESP_ERR_NVS_NOT_FOUND) {
            pass[0] = '\0';
            err = ESP_OK;  /* Passwort optional */
        }
    }
    nvs_close(h);
    return err;
}

static esp_err_t ap_cfg_save(const char *ssid, const char *pass)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_AP_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    nvs_set_str(h, "ssid", ssid ? ssid : "");
    nvs_set_str(h, "pass", pass ? pass : "");
    nvs_commit(h);
    nvs_close(h);
    return ESP_OK;
}

static void ruuvi_cfg_load(char *indoor, size_t indoor_sz, char *outdoor, size_t outdoor_sz)
{
    indoor[0] = '\0';
    outdoor[0] = '\0';

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_RUUVI_NS, NVS_READONLY, &h);
    if (err != ESP_OK) return;
    size_t len = indoor_sz;
    nvs_get_str(h, "indoor_mac", indoor, &len);
    len = outdoor_sz;
    nvs_get_str(h, "outdoor_mac", outdoor, &len);
    nvs_close(h);
}

static esp_err_t ruuvi_cfg_save(const char *indoor, const char *outdoor)
{
    womo_press_check_reset();   /* anderer Tag → Druck-Versatz neu lernen */
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_RUUVI_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    nvs_set_str(h, "indoor_mac", indoor ? indoor : "");
    nvs_set_str(h, "outdoor_mac", outdoor ? outdoor : "");
    nvs_commit(h);
    nvs_close(h);
    womo_sensorboard_cfg_sync_reload();
    return ESP_OK;
}

static void gasbee_cfg_load(char *mac_a, size_t a_sz, char *mac_b, size_t b_sz)
{
    mac_a[0] = '\0';
    mac_b[0] = '\0';

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_GASBEE_NS, NVS_READONLY, &h);
    if (err != ESP_OK) return;
    size_t len = a_sz;
    nvs_get_str(h, "bottle_a_mac", mac_a, &len);
    len = b_sz;
    nvs_get_str(h, "bottle_b_mac", mac_b, &len);
    nvs_close(h);
}

static esp_err_t gasbee_cfg_save(const char *mac_a, const char *mac_b)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_GASBEE_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    nvs_set_str(h, "bottle_a_mac", mac_a ? mac_a : "");
    nvs_set_str(h, "bottle_b_mac", mac_b ? mac_b : "");
    nvs_commit(h);
    nvs_close(h);
    womo_sensorboard_cfg_sync_reload();
    return ESP_OK;
}

static const char *const s_tankbee_nvs_key[WOMO_TANKBEE_COUNT] = { "fresh_mac", "grey_mac", "black_mac" };

static void tankbee_cfg_load(void)
{
    nvs_handle_t h;
    bool open = (nvs_open(NVS_TANKBEE_NS, NVS_READONLY, &h) == ESP_OK);
    for (int i = 0; i < WOMO_TANKBEE_COUNT; i++) {
        size_t len = sizeof(s_tankbee_mac[i]);
        if (!open || nvs_get_str(h, s_tankbee_nvs_key[i], s_tankbee_mac[i], &len) != ESP_OK) {
            s_tankbee_mac[i][0] = '\0';
        }
    }
    if (open) nvs_close(h);
}

static esp_err_t tankbee_cfg_save(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_TANKBEE_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    for (int i = 0; i < WOMO_TANKBEE_COUNT && err == ESP_OK; i++) {
        err = nvs_set_str(h, s_tankbee_nvs_key[i], s_tankbee_mac[i]);
    }
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    womo_sensorboard_cfg_sync_reload();
    return err;
}

/* ── Locale-Callback ────────────────────────────────────────── */

static void sound_btn_update(lv_obj_t *btn, bool on);
static void sw_refresh(void);
static void system_time_info_refresh(void);
static void lte_tab_refresh(void);

static void set_label_str(lv_obj_t *lbl, womo_string_id_t id)
{
    if (lbl) lv_label_set_text(lbl, womo_locale_get_string(id));
}

/* Text des ersten Kind-Labels eines Buttons setzen */
static void set_btn_str(lv_obj_t *btn, womo_string_id_t id)
{
    if (btn) set_label_str(lv_obj_get_child(btn, 0), id);
}

/* System-Tab: Abschnitt Display (Werte + Auswahl-Hervorhebung) */
static const womo_string_id_t s_disp_wake_str[WOMO_DISP_WAKE_COUNT] = {
    STR_DISP_WAKE_NEVER, STR_DISP_WAKE_ALARM, STR_DISP_WAKE_ALL,
};

/* AP-Tab: Router-Typ hervorheben, LTE-Tab ohne RUTX11 abdecken */
static void router_type_refresh(void)
{
    const womo_router_type_t t = womo_router_cfg_get();
    for (int i = 0; i < WOMO_ROUTER_TYPE_COUNT; i++) {
        if (!s_rtr_btn[i]) continue;
        bool sel = ((int)t == i);
        lv_obj_set_style_bg_color(s_rtr_btn[i], lv_color_hex(sel ? 0x1565C0 : 0xC0C0C0), 0);
        if (s_rtr_btn_lbl[i]) {
            lv_label_set_text(s_rtr_btn_lbl[i], womo_locale_get_string(s_rtr_str[i]));
            lv_obj_set_style_text_color(s_rtr_btn_lbl[i], sel ? lv_color_white() : lv_color_black(), 0);
        }
    }
    if (s_lte.no_router) {
        if (womo_router_cfg_present()) lv_obj_add_flag(s_lte.no_router, LV_OBJ_FLAG_HIDDEN);
        else                           lv_obj_clear_flag(s_lte.no_router, LV_OBJ_FLAG_HIDDEN);
    }
}

static void router_type_cb(lv_event_t *e)
{
    womo_router_cfg_set((womo_router_type_t)(intptr_t)lv_event_get_user_data(e));
    router_type_refresh();
}

static void disp_refresh(void)
{
    womo_disp_cfg_t cfg;
    womo_disp_cfg_get(&cfg);
    if (s_disp_auto_val_lbl) {
        char buf[32];
        snprintf(buf, sizeof(buf), womo_locale_get_string(STR_DISP_AUTO_OFF_FMT), (int)cfg.auto_off_min);
        lv_label_set_text(s_disp_auto_val_lbl, buf);
    }
    if (s_disp_auto_btn) sound_btn_update(s_disp_auto_btn, cfg.auto_off_on);
    lv_obj_t *auto_objs[] = { s_disp_auto_minus, s_disp_auto_val_lbl, s_disp_auto_plus };
    for (size_t i = 0; i < sizeof(auto_objs) / sizeof(auto_objs[0]); i++) {
        if (!auto_objs[i]) continue;
        if (cfg.auto_off_on) lv_obj_clear_flag(auto_objs[i], LV_OBJ_FLAG_HIDDEN);
        else                 lv_obj_add_flag(auto_objs[i], LV_OBJ_FLAG_HIDDEN);
    }
    for (int i = 0; i < WOMO_DISP_WAKE_COUNT; i++) {
        if (!s_disp_wake_btn[i]) continue;
        bool sel = (cfg.wake == i);
        lv_obj_set_style_bg_color(s_disp_wake_btn[i], lv_color_hex(sel ? 0x1565C0 : 0xC0C0C0), 0);
        if (s_disp_wake_btn_lbl[i]) {
            lv_label_set_text(s_disp_wake_btn_lbl[i], womo_locale_get_string(s_disp_wake_str[i]));
            lv_obj_set_style_text_color(s_disp_wake_btn_lbl[i], sel ? lv_color_white() : lv_color_black(), 0);
        }
    }
    if (s_disp_quiet_btn) sound_btn_update(s_disp_quiet_btn, cfg.quiet);
    if (s_disp_shore_btn) sound_btn_update(s_disp_shore_btn, cfg.shore_on);
}

static void disp_auto_step_cb(lv_event_t *e)
{
    int dir = (int)(intptr_t)lv_event_get_user_data(e);
    womo_disp_cfg_t cfg;
    womo_disp_cfg_get(&cfg);
    int v = (int)cfg.auto_off_min + dir;
    if (v < WOMO_DISP_AUTO_OFF_MIN_MIN || v > WOMO_DISP_AUTO_OFF_MAX_MIN) return;
    cfg.auto_off_min = (uint8_t)v;
    womo_disp_cfg_set(&cfg);
    disp_refresh();
}

static void disp_auto_toggle_cb(lv_event_t *e)
{
    (void)e;
    womo_disp_cfg_t cfg;
    womo_disp_cfg_get(&cfg);
    cfg.auto_off_on = !cfg.auto_off_on;
    womo_disp_cfg_set(&cfg);
    disp_refresh();
}

static void disp_shore_cb(lv_event_t *e)
{
    (void)e;
    womo_disp_cfg_t cfg;
    womo_disp_cfg_get(&cfg);
    cfg.shore_on = !cfg.shore_on;
    womo_disp_cfg_set(&cfg);
    disp_refresh();
}

static void disp_quiet_cb(lv_event_t *e)
{
    (void)e;
    womo_disp_cfg_t cfg;
    womo_disp_cfg_get(&cfg);
    cfg.quiet = !cfg.quiet;
    womo_disp_cfg_set(&cfg);
    disp_refresh();
}

static void disp_wake_cb(lv_event_t *e)
{
    womo_disp_cfg_t cfg;
    womo_disp_cfg_get(&cfg);
    cfg.wake = (uint8_t)(intptr_t)lv_event_get_user_data(e);
    womo_disp_cfg_set(&cfg);
    disp_refresh();
}

/* Service-Tab: Status der ESP-NOW-Kopplung */
static void pair_status_refresh(void)
{
    if (!s_pair_status_lbl) return;
    char buf[80];
    uint32_t col = 0x444444;
    int left = womo_espnow_pair_remaining_s();
    uint8_t mac[6];
    if (left < 0) {
        snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_PAIR_NONE));
        col = 0xC62828;
    } else if (left > 0) {
        snprintf(buf, sizeof(buf), womo_locale_get_string(STR_PAIR_ACTIVE_FMT), left);
        col = 0x1565C0;
    } else if (womo_espnow_get_peer(mac)) {
        char mac_str[18];
        snprintf(mac_str, sizeof(mac_str), "%02X:%02X:%02X:%02X:%02X:%02X",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        snprintf(buf, sizeof(buf), womo_locale_get_string(STR_PAIR_PAIRED_FMT), mac_str);
    } else {
        buf[0] = '\0';
    }
    lv_label_set_text(s_pair_status_lbl, buf);
    lv_obj_set_style_text_color(s_pair_status_lbl, lv_color_hex(col), 0);
}

static void pair_btn_cb(lv_event_t *e)
{
    (void)e;
    womo_espnow_pair_start();
    pair_status_refresh();
}

static void settings_locale_cb(void)
{
    if (!s_panel) return;
    static const womo_string_id_t tab_str[TAB_COUNT] = {
        STR_SET_TAB_THRESH, STR_SET_TAB_SENSORS, STR_SET_TAB_LTE, STR_SET_TAB_AP, STR_SET_TAB_SYSTEM,
        STR_SET_TAB_SOFTWARE,
    };
    if (s_tabview) {
        for (int i = 0; i < TAB_COUNT; i++) {
            lv_tabview_set_tab_text(s_tabview, i, womo_locale_get_string(tab_str[i]));
        }
        if (s_svc_tab) lv_tabview_set_tab_text(s_tabview, TAB_COUNT, womo_locale_get_string(STR_SVC_TAB));
    }

    /* System-Tab */
    set_label_str(s_sound_title_lbl, STR_SOUND_SECTION);
    set_label_str(s_tones_lbl,       STR_SOUND_TONES);
    set_label_str(s_touch_lbl,       STR_SOUND_TOUCH_CLICK);
    set_label_str(s_lang_title_lbl,  STR_LANG_SECTION);
    set_label_str(s_time_title_lbl,  STR_TIME_SECTION);
    set_label_str(s_pair_title_lbl,  STR_PAIR_SECTION);
    set_label_str(s_disp_title_lbl,  STR_DISP_SECTION);
    set_label_str(s_disp_auto_lbl,   STR_DISP_AUTO_OFF);
    set_label_str(s_disp_wake_lbl,   STR_DISP_WAKE);
    set_label_str(s_disp_quiet_lbl,  STR_DISP_QUIET);
    set_label_str(s_disp_shore_lbl,  STR_DISP_SHORE);
    disp_refresh();

    /* Software-Tab */
    set_label_str(s_sw_title_lbl,    STR_SW_SECTION);
    set_label_str(s_sw_name_lbl[0],  STR_SW_DISPLAY);
    set_label_str(s_sw_name_lbl[1],  STR_SW_SENSORBOARD);
    set_label_str(s_sw_name_lbl[2],  STR_SW_LATEST);
    set_label_str(s_sw_hint_lbl,     STR_SW_HINT);
    set_btn_str(s_sw_check_btn,      STR_SW_CHECK);
    s_sw_confirm_tick = 0;
    sw_refresh();
    set_label_str(s_pair_btn_lbl,    STR_PAIR_BTN);
    pair_status_refresh();
    if (s_btn_tones) sound_btn_update(s_btn_tones, display_buzzer_is_enabled());
    if (s_btn_touch) sound_btn_update(s_btn_touch, display_buzzer_is_click_enabled());
    system_time_info_refresh();

    /* AP-Tab: Router-Typ */
    set_label_str(s_rtr_title_lbl, STR_ROUTER_SECTION);
    set_label_str(s_lte.no_router_lbl, STR_LTE_NO_ROUTER);
    router_type_refresh();

    /* LTE-Tab */
    set_label_str(s_lte.title,   STR_TARIFF_SECTION);
    set_label_str(s_lte.name[0], STR_TARIFF_LEAD);
    set_label_str(s_lte.name[1], STR_TARIFF_VOLUME);
    set_label_str(s_lte.name[2], STR_TARIFF_MANUAL);
    set_label_str(s_lte.name[3], STR_TARIFF_PERIOD);
    set_btn_str(s_lte.today_btn, STR_TARIFF_TODAY_BTN);
    lte_tab_refresh();

    /* Sensoren-Tab */
    set_label_str(s_ruuvi_title_lbl,  STR_SENS_RUUVI_SECTION);
    set_label_str(s_gasbee_title_lbl, STR_SENS_GASBEE_SECTION);
    set_label_str(s_sens_row_lbl[0],  STR_SENS_INDOOR);
    set_label_str(s_sens_row_lbl[1],  STR_SENS_OUTDOOR);
    set_label_str(s_sens_row_lbl[2],  STR_SENS_BOTTLE_A);
    set_label_str(s_sens_row_lbl[3],  STR_SENS_BOTTLE_B);
    set_label_str(s_tankbee_title_lbl, STR_SENS_TANKBEE_SECTION);
    for (int i = 0; i < WOMO_TANKBEE_COUNT; i++) {
        set_label_str(s_sens_row_lbl[4 + i], s_tankbee_name[i]);
        set_btn_str(s_tankbee_scan_btn[i], STR_SENS_SETUP_BTN);
    }
    set_btn_str(s_ruuvi_scan_btn_in,  STR_SENS_SCAN_BTN);
    set_btn_str(s_ruuvi_scan_btn_out, STR_SENS_SCAN_BTN);
    set_btn_str(s_gasbee_scan_btn[0], STR_SENS_SETUP_BTN);
    set_btn_str(s_gasbee_scan_btn[1], STR_SENS_SETUP_BTN);

    if (s_title_lbl)     lv_label_set_text(s_title_lbl,     womo_locale_get_string(STR_SETTINGS_TITLE));
    if (s_thr_title_lbl) lv_label_set_text(s_thr_title_lbl, womo_locale_get_string(STR_THRESH_TITLE));
    if (s_warn_hdr_lbl)  lv_label_set_text(s_warn_hdr_lbl,  womo_locale_get_string(STR_THRESH_WARNING));
    if (s_row_lbl[0])    lv_label_set_text(s_row_lbl[0],    womo_locale_get_string(STR_THRESH_GAS));
    if (s_row_lbl[1])    lv_label_set_text(s_row_lbl[1],    womo_locale_get_string(STR_THRESH_FRESH));
    if (s_row_lbl[2])    lv_label_set_text(s_row_lbl[2],    womo_locale_get_string(STR_THRESH_GREY));
}

/* ── Grenzwert-Callback ─────────────────────────────────────── */

static void thresh_btn_cb(lv_event_t *e)
{
    thresh_ud_t *ud = (thresh_ud_t *)lv_event_get_user_data(e);
    if (!ud || !ud->val) return;

    int v = (int)*ud->val + (int)ud->step;
    if (v < (int)ud->abs_min) v = (int)ud->abs_min;
    if (v > (int)ud->abs_max) v = (int)ud->abs_max;
    if (ud->partner) {
        if (ud->val_gt_partner) {
            int lo = (int)*ud->partner + 5;
            if (v < lo) v = lo;
        } else {
            int hi = (int)*ud->partner - 5;
            if (v > hi) v = hi;
        }
    }
    if (v < (int)ud->abs_min) v = (int)ud->abs_min;
    if (v > (int)ud->abs_max) v = (int)ud->abs_max;

    *ud->val = (uint8_t)v;
    char buf[8];
    snprintf(buf, sizeof(buf), "%u%%", (unsigned)v);
    lv_label_set_text(ud->lbl, buf);
    womo_thresholds_set(&s_te);
}

static void make_thresh_row(lv_obj_t *parent, int y,
                            const char *name,
                            uint8_t *warn_val, uint8_t *crit_val,
                            bool high_is_bad,
                            lv_obj_t **out_nl)
{
    enum { xNAME=16, xWM=210, xWV=238, xWP=282,
                     xCM=390, xCV=418, xCP=462 };

    lv_obj_t *nl = lv_label_create(parent);
    lv_label_set_text(nl, name);
    lv_obj_set_style_text_font(nl, &lv_font_montserrat_14_german, 0);
    lv_obj_set_style_text_color(nl, lv_color_hex(0x222222), 0);
    lv_obj_set_pos(nl, xNAME, y + 6);

    lv_obj_t *wm = lv_btn_create(parent);
    lv_obj_set_size(wm, 26, 26); lv_obj_set_pos(wm, xWM, y);
    lv_obj_set_style_bg_color(wm, lv_color_hex(0x757575), 0);
    lv_obj_set_style_radius(wm, 4, 0); lv_obj_set_style_border_width(wm, 0, 0);
    lv_obj_set_style_pad_all(wm, 0, 0);
    lv_obj_t *wml = lv_label_create(wm); lv_label_set_text(wml, LV_SYMBOL_MINUS);
    lv_obj_set_style_text_color(wml, lv_color_white(), 0); lv_obj_center(wml);

    lv_obj_t *wvl = lv_label_create(parent);
    { char b[8]; snprintf(b, sizeof(b), "%u%%", (unsigned)*warn_val);
      lv_label_set_text(wvl, b); }
    lv_obj_set_style_text_font(wvl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(wvl, lv_color_hex(0xE65100), 0);
    lv_obj_set_size(wvl, 42, 26);
    lv_obj_set_style_text_align(wvl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(wvl, xWV, y + 2);

    lv_obj_t *wp = lv_btn_create(parent);
    lv_obj_set_size(wp, 26, 26); lv_obj_set_pos(wp, xWP, y);
    lv_obj_set_style_bg_color(wp, lv_color_hex(0x2E7D32), 0);
    lv_obj_set_style_radius(wp, 4, 0); lv_obj_set_style_border_width(wp, 0, 0);
    lv_obj_set_style_pad_all(wp, 0, 0);
    lv_obj_t *wpl = lv_label_create(wp); lv_label_set_text(wpl, LV_SYMBOL_PLUS);
    lv_obj_set_style_text_color(wpl, lv_color_white(), 0); lv_obj_center(wpl);

    lv_obj_t *cm = lv_btn_create(parent);
    lv_obj_set_size(cm, 26, 26); lv_obj_set_pos(cm, xCM, y);
    lv_obj_set_style_bg_color(cm, lv_color_hex(0x757575), 0);
    lv_obj_set_style_radius(cm, 4, 0); lv_obj_set_style_border_width(cm, 0, 0);
    lv_obj_set_style_pad_all(cm, 0, 0);
    lv_obj_t *cml = lv_label_create(cm); lv_label_set_text(cml, LV_SYMBOL_MINUS);
    lv_obj_set_style_text_color(cml, lv_color_white(), 0); lv_obj_center(cml);

    lv_obj_t *cvl = lv_label_create(parent);
    { char b[8]; snprintf(b, sizeof(b), "%u%%", (unsigned)*crit_val);
      lv_label_set_text(cvl, b); }
    lv_obj_set_style_text_font(cvl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(cvl, lv_color_hex(0xC62828), 0);
    lv_obj_set_size(cvl, 42, 26);
    lv_obj_set_style_text_align(cvl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(cvl, xCV, y + 2);

    lv_obj_t *cp = lv_btn_create(parent);
    lv_obj_set_size(cp, 26, 26); lv_obj_set_pos(cp, xCP, y);
    lv_obj_set_style_bg_color(cp, lv_color_hex(0x2E7D32), 0);
    lv_obj_set_style_radius(cp, 4, 0); lv_obj_set_style_border_width(cp, 0, 0);
    lv_obj_set_style_pad_all(cp, 0, 0);
    lv_obj_t *cpl = lv_label_create(cp); lv_label_set_text(cpl, LV_SYMBOL_PLUS);
    lv_obj_set_style_text_color(cpl, lv_color_white(), 0); lv_obj_center(cpl);

    thresh_ud_t *wm_ud = &s_tud[s_tud_cnt++];
    wm_ud->val = warn_val; wm_ud->partner = crit_val;
    wm_ud->val_gt_partner = !high_is_bad;
    wm_ud->abs_min = high_is_bad ? 50 : 5;
    wm_ud->abs_max = high_is_bad ? 90 : 70;
    wm_ud->step = -5; wm_ud->lbl = wvl;
    lv_obj_add_event_cb(wm, thresh_btn_cb, LV_EVENT_CLICKED, wm_ud);

    thresh_ud_t *wp_ud = &s_tud[s_tud_cnt++];
    *wp_ud = *wm_ud; wp_ud->step = +5;
    lv_obj_add_event_cb(wp, thresh_btn_cb, LV_EVENT_CLICKED, wp_ud);

    thresh_ud_t *cm_ud = &s_tud[s_tud_cnt++];
    cm_ud->val = crit_val; cm_ud->partner = warn_val;
    cm_ud->val_gt_partner = high_is_bad;
    cm_ud->abs_min = high_is_bad ? 55 : 5;
    cm_ud->abs_max = high_is_bad ? 95 : 65;
    cm_ud->step = -5; cm_ud->lbl = cvl;
    lv_obj_add_event_cb(cm, thresh_btn_cb, LV_EVENT_CLICKED, cm_ud);

    thresh_ud_t *cp_ud = &s_tud[s_tud_cnt++];
    *cp_ud = *cm_ud; cp_ud->step = +5;
    lv_obj_add_event_cb(cp, thresh_btn_cb, LV_EVENT_CLICKED, cp_ud);

    if (out_nl) *out_nl = nl;
}

/* ── Ton-Callbacks ──────────────────────────────────────────── */

static void sound_btn_update(lv_obj_t *btn, bool on)
{
    lv_obj_set_style_bg_color(btn, on ? lv_color_hex(0x2E7D32) : lv_color_hex(0x757575), 0);
    lv_obj_t *lbl = lv_obj_get_child(btn, 0);
    if (lbl) lv_label_set_text(lbl, womo_locale_get_string(on ? STR_ON : STR_OFF));
}

/* Zustand aus dem Buzzer-Modul lesen, nicht aus dem (übersetzten) Button-Text */
static void sound_tones_cb(lv_event_t *e)
{
    (void)e;
    if (!s_btn_tones) return;
    bool new_state = !display_buzzer_is_enabled();
    sound_btn_update(s_btn_tones, new_state);
    womo_sensorboard_send_buzzer(new_state);
    display_buzzer_set_enabled(new_state);
    ESP_LOGI(TAG, "Systemtöne → %s", new_state ? "EIN" : "AUS");
}

static void sound_touch_cb(lv_event_t *e)
{
    (void)e;
    if (!s_btn_touch) return;
    bool new_state = !display_buzzer_is_click_enabled();
    sound_btn_update(s_btn_touch, new_state);
    womo_sensorboard_send_touch_click(new_state);
    display_buzzer_set_click_enabled(new_state);
    ESP_LOGI(TAG, "Touch-Klick → %s", new_state ? "EIN" : "AUS");
}

/* ── Sprach-Callbacks ───────────────────────────────────────── */

static void lang_de_cb(lv_event_t *e)
{
    womo_locale_set(WOMO_LOCALE_DE);
    lv_obj_t *btn_de = lv_event_get_target(e);
    lv_obj_t *btn_en = (lv_obj_t *)lv_event_get_user_data(e);
    lv_obj_set_style_bg_color(btn_de, lv_color_hex(0x1565C0), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_de, 0), lv_color_white(), 0);
    if (btn_en) {
        lv_obj_set_style_bg_color(btn_en, lv_color_hex(0xC0C0C0), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(btn_en, 0), lv_color_black(), 0);
    }
}

static void lang_en_cb(lv_event_t *e)
{
    womo_locale_set(WOMO_LOCALE_EN);
    lv_obj_t *btn_en = lv_event_get_target(e);
    lv_obj_t *btn_de = (lv_obj_t *)lv_event_get_user_data(e);
    lv_obj_set_style_bg_color(btn_en, lv_color_hex(0x1565C0), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(btn_en, 0), lv_color_white(), 0);
    if (btn_de) {
        lv_obj_set_style_bg_color(btn_de, lv_color_hex(0xC0C0C0), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(btn_de, 0), lv_color_black(), 0);
    }
}

/* ── Modal schließen ────────────────────────────────────────── */

static void close_modal(void)
{
    if (!s_overlay) return;

    /* Keyboard sauber entfernen */
    if (s_ap_keyboard) {
        lv_keyboard_set_textarea(s_ap_keyboard, NULL);
    }

    /* Offene Rückfrage „trotzdem wechseln?“ gilt als Abbruch (Box geht mit dem Overlay) */
    s_ap_confirm_box = NULL;
    if (s_ap_confirm_task) xTaskNotify(s_ap_confirm_task, AP_CONFIRM_CANCEL, eSetValueWithOverwrite);

    lv_obj_del_async(s_overlay);

    s_overlay          = NULL;
    s_panel            = NULL;
    s_title_lbl        = NULL;
    s_svc_tab          = NULL;
    s_ap_pwchk_ok_btn  = NULL;
    s_pwchk_shown_s    = 0;
    s_thr_title_lbl    = NULL;
    s_warn_hdr_lbl     = NULL;
    s_row_lbl[0]       = NULL;
    s_row_lbl[1]       = NULL;
    s_row_lbl[2]       = NULL;
    s_btn_tones        = NULL;
    s_btn_touch        = NULL;
    s_tabview          = NULL;
    s_sw_title_lbl     = NULL;
    memset(s_sw_name_lbl, 0, sizeof(s_sw_name_lbl));
    memset(s_sw_val_lbl, 0, sizeof(s_sw_val_lbl));
    s_sw_check_btn     = NULL;
    s_sw_install_btn   = NULL;
    s_sw_bar           = NULL;
    s_sw_status_lbl    = NULL;
    s_sw_hint_lbl      = NULL;
    s_sw_confirm_tick  = 0;
    s_sound_title_lbl  = NULL;
    s_tones_lbl        = NULL;
    s_touch_lbl        = NULL;
    s_lang_title_lbl   = NULL;
    s_time_title_lbl   = NULL;
    s_time_info_lbl    = NULL;
    s_pair_title_lbl   = NULL;
    s_disp_title_lbl   = NULL;
    s_disp_auto_lbl    = NULL;
    s_disp_auto_val_lbl = NULL;
    s_disp_auto_btn     = NULL;
    s_disp_auto_minus   = NULL;
    s_disp_auto_plus    = NULL;
    s_disp_wake_lbl    = NULL;
    memset(s_disp_wake_btn, 0, sizeof(s_disp_wake_btn));
    memset(s_disp_wake_btn_lbl, 0, sizeof(s_disp_wake_btn_lbl));
    s_disp_quiet_lbl   = NULL;
    s_disp_quiet_btn   = NULL;
    s_disp_shore_lbl   = NULL;
    s_disp_shore_btn   = NULL;
    s_pair_status_lbl  = NULL;
    s_pair_btn_lbl     = NULL;
    s_ruuvi_title_lbl  = NULL;
    s_gasbee_title_lbl = NULL;
    s_tankbee_title_lbl = NULL;
    memset(s_sens_row_lbl, 0, sizeof(s_sens_row_lbl));
    memset(s_tankbee_lbl, 0, sizeof(s_tankbee_lbl));
    memset(s_tankbee_scan_btn, 0, sizeof(s_tankbee_scan_btn));
    memset(&s_lte, 0, sizeof(s_lte));
    s_ap_keyboard      = NULL;
    s_ap_saved_lbl     = NULL;
    s_ap_sb_lbl        = NULL;
    s_ap_scan_btn      = NULL;
    s_ap_scan_spinner  = NULL;
    s_ap_scan_status_lbl = NULL;
    s_ap_password_lbl  = NULL;
    s_ap_password_area = NULL;
    s_ap_save_btn      = NULL;
    s_rtr_title_lbl    = NULL;
    memset(s_rtr_btn, 0, sizeof(s_rtr_btn));
    memset(s_rtr_btn_lbl, 0, sizeof(s_rtr_btn_lbl));
    s_ap_scan_popup    = NULL;
    s_ap_scan_list     = NULL;
    s_ap_pwchk_popup   = NULL;
    s_ap_pwchk_area    = NULL;
    s_ap_pwchk_msg     = NULL;
    memset(s_ap_pending_pwd, 0, sizeof(s_ap_pending_pwd));
    s_ap_scan_in_progress = false;

    if (s_ruuvi_scan_timeout_timer) {
        lv_timer_del(s_ruuvi_scan_timeout_timer);
        s_ruuvi_scan_timeout_timer = NULL;
    }
    womo_sensorboard_set_ruuvi_scan_callback(NULL, NULL);
    s_ruuvi_indoor_lbl    = NULL;
    s_ruuvi_outdoor_lbl   = NULL;
    s_ruuvi_sens_lbl[0]   = NULL;
    s_ruuvi_sens_lbl[1]   = NULL;
    s_ruuvi_status_lbl    = NULL;
    s_ruuvi_scan_btn_in   = NULL;
    s_ruuvi_scan_btn_out  = NULL;
    s_ruuvi_scan_popup    = NULL;
    s_ruuvi_scan_list     = NULL;
    s_ruuvi_scan_in_progress = false;

    womo_sensorboard_set_gasbee_scan_callback(NULL, NULL);
    womo_sensorboard_set_gasbee_cal_result_callback(NULL, NULL);
    if (s_rtc_poll_timer) {
        lv_timer_del(s_rtc_poll_timer);
        s_rtc_poll_timer = NULL;
    }
    /* Assistent: Popup/Tastatur werden mit dem Overlay gelöscht, offene Sitzung beenden */
    if (s_gbw_session) {
        womo_sensorboard_send_gasbee_cal_session(s_gbw_slot, false);
        s_gbw_session = false;
    }
    s_gbw_state = GBW_OFF;
    s_gbw_popup = NULL;
    s_gbw_text  = NULL;
    s_gbw_ta    = NULL;
    s_gbw_kb    = NULL;
    s_gasbee_lbl[0]      = NULL;
    s_gasbee_lbl[1]      = NULL;
    s_gasbee_scan_btn[0] = NULL;
    s_gasbee_scan_btn[1] = NULL;
}

static void close_btn_cb(lv_event_t *e)
{
    (void)e;
    close_modal();
}

static void overlay_click_cb(lv_event_t *e)
{
    lv_obj_t *target = lv_event_get_target(e);
    if (target == s_overlay) {
        close_modal();
    }
}

/* ── AP-Tab: Hilfsfunktionen ────────────────────────────────── */

static void ap_hide_keyboard(void)
{
    if (s_ap_keyboard) {
        lv_keyboard_set_textarea(s_ap_keyboard, NULL);
        lv_obj_add_flag(s_ap_keyboard, LV_OBJ_FLAG_HIDDEN);
        lvgl_touch_set_fast_mode(false);
    }
    if (s_panel) lv_obj_align(s_panel, LV_ALIGN_CENTER, 0, 0);
}

static void close_ap_scan_popup(void)
{
    if (s_ap_scan_popup) {
        lv_obj_del(s_ap_scan_popup);
        s_ap_scan_popup = NULL;
        s_ap_scan_list  = NULL;
    }
}

static void ap_set_status(const char *text)
{
    if (s_ap_scan_status_lbl)
        lv_label_set_text(s_ap_scan_status_lbl, text ? text : "");
}

static void ap_update_saved_label(void)
{
    if (!s_ap_saved_lbl) return;
    char ssid[33] = {0}, pass[65] = {0};
    if (womo_ap_cfg_load(ssid, sizeof(ssid), pass, sizeof(pass)) == ESP_OK && ssid[0]) {
        char buf[64];
        snprintf(buf, sizeof(buf), "Gespeichert: %s", ssid);
        lv_label_set_text(s_ap_saved_lbl, buf);
        lv_obj_set_style_text_color(s_ap_saved_lbl, lv_color_hex(0x1565C0), 0);
    } else {
        lv_label_set_text(s_ap_saved_lbl, "Kein AP konfiguriert");
        lv_obj_set_style_text_color(s_ap_saved_lbl, lv_color_hex(0x888888), 0);
    }
}

/* ctrl kommt alle 2 s; älter als das → Verbindung zum Sensorboard weg */
#define AP_SB_STALE_US  (10LL * 1000 * 1000)

static void ap_update_sb_label(void)
{
    if (!s_ap_sb_lbl) return;
    womo_sensor_data_t sd = {0};
    bool fresh = womo_sensorboard_get_latest_data(&sd) && sd.sb_wifi.valid &&
                 (esp_timer_get_time() - sd.sb_wifi.rx_us) < AP_SB_STALE_US;

    char buf[80];
    uint32_t col = 0x888888;
    if (!fresh) {
        snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_AP_SB_NO_DATA));
    } else if (sd.sb_wifi.trial) {
        snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_AP_SB_TRIAL));
        col = 0x1565C0;
    } else if (!sd.sb_wifi.connected) {
        snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_AP_SB_OFFLINE));
        col = 0xC62828;
    } else {
        snprintf(buf, sizeof(buf), womo_locale_get_string(STR_AP_SB_CONNECTED_FMT),
                 sd.sb_wifi.ssid, sd.sb_wifi.rssi);
        /* Orange, wenn das Sensorboard in einem anderen Netz hängt als das Display */
        char own[33] = "";
        bool same = (womo_wifi_get_ssid(own, sizeof(own)) == ESP_OK) &&
                    strcmp(own, sd.sb_wifi.ssid) == 0;
        col = same ? 0x2E7D32 : 0xE65100;
    }
    lv_label_set_text(s_ap_sb_lbl, buf);
    lv_obj_set_style_text_color(s_ap_sb_lbl, lv_color_hex(col), 0);
}

/* ── AP-Tab: Scan-Popup ─────────────────────────────────────── */

static uint8_t ap_rssi_to_pct(int8_t rssi)
{
    if (rssi >= -50) return 100;
    if (rssi <= -100) return 0;
    return (uint8_t)((rssi + 100) * 2);
}

static void ap_scan_popup_close_cb(lv_event_t *e)
{
    (void)e;
    close_ap_scan_popup();
}

static void ap_scan_list_btn_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;

    lv_obj_t *btn = lv_event_get_target(e);
    uint32_t idx = lv_obj_get_index(btn);
    if (idx >= s_ap_scan_result_count) {
        close_ap_scan_popup();
        return;
    }

    strncpy(s_ap_selected_ssid,
            s_ap_scan_results[idx].ssid,
            sizeof(s_ap_selected_ssid) - 1);
    s_ap_selected_ssid[sizeof(s_ap_selected_ssid) - 1] = '\0';

    close_ap_scan_popup();

    /* Vorhandenes NVS-Passwort vorausfüllen */
    char pwd_buf[65] = "";
    womo_wifi_get_known_credentials(s_ap_selected_ssid, pwd_buf, sizeof(pwd_buf));
    /* Prüfe auch im womo_ap_cfg-Namespace */
    if (pwd_buf[0] == '\0') {
        char saved_ssid[33] = {0}, saved_pass[65] = {0};
        if (womo_ap_cfg_load(saved_ssid, sizeof(saved_ssid),
                             saved_pass, sizeof(saved_pass)) == ESP_OK &&
            strcmp(saved_ssid, s_ap_selected_ssid) == 0) {
            strncpy(pwd_buf, saved_pass, sizeof(pwd_buf) - 1);
        }
    }

    char status_buf[48];
    snprintf(status_buf, sizeof(status_buf), "Ausgewaehlt: %s", s_ap_selected_ssid);
    ap_set_status(status_buf);

    if (s_ap_password_lbl)
        lv_obj_clear_flag(s_ap_password_lbl, LV_OBJ_FLAG_HIDDEN);
    if (s_ap_password_area) {
        lv_obj_clear_flag(s_ap_password_area, LV_OBJ_FLAG_HIDDEN);
        womo_keyboard_pw_toggle_reset(s_ap_password_area);   /* neues Netz: wieder verborgen */
        lv_textarea_set_text(s_ap_password_area, pwd_buf);
    }
    if (s_ap_save_btn)
        lv_obj_clear_flag(s_ap_save_btn, LV_OBJ_FLAG_HIDDEN);
}

static void show_ap_scan_popup(void)
{
    close_ap_scan_popup();
    if (s_ap_scan_result_count == 0 || !s_overlay) return;

    s_ap_scan_popup = lv_obj_create(s_overlay);
    lv_obj_set_size(s_ap_scan_popup, 420, 320);
    lv_obj_center(s_ap_scan_popup);
    lv_obj_set_style_bg_color(s_ap_scan_popup, lv_color_white(), 0);
    lv_obj_set_style_radius(s_ap_scan_popup, 8, 0);
    lv_obj_set_style_pad_all(s_ap_scan_popup, 12, 0);
    lv_obj_set_flex_flow(s_ap_scan_popup, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_shadow_width(s_ap_scan_popup, 20, 0);
    lv_obj_set_style_shadow_opa(s_ap_scan_popup, LV_OPA_30, 0);
    lv_obj_move_foreground(s_ap_scan_popup);

    lv_obj_t *popup_hdr = lv_obj_create(s_ap_scan_popup);
    lv_obj_remove_style_all(popup_hdr);
    lv_obj_set_size(popup_hdr, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(popup_hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(popup_hdr,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_bottom(popup_hdr, 8, 0);

    lv_obj_t *popup_title = lv_label_create(popup_hdr);
    lv_label_set_text(popup_title, "WLAN-Netzwerk auswahlen");
    lv_obj_set_style_text_font(popup_title, &lv_font_montserrat_16, 0);
    lv_obj_set_flex_grow(popup_title, 1);

    lv_obj_t *popup_close = lv_btn_create(popup_hdr);
    lv_obj_set_style_pad_all(popup_close, 6, 0);
    lv_obj_add_event_cb(popup_close, ap_scan_popup_close_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *close_lbl = lv_label_create(popup_close);
    lv_label_set_text(close_lbl, LV_SYMBOL_CLOSE);

    s_ap_scan_list = lv_list_create(s_ap_scan_popup);
    lv_obj_set_width(s_ap_scan_list, LV_PCT(100));
    lv_obj_set_flex_grow(s_ap_scan_list, 1);

    for (size_t i = 0; i < s_ap_scan_result_count; i++) {
        char ssid_buf[34];
        if (s_ap_scan_results[i].ssid[0]) {
            strncpy(ssid_buf, s_ap_scan_results[i].ssid, 33);
            ssid_buf[33] = '\0';
        } else {
            strcpy(ssid_buf, "<versteckt>");
        }
        int8_t rssi = s_ap_scan_results[i].rssi;
        uint8_t pct = ap_rssi_to_pct(rssi);
        char text[80];
        snprintf(text, sizeof(text), "%s  (%d/%u%%)", ssid_buf, (int)rssi, (unsigned)pct);
        wifi_auth_mode_t auth = s_ap_scan_results[i].auth_mode;
        bool open_net = (auth == WIFI_AUTH_OPEN || auth == WIFI_AUTH_OWE);
        if (open_net) strlcat(text, womo_locale_get_string(STR_AP_SCAN_OPEN_SUFFIX), sizeof(text));
        lv_obj_t *btn = lv_list_add_btn(s_ap_scan_list, LV_SYMBOL_WIFI, text);
        lv_obj_add_event_cb(btn, ap_scan_list_btn_cb, LV_EVENT_CLICKED, NULL);
        if (open_net) {
            /* Offene Netze sind nicht zulässig: anzeigen, aber nicht wählbar */
            lv_obj_set_style_text_font(lv_obj_get_child(btn, -1), &lv_font_montserrat_14_german, 0);
            lv_obj_add_state(btn, LV_STATE_DISABLED);
        }
    }
}

/* ── AP-Tab: Scan-Callback (außerhalb LVGL-Task) ────────────── */

static void ap_scan_callback(const womo_wifi_scan_result_t *results,
                              size_t count, esp_err_t status, void *user_data)
{
    (void)user_data;

    size_t stored = 0;
    if (results && count > 0 && status == ESP_OK) {
        for (size_t i = 0; i < count && stored < MAX_AP_SCAN; i++) {
            if (results[i].ssid[0] == '\0') continue;
            s_ap_scan_results[stored++] = results[i];
        }
    }
    s_ap_scan_result_count = stored;

    if (!lvgl_port_lock(-1)) {
        s_ap_scan_in_progress = false;
        return;
    }

    s_ap_scan_in_progress = false;

    if (!s_overlay) {
        lvgl_port_unlock();
        return;
    }

    if (s_ap_scan_spinner) lv_obj_add_flag(s_ap_scan_spinner, LV_OBJ_FLAG_HIDDEN);
    if (s_ap_scan_btn)     lv_obj_clear_state(s_ap_scan_btn, LV_STATE_DISABLED);

    if (status != ESP_OK || stored == 0) {
        ap_set_status("Keine Netze gefunden");
    } else {
        char buf[48];
        snprintf(buf, sizeof(buf), "%zu Netzwerk%s gefunden",
                 stored, stored == 1 ? "" : "e");
        ap_set_status(buf);
        show_ap_scan_popup();
    }

    lvgl_port_unlock();
}

/* ── AP-Tab: Connect-Task ───────────────────────────────────── */

typedef struct {
    char ssid[33];
    char password[65];
    char prev_ssid[33];       /* gespeicherte Daten vor dem Wechsel (Abbruch → zurück) */
    char prev_password[65];
} ap_connect_params_t;

/* Antwort aus der Rückfrage (LVGL-Task) an den wartenden Connect-Task */
static void ap_confirm_btn_cb(lv_event_t *e)
{
    uint32_t v = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    if (s_ap_confirm_box) {
        lv_msgbox_close_async(s_ap_confirm_box);
        s_ap_confirm_box = NULL;
    }
    if (s_ap_confirm_task) xTaskNotify(s_ap_confirm_task, v, eSetValueWithOverwrite);
}

/* Aus ap_connect_task_fn: Sensorboard hat nicht quittiert. Ohne die neuen Daten
 * bliebe es auf dem alten Kanal, nach dem Wechsel des Displays wären beide
 * getrennt. Deshalb nachfragen statt einfach zu wechseln. true = trotzdem wechseln. */
static bool ap_confirm_switch(void)
{
    uint32_t v = 0;
    xTaskNotifyStateClear(NULL);
    ulTaskNotifyValueClear(NULL, UINT32_MAX);
    s_ap_confirm_task = xTaskGetCurrentTaskHandle();

    bool shown = false;
    if (lvgl_port_lock(-1)) {
        if (s_overlay) {
            s_ap_confirm_box = lv_msgbox_create(s_overlay);
            lv_obj_set_style_text_font(s_ap_confirm_box, &lv_font_montserrat_14_german, 0);
            lv_msgbox_add_title(s_ap_confirm_box, womo_locale_get_string(STR_AP_SB_CONFIRM_TITLE));
            lv_msgbox_add_text(s_ap_confirm_box, womo_locale_get_string(STR_AP_SB_CONFIRM_TEXT));
            lv_obj_t *b_sw = lv_msgbox_add_footer_button(s_ap_confirm_box,
                                 womo_locale_get_string(STR_AP_SB_CONFIRM_SWITCH));
            lv_obj_t *b_cc = lv_msgbox_add_footer_button(s_ap_confirm_box,
                                 womo_locale_get_string(STR_AP_SB_CONFIRM_CANCEL));
            lv_obj_set_style_bg_color(b_sw, lv_color_hex(0xC62828), 0);
            lv_obj_add_event_cb(b_sw, ap_confirm_btn_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)AP_CONFIRM_SWITCH);
            lv_obj_add_event_cb(b_cc, ap_confirm_btn_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)AP_CONFIRM_CANCEL);
            lv_obj_set_width(s_ap_confirm_box, 520);
            lv_obj_center(s_ap_confirm_box);
            shown = true;
        }
        lvgl_port_unlock();
    }
    if (shown) {
        xTaskNotifyWait(0, UINT32_MAX, &v, pdMS_TO_TICKS(AP_CONFIRM_TIMEOUT_MS));
    }
    s_ap_confirm_task = NULL;
    if (lvgl_port_lock(-1)) {
        if (s_ap_confirm_box) {               /* Zeit abgelaufen */
            lv_msgbox_close(s_ap_confirm_box);
            s_ap_confirm_box = NULL;
        }
        lvgl_port_unlock();
    }
    ESP_LOGI(TAG, "AP-Connect: Sensorboard nicht erreicht → %s",
             v == AP_CONFIRM_SWITCH ? "trotzdem wechseln" : "abgebrochen");
    return v == AP_CONFIRM_SWITCH;
}

static void ap_connect_task_fn(void *arg)
{
    ap_connect_params_t params = {0};
    if (arg) {
        memcpy(&params, arg, sizeof(params));
        free(arg);
    }

    if (params.ssid[0] == '\0') {
        s_ap_connect_task = NULL;
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "AP-Connect: '%s'", params.ssid);

    /* 1. Erst das Sensorboard umstellen, solange beide noch auf demselben
     *    Kanal sind – nach dem eigenen Wechsel ist es per ESP-NOW evtl. nicht
     *    mehr erreichbar. Das Sensorboard testet die Daten selbst und fällt
     *    bei Fehlschlag auf seine alten zurück. */
    if (lvgl_port_lock(-1)) {
        if (s_overlay) ap_set_status(womo_locale_get_string(STR_AP_SB_SENDING));
        lvgl_port_unlock();
    }
    esp_err_t sb_err = womo_sensorboard_send_wifi_credentials_wait(params.ssid, params.password, 3);

    if (sb_err != ESP_OK && !ap_confirm_switch()) {
        /* Abgebrochen: gespeicherte AP-Daten zurück (Task hat internen Stack → NVS ok) */
        ap_cfg_save(params.prev_ssid, params.prev_password);
        if (lvgl_port_lock(-1)) {
            if (s_overlay) {
                ap_update_saved_label();
                ap_set_status(womo_locale_get_string(STR_AP_SB_CANCELLED));
                if (s_ap_save_btn) lv_obj_clear_flag(s_ap_save_btn, LV_OBJ_FLAG_HIDDEN);
            }
            lvgl_port_unlock();
        }
        s_ap_connect_task = NULL;
        vTaskDelete(NULL);
        return;
    }

    if (lvgl_port_lock(-1)) {
        if (s_overlay) {
            char buf[80];
            snprintf(buf, sizeof(buf), womo_locale_get_string(STR_AP_CONNECTING_FMT), params.ssid);
            ap_set_status(buf);
        }
        lvgl_port_unlock();
    }

    /* 2. (Bestehende Verbindung trennt womo_wifi_connect selbst, ohne das WLAN zu
     *    stoppen – womo_wifi_disconnect() hätte auch ESP-NOW stillgelegt.) */

    /* 3. Display selbst verbinden */
    esp_err_t err = womo_wifi_connect(params.ssid,
                                       params.password[0] ? params.password : NULL,
                                       3);

    /* 4. Gescheitert → zurück ins bisherige Netz (wie das Sensorboard bei seinem Test).
     *    Hat das Sensorboard schon gewechselt, findet es das Display über die Kanalsuche
     *    wieder und holt sich die Zugangsdaten per wifi_pass_request. */
    bool fell_back = false;
    if (err != ESP_OK && params.prev_ssid[0] != '\0' && strcmp(params.prev_ssid, params.ssid) != 0) {
        ESP_LOGW(TAG, "AP-Verbindung zu '%s' fehlgeschlagen (%s) – zurück zu '%s'",
                 params.ssid, esp_err_to_name(err), params.prev_ssid);
        ap_cfg_save(params.prev_ssid, params.prev_password);
        womo_wifi_connect(params.prev_ssid, params.prev_password[0] ? params.prev_password : NULL, 3);
        fell_back = true;
    }

    if (lvgl_port_lock(-1)) {
        if (s_overlay) {
            char buf[128];
            if (err == ESP_OK) {
                snprintf(buf, sizeof(buf), womo_locale_get_string(STR_AP_CONNECTED_FMT), params.ssid);
                ap_update_saved_label();
            } else {
                snprintf(buf, sizeof(buf), womo_locale_get_string(STR_AP_CONNECT_FAIL_FMT),
                         esp_err_to_name(err));
                if (fell_back) {
                    char fb[64];
                    snprintf(fb, sizeof(fb), womo_locale_get_string(STR_AP_FALLBACK_FMT), params.prev_ssid);
                    strlcat(buf, fb, sizeof(buf));
                    ap_update_saved_label();
                }
                if (s_ap_save_btn) lv_obj_clear_flag(s_ap_save_btn, LV_OBJ_FLAG_HIDDEN);
            }
            if (sb_err != ESP_OK) {
                strlcat(buf, womo_locale_get_string(sb_err == ESP_ERR_TIMEOUT
                                                        ? STR_AP_SB_NO_ACK : STR_AP_SB_REJECTED),
                        sizeof(buf));
            }
            ap_set_status(buf);
        }
        lvgl_port_unlock();
    }

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "AP-Verbindung zu '%s' fehlgeschlagen: %s",
                 params.ssid, esp_err_to_name(err));
    }
    ESP_LOGI(TAG, "ap_cfg_conn: Stack-Reserve %u Byte",
             (unsigned)uxTaskGetStackHighWaterMark(NULL));

    s_ap_connect_task = NULL;
    vTaskDelete(NULL);
}

/* ── AP-Tab: Event-Callbacks ────────────────────────────────── */

static void ap_password_event_cb(lv_event_t *e)
{
    if (!s_ap_password_area || !s_ap_keyboard) return;
    lv_event_code_t code = lv_event_get_code(e);

    if (code == LV_EVENT_FOCUSED) {
        lv_keyboard_set_textarea(s_ap_keyboard, s_ap_password_area);
        lv_obj_clear_flag(s_ap_keyboard, LV_OBJ_FLAG_HIDDEN);
        lvgl_touch_set_fast_mode(true);
        if (s_panel) lv_obj_align(s_panel, LV_ALIGN_TOP_MID, 0, 10);
    } else if (code == LV_EVENT_DEFOCUSED) {
        ap_hide_keyboard();
    } else if (code == LV_EVENT_READY) {
        ap_hide_keyboard();
    }
}

static void ap_scan_btn_cb(lv_event_t *e)
{
    (void)e;
    if (s_ap_scan_in_progress || womo_wifi_is_scan_in_progress()) return;

    s_ap_scan_in_progress = true;
    s_ap_scan_result_count = 0;
    s_ap_selected_ssid[0] = '\0';

    if (s_ap_scan_btn)    lv_obj_add_state(s_ap_scan_btn, LV_STATE_DISABLED);
    if (s_ap_scan_spinner) lv_obj_clear_flag(s_ap_scan_spinner, LV_OBJ_FLAG_HIDDEN);
    if (s_ap_password_lbl) lv_obj_add_flag(s_ap_password_lbl, LV_OBJ_FLAG_HIDDEN);
    if (s_ap_password_area) lv_obj_add_flag(s_ap_password_area, LV_OBJ_FLAG_HIDDEN);
    if (s_ap_save_btn)     lv_obj_add_flag(s_ap_save_btn, LV_OBJ_FLAG_HIDDEN);
    ap_set_status("Suche laeuft ...");

    esp_err_t err = womo_wifi_scan_async(ap_scan_callback, NULL);
    if (err != ESP_OK) {
        s_ap_scan_in_progress = false;
        if (s_ap_scan_btn)    lv_obj_clear_state(s_ap_scan_btn, LV_STATE_DISABLED);
        if (s_ap_scan_spinner) lv_obj_add_flag(s_ap_scan_spinner, LV_OBJ_FLAG_HIDDEN);
        ap_set_status("Scan nicht moeglich");
        ESP_LOGW(TAG, "AP-Scan fehlgeschlagen: %s", esp_err_to_name(err));
    }
}

/* Speichern + Verbinden nach bestandener Prüfung */
static void ap_start_save(const char *pwd)
{
    ap_connect_params_t *params = calloc(1, sizeof(ap_connect_params_t));
    if (!params) {
        ap_set_status("Kein Speicher");
        return;
    }
    /* Bisherige Daten merken: bei Abbruch in der Rückfrage wiederherstellen */
    womo_ap_cfg_load(params->prev_ssid, sizeof(params->prev_ssid),
                     params->prev_password, sizeof(params->prev_password));

    /* 1. Sofort in NVS speichern (auch wenn Verbindung scheitert) */
    esp_err_t nvs_err = ap_cfg_save(s_ap_selected_ssid, pwd);
    if (nvs_err == ESP_OK) {
        ESP_LOGI(TAG, "AP-Konfiguration gespeichert: '%s'", s_ap_selected_ssid);
        ap_update_saved_label();
    } else {
        ESP_LOGW(TAG, "NVS-Speichern fehlgeschlagen: %s", esp_err_to_name(nvs_err));
    }

    /* 2. Sensorboard umstellen + verbinden (im Task, wartet auf ACK) */
    strncpy(params->ssid, s_ap_selected_ssid, sizeof(params->ssid) - 1);
    strncpy(params->password, pwd, sizeof(params->password) - 1);

    BaseType_t created = xTaskCreate(ap_connect_task_fn,
                                      "ap_cfg_conn",
                                      AP_TASK_STACK,
                                      params,
                                      AP_TASK_PRIO,
                                      &s_ap_connect_task);
    if (created != pdPASS) {
        free(params);
        s_ap_connect_task = NULL;
        ap_set_status("Task-Fehler");
        return;
    }

    ap_set_status(womo_locale_get_string(STR_AP_SB_SENDING));
    if (s_ap_save_btn) lv_obj_add_flag(s_ap_save_btn, LV_OBJ_FLAG_HIDDEN);
}

/* ── AP-Tab: Sicherheitsabfrage (bisheriges Passwort) ───────── */

/* Restliche Sperrzeit in Sekunden, 0 = nicht gesperrt */
static uint32_t ap_pwchk_lock_remaining_s(void)
{
    pwchk_lock_t *lk = &s_pwchk_lock[s_pwchk_mode];
    if (!lk->locked) return 0;
    uint32_t elapsed = lv_tick_elaps(lk->lock_tick);
    if (elapsed >= AP_PWCHK_LOCK_MS) {
        lk->locked = false;
        return 0;
    }
    return (AP_PWCHK_LOCK_MS - elapsed + 999) / 1000;
}

/* Meldung im Popup: Fehler/Sperre rot, „wieder möglich“ grün */
static void ap_pwchk_set_msg_col(const char *text, uint32_t col)
{
    if (!s_ap_pwchk_msg) return;
    lv_label_set_text(s_ap_pwchk_msg, text ? text : "");
    lv_obj_set_style_text_color(s_ap_pwchk_msg, lv_color_hex(col), 0);
}

static void ap_pwchk_set_msg(const char *text)
{
    ap_pwchk_set_msg_col(text, 0xC62828);
}

static void ap_pwchk_show_locked(void)
{
    s_pwchk_shown_s = ap_pwchk_lock_remaining_s();
    char buf[80];
    snprintf(buf, sizeof(buf), womo_locale_get_string(STR_AP_PWCHK_LOCKED_FMT), (int)s_pwchk_shown_s);
    ap_pwchk_set_msg(buf);
    if (s_ap_pwchk_ok_btn) lv_obj_add_state(s_ap_pwchk_ok_btn, LV_STATE_DISABLED);
}

/* Aus rtc_poll_timer_cb (100 ms): Sperre im offenen Popup sekundengenau herunterzählen */
static void ap_pwchk_tick(void)
{
    if (!s_ap_pwchk_popup || !s_ap_pwchk_area) return;
    bool was_locked = s_pwchk_lock[s_pwchk_mode].locked;
    uint32_t left = ap_pwchk_lock_remaining_s();     /* hebt die Sperre bei Ablauf auf */
    if (left > 0) {
        if (left != s_pwchk_shown_s) ap_pwchk_show_locked();
    } else if (was_locked || s_pwchk_shown_s > 0) {
        s_pwchk_shown_s = 0;
        ap_pwchk_set_msg_col(womo_locale_get_string(STR_AP_PWCHK_UNLOCKED), 0x2E7D32);
        if (s_ap_pwchk_ok_btn) lv_obj_clear_state(s_ap_pwchk_ok_btn, LV_STATE_DISABLED);
        lv_obj_add_state(s_ap_pwchk_area, LV_STATE_FOCUSED);
        lv_obj_send_event(s_ap_pwchk_area, LV_EVENT_FOCUSED, NULL);
    }
}

static void ap_pwchk_close(void)
{
    ap_hide_keyboard();
    if (s_ap_keyboard) lv_keyboard_set_mode(s_ap_keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
    if (s_ap_pwchk_popup) {
        /* async: Aufruf kommt aus Events von Kindobjekten des Popups */
        lv_obj_delete_async(s_ap_pwchk_popup);
        s_ap_pwchk_popup  = NULL;
        s_ap_pwchk_area   = NULL;
        s_ap_pwchk_msg    = NULL;
        s_ap_pwchk_ok_btn = NULL;
        s_pwchk_shown_s   = 0;
    }
}

static void ap_pwchk_cancel_cb(lv_event_t *e)
{
    (void)e;
    ap_pwchk_close();
    memset(s_ap_pending_pwd, 0, sizeof(s_ap_pending_pwd));
}

static void ap_pwchk_confirm(void)
{
    if (!s_ap_pwchk_area) return;
    if (ap_pwchk_lock_remaining_s() > 0) {
        ap_pwchk_show_locked();
        return;
    }

    const char *input = lv_textarea_get_text(s_ap_pwchk_area);
    bool pin_ok = (strcmp(input, WOMO_SERVICE_PIN) == 0);
    bool ok = pin_ok;
    if (s_pwchk_mode == PWCHK_AP && !ok) {
        /* bisheriges WLAN-Passwort; die Service-PIN gilt als Ausweg, falls es vergessen ist */
        char saved_ssid[33] = {0}, saved_pass[65] = {0};
        womo_ap_cfg_load(saved_ssid, sizeof(saved_ssid), saved_pass, sizeof(saved_pass));
        ok = (strcmp(input, saved_pass) == 0);
        memset(saved_pass, 0, sizeof(saved_pass));
    }
    lv_textarea_set_text(s_ap_pwchk_area, "");

    pwchk_lock_t *lk = &s_pwchk_lock[s_pwchk_mode];
    if (!ok) {
        lk->fails++;
        ESP_LOGW(TAG, "%s falsch (%u/%u)", s_pwchk_mode == PWCHK_SVC ? "Service-PIN" : "AP-Passwort",
                 (unsigned)lk->fails, (unsigned)AP_PWCHK_MAX_FAILS);
        if (lk->fails >= AP_PWCHK_MAX_FAILS) {
            lk->fails     = 0;
            lk->locked    = true;
            lk->lock_tick = lv_tick_get();
            ap_pwchk_show_locked();
        } else {
            char buf[64];
            snprintf(buf, sizeof(buf),
                     womo_locale_get_string(s_pwchk_mode == PWCHK_SVC ? STR_SVC_PIN_WRONG_FMT
                                                                      : STR_AP_PWCHK_WRONG_FMT),
                     (int)lk->fails, AP_PWCHK_MAX_FAILS);
            ap_pwchk_set_msg(buf);
        }
        return;
    }

    lk->fails = 0;
    if (s_pwchk_mode == PWCHK_SVC) {
        ap_pwchk_close();
        svc_open();
        return;
    }
    if (pin_ok) ESP_LOGI(TAG, "AP-Wechsel mit Service-PIN freigegeben");
    /* Netz aus dem Zeitpunkt der Abfrage, nicht eine inzwischen geänderte Auswahl */
    strlcpy(s_ap_selected_ssid, s_ap_pending_ssid, sizeof(s_ap_selected_ssid));
    char pwd[65];
    strlcpy(pwd, s_ap_pending_pwd, sizeof(pwd));
    memset(s_ap_pending_pwd, 0, sizeof(s_ap_pending_pwd));
    ap_pwchk_close();
    ap_start_save(pwd);
    memset(pwd, 0, sizeof(pwd));
}

static void ap_pwchk_confirm_cb(lv_event_t *e)
{
    (void)e;
    ap_pwchk_confirm();
}

static void ap_pwchk_area_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_FOCUSED) {
        if (s_ap_keyboard) {
            lv_keyboard_set_textarea(s_ap_keyboard, s_ap_pwchk_area);
            lv_obj_clear_flag(s_ap_keyboard, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(s_ap_keyboard);
            lvgl_touch_set_fast_mode(true);
        }
    } else if (code == LV_EVENT_READY) {
        ap_pwchk_confirm();
    } else if (code == LV_EVENT_CANCEL) {
        ap_hide_keyboard();
    }
}

static lv_obj_t *ap_pwchk_make_btn(lv_obj_t *parent, womo_string_id_t str, uint32_t color,
                                   lv_event_cb_t cb)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_size(btn, 140, 38);
    lv_obj_set_style_bg_color(btn, lv_color_hex(color), 0);
    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, womo_locale_get_string(str));
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14_german, 0);
    lv_obj_center(lbl);
    return btn;
}

/* mode PWCHK_AP: name = SSID des bisherigen Netzes; PWCHK_SVC: name ungenutzt */
static void ap_pwchk_show(pwchk_mode_t mode, const char *name)
{
    ap_pwchk_close();
    if (!s_overlay) return;
    s_pwchk_mode = mode;
    bool svc = (mode == PWCHK_SVC);

    /* Oben platziert, damit die Tastatur (unten) das Feld nicht verdeckt */
    s_ap_pwchk_popup = lv_obj_create(s_overlay);
    lv_obj_set_size(s_ap_pwchk_popup, 460, 230);
    lv_obj_align(s_ap_pwchk_popup, LV_ALIGN_TOP_MID, 0, 20);
    lv_obj_set_style_bg_color(s_ap_pwchk_popup, lv_color_white(), 0);
    lv_obj_set_style_radius(s_ap_pwchk_popup, 8, 0);
    lv_obj_set_style_pad_all(s_ap_pwchk_popup, 14, 0);
    lv_obj_set_style_shadow_width(s_ap_pwchk_popup, 20, 0);
    lv_obj_set_style_shadow_opa(s_ap_pwchk_popup, LV_OPA_30, 0);
    lv_obj_clear_flag(s_ap_pwchk_popup, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(s_ap_pwchk_popup, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_ap_pwchk_popup, 8, 0);
    lv_obj_move_foreground(s_ap_pwchk_popup);

    char buf[80];
    if (svc) {
        snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SVC_PIN_TITLE));
    } else {
        snprintf(buf, sizeof(buf), womo_locale_get_string(STR_AP_PWCHK_TITLE_FMT), name);
    }
    lv_obj_t *title = lv_label_create(s_ap_pwchk_popup);
    lv_label_set_text(title, buf);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_16_german, 0);
    lv_obj_set_width(title, LV_PCT(100));
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);

    lv_obj_t *hint = lv_label_create(s_ap_pwchk_popup);
    lv_label_set_text(hint, womo_locale_get_string(svc ? STR_SVC_PIN_HINT : STR_AP_PWCHK_HINT));
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_12_german, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0x444444), 0);

    s_ap_pwchk_area = lv_textarea_create(s_ap_pwchk_popup);
    lv_textarea_set_one_line(s_ap_pwchk_area, true);
    lv_textarea_set_password_mode(s_ap_pwchk_area, true);
    lv_textarea_set_password_show_time(s_ap_pwchk_area, 800);
    lv_textarea_set_placeholder_text(s_ap_pwchk_area,
        womo_locale_get_string(svc ? STR_SVC_PIN_PLACEHOLDER : STR_AP_PWCHK_PLACEHOLDER));
    lv_textarea_set_max_length(s_ap_pwchk_area, svc ? 8 : 64);
    if (svc) lv_textarea_set_accepted_chars(s_ap_pwchk_area, "0123456789");
    if (s_ap_keyboard) {
        lv_keyboard_set_mode(s_ap_keyboard, svc ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_LOWER);
    }
    lv_obj_set_width(s_ap_pwchk_area, LV_PCT(100));
    lv_obj_set_style_text_font(s_ap_pwchk_area, &lv_font_montserrat_14_german, 0);
    lv_obj_add_event_cb(s_ap_pwchk_area, ap_pwchk_area_event_cb, LV_EVENT_ALL, NULL);
    if (!svc) womo_keyboard_add_pw_toggle(s_ap_pwchk_area);   /* Auge nur beim Passwort, nicht bei der Service-PIN */

    s_ap_pwchk_msg = lv_label_create(s_ap_pwchk_popup);
    lv_label_set_text(s_ap_pwchk_msg, "");
    lv_obj_set_style_text_font(s_ap_pwchk_msg, &lv_font_montserrat_12_german, 0);
    lv_obj_set_style_text_color(s_ap_pwchk_msg, lv_color_hex(0xC62828), 0);

    lv_obj_t *row = lv_obj_create(s_ap_pwchk_popup);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 10, 0);
    ap_pwchk_make_btn(row, STR_AP_PWCHK_CANCEL,  0x757575, ap_pwchk_cancel_cb);
    s_ap_pwchk_ok_btn = ap_pwchk_make_btn(row, STR_AP_PWCHK_CONFIRM, 0x2E7D32, ap_pwchk_confirm_cb);

    if (ap_pwchk_lock_remaining_s() > 0) {
        ap_pwchk_show_locked();
    } else {
        lv_obj_add_state(s_ap_pwchk_area, LV_STATE_FOCUSED);
        lv_obj_send_event(s_ap_pwchk_area, LV_EVENT_FOCUSED, NULL);
    }
}

static void ap_save_btn_cb(lv_event_t *e)
{
    (void)e;
    if (s_ap_connect_task || s_ap_pwchk_popup) return;
    if (s_ap_selected_ssid[0] == '\0') {
        ap_set_status("Kein Netzwerk ausgewaehlt");
        return;
    }

    /* Keyboard schließen falls offen */
    ap_hide_keyboard();

    const char *pwd = "";
    if (s_ap_password_area) {
        pwd = lv_textarea_get_text(s_ap_password_area);
    }

    /* Offene Netze sind nicht zulässig */
    if (pwd[0] == '\0') {
        ap_set_status(womo_locale_get_string(STR_AP_OPEN_NOT_ALLOWED));
        return;
    }
    if (strlen(pwd) < WOMO_WIFI_PASS_MIN_LEN) {
        char buf[64];
        snprintf(buf, sizeof(buf), womo_locale_get_string(STR_AP_PASS_TOO_SHORT_FMT),
                 WOMO_WIFI_PASS_MIN_LEN);
        ap_set_status(buf);
        return;
    }

    /* Sicherheitsabfrage: gespeichertes Netz mit Passwort und echter Änderung
     * → bisheriges Passwort bestätigen lassen */
    char saved_ssid[33] = {0}, saved_pass[65] = {0};
    bool need_check = false;
    if (womo_ap_cfg_load(saved_ssid, sizeof(saved_ssid), saved_pass, sizeof(saved_pass)) == ESP_OK &&
        saved_ssid[0] != '\0' && saved_pass[0] != '\0') {
        need_check = (strcmp(saved_ssid, s_ap_selected_ssid) != 0) ||
                     (strcmp(saved_pass, pwd) != 0);
    }
    memset(saved_pass, 0, sizeof(saved_pass));

    if (need_check) {
        strlcpy(s_ap_pending_ssid, s_ap_selected_ssid, sizeof(s_ap_pending_ssid));
        strlcpy(s_ap_pending_pwd, pwd, sizeof(s_ap_pending_pwd));
        ap_pwchk_show(PWCHK_AP, saved_ssid);
        return;
    }
    ap_start_save(pwd);
}

/* ── Tab-Aufbau ─────────────────────────────────────────────── */

static lv_obj_t *make_tab_base(lv_obj_t *tab)
{
    lv_obj_clear_flag(tab, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(tab, PAD, 0);
    lv_obj_set_style_bg_color(tab, lv_color_hex(0xF5F5F5), 0);
    lv_obj_set_style_bg_opa(tab, LV_OPA_COVER, 0);
    return tab;
}

static lv_obj_t *make_section_sep_at(lv_obj_t *parent, int x, int y, int w)
{
    lv_obj_t *sep = lv_obj_create(parent);
    lv_obj_set_size(sep, w, 1);
    lv_obj_set_pos(sep, x, y);
    lv_obj_set_style_bg_color(sep, lv_color_hex(0xCCCCCC), 0);
    lv_obj_set_style_border_width(sep, 0, 0);
    lv_obj_set_style_radius(sep, 0, 0);
    lv_obj_clear_flag(sep, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return sep;
}

static lv_obj_t *make_section_sep(lv_obj_t *parent, int y, int w)
{
    return make_section_sep_at(parent, PAD, y, w);
}

/* Abschnittstitel (übersetzt, 16 px mit Umlauten) + Trennlinie 26 px darunter */
static lv_obj_t *make_section_title(lv_obj_t *parent, int x, int y, int w, womo_string_id_t id)
{
    lv_obj_t *title = lv_label_create(parent);
    lv_label_set_text(title, womo_locale_get_string(id));
    lv_obj_set_style_text_font(title, &lv_font_montserrat_16_german_bold, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0x333333), 0);
    lv_obj_set_pos(title, x, y);
    make_section_sep_at(parent, x, y + 26, w);
    return title;
}

/* Sprachwahl als Abschnitt im System-Tab (Buttons untereinander, 36 px hoch, ab y + 38) */
static void build_lang_section(lv_obj_t *tab, int x, int y, int w)
{
    s_lang_title_lbl = make_section_title(tab, x, y, w, STR_LANG_SECTION);

    bool is_de = (womo_locale_get() == WOMO_LOCALE_DE);

    lv_obj_t *btn_de = lv_btn_create(tab);
    lv_obj_set_size(btn_de, 150, 36);
    lv_obj_set_pos(btn_de, x, y + 38);
    lv_obj_set_style_bg_color(btn_de, is_de ? lv_color_hex(0x1565C0) : lv_color_hex(0xC0C0C0), 0);
    lv_obj_set_style_radius(btn_de, 8, 0);
    lv_obj_set_style_border_width(btn_de, 0, 0);
    lv_obj_t *lbl_de = lv_label_create(btn_de);
    lv_label_set_text(lbl_de, "Deutsch");
    lv_obj_set_style_text_font(lbl_de, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(lbl_de, is_de ? lv_color_white() : lv_color_black(), 0);
    lv_obj_center(lbl_de);

    lv_obj_t *btn_en = lv_btn_create(tab);
    lv_obj_set_size(btn_en, 150, 36);
    lv_obj_set_pos(btn_en, x, y + 82);   /* unter Deutsch */
    lv_obj_set_style_bg_color(btn_en, !is_de ? lv_color_hex(0x1565C0) : lv_color_hex(0xC0C0C0), 0);
    lv_obj_set_style_radius(btn_en, 8, 0);
    lv_obj_set_style_border_width(btn_en, 0, 0);
    lv_obj_t *lbl_en = lv_label_create(btn_en);
    lv_label_set_text(lbl_en, "English");
    lv_obj_set_style_text_font(lbl_en, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(lbl_en, !is_de ? lv_color_white() : lv_color_black(), 0);
    lv_obj_center(lbl_en);

    lv_obj_add_event_cb(btn_de, lang_de_cb, LV_EVENT_CLICKED, btn_en);
    lv_obj_add_event_cb(btn_en, lang_en_cb, LV_EVENT_CLICKED, btn_de);
}

/* ── Ruuvi-Tag: Hilfsfunktionen ─────────────────────────────── */

static void rtc_tab_set_status(const char *text)
{
    if (s_ruuvi_status_lbl) lv_label_set_text(s_ruuvi_status_lbl, text ? text : "");
}

/* Verkabelter Bus-Sensor (BME680/280) hat immer Vorrang vor dem Ruuvi-Fallback
 * (siehe womo_sensorboard.h: is_ruuvi/batt_valid) – Scan/Config ist dann sinnlos. */
static bool ruuvi_wired_active(bool indoor, const womo_sensor_data_t *sd, bool have_sd)
{
    if (!have_sd) return false;
    return indoor
        ? (sd->bme680_indoor.valid && !sd->bme680_indoor.is_ruuvi)
        : (sd->bme680.valid && !sd->bme680.is_ruuvi);
}

/* Warnschwelle der Ruuvi-Knopfzelle (CR2477) abhängig von der Tag-Temperatur –
 * gleiche Bänder wie die Ruuvi-Station-App (Quelle: https://ruuvi.com/battery-usage/).
 * Prozent ist bei Lithium-Knopfzellen nicht sinnvoll (Spannung bis kurz vor Ende flach). */
static float ruuvi_batt_min_v(float temp_c)
{
    if (temp_c < -20.0f) return 2.0f;
    if (temp_c < 0.0f)   return 2.3f;
    return 2.5f;
}

static void ruuvi_refresh_labels(void)
{
    womo_sensor_data_t sd = {0};
    bool have_sd = womo_sensorboard_get_latest_data(&sd);
    bool wired_in  = ruuvi_wired_active(true, &sd, have_sd);
    bool wired_out = ruuvi_wired_active(false, &sd, have_sd);

    if (s_ruuvi_indoor_lbl) {
        char buf[64];
        if (wired_in) {
            snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SENS_WIRED_PRIORITY));
            lv_obj_set_style_text_color(s_ruuvi_indoor_lbl, lv_color_hex(0x888888), 0);
        } else if (s_ruuvi_indoor_mac[0] == '\0') {
            snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SENS_NOT_CONFIGURED));
            lv_obj_set_style_text_color(s_ruuvi_indoor_lbl, lv_color_hex(0x888888), 0);
        } else if (have_sd && sd.bme680_indoor.is_ruuvi && sd.bme680_indoor.batt_valid) {
            float v   = sd.bme680_indoor.batt_mv / 1000.0f;
            float v_min = ruuvi_batt_min_v(sd.bme680_indoor.temperature_c);
            snprintf(buf, sizeof(buf), womo_locale_get_string(STR_SENS_RUUVI_BATT_FMT),
                     s_ruuvi_indoor_mac, v, v_min, v < v_min ? " !" : "");
            lv_obj_set_style_text_color(s_ruuvi_indoor_lbl,
                v < v_min ? lv_color_hex(0xC62828) : lv_color_hex(0x2E7D32), 0);
        } else {
            snprintf(buf, sizeof(buf), "%s", s_ruuvi_indoor_mac);
            lv_obj_set_style_text_color(s_ruuvi_indoor_lbl, lv_color_hex(0x333333), 0);
        }
        lv_label_set_text(s_ruuvi_indoor_lbl, buf);
    }

    if (s_ruuvi_outdoor_lbl) {
        char buf[64];
        if (wired_out) {
            snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SENS_WIRED_PRIORITY));
            lv_obj_set_style_text_color(s_ruuvi_outdoor_lbl, lv_color_hex(0x888888), 0);
        } else if (s_ruuvi_outdoor_mac[0] == '\0') {
            snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SENS_NOT_CONFIGURED));
            lv_obj_set_style_text_color(s_ruuvi_outdoor_lbl, lv_color_hex(0x888888), 0);
        } else if (have_sd && sd.bme680.is_ruuvi && sd.bme680.batt_valid) {
            float v   = sd.bme680.batt_mv / 1000.0f;
            float v_min = ruuvi_batt_min_v(sd.bme680.temperature_c);
            snprintf(buf, sizeof(buf), womo_locale_get_string(STR_SENS_RUUVI_BATT_FMT),
                     s_ruuvi_outdoor_mac, v, v_min, v < v_min ? " !" : "");
            lv_obj_set_style_text_color(s_ruuvi_outdoor_lbl,
                v < v_min ? lv_color_hex(0xC62828) : lv_color_hex(0x2E7D32), 0);
        } else {
            snprintf(buf, sizeof(buf), "%s", s_ruuvi_outdoor_mac);
            lv_obj_set_style_text_color(s_ruuvi_outdoor_lbl, lv_color_hex(0x333333), 0);
        }
        lv_label_set_text(s_ruuvi_outdoor_lbl, buf);
    }

    /* Zweite Zeile: Sensoren des zugeordneten Tags, nur wenn Daten von ihm kommen */
    {
        bool tag_in  = !wired_in  && s_ruuvi_indoor_mac[0]  && have_sd && sd.bme680_indoor.is_ruuvi;
        bool tag_out = !wired_out && s_ruuvi_outdoor_mac[0] && have_sd && sd.bme680.is_ruuvi;
        if (s_ruuvi_sens_lbl[0]) {
            lv_label_set_text(s_ruuvi_sens_lbl[0], !tag_in ? "" : womo_locale_get_string(
                sd.bme680_indoor.ruuvi_press ? STR_SENS_RUUVI_THP : STR_SENS_RUUVI_TH));
        }
        if (s_ruuvi_sens_lbl[1]) {
            lv_label_set_text(s_ruuvi_sens_lbl[1], !tag_out ? "" : womo_locale_get_string(
                sd.bme680.ruuvi_press ? STR_SENS_RUUVI_THP : STR_SENS_RUUVI_TH));
        }
    }

    if (s_ruuvi_scan_btn_in) {
        if (wired_in) lv_obj_add_state(s_ruuvi_scan_btn_in, LV_STATE_DISABLED);
        else          lv_obj_clear_state(s_ruuvi_scan_btn_in, LV_STATE_DISABLED);
    }
    if (s_ruuvi_scan_btn_out) {
        if (wired_out) lv_obj_add_state(s_ruuvi_scan_btn_out, LV_STATE_DISABLED);
        else           lv_obj_clear_state(s_ruuvi_scan_btn_out, LV_STATE_DISABLED);
    }
}

static void ruuvi_apply_config(void)
{
    ruuvi_cfg_save(s_ruuvi_indoor_mac, s_ruuvi_outdoor_mac);
    womo_sensorboard_send_ruuvi_config(s_ruuvi_indoor_mac, s_ruuvi_outdoor_mac);
    ruuvi_refresh_labels();
    rtc_tab_set_status(womo_locale_get_string(STR_SENS_RUUVI_SAVED));
}

static void ruuvi_clear_indoor_cb(lv_event_t *e)
{
    (void)e;
    s_ruuvi_indoor_mac[0] = '\0';
    ruuvi_apply_config();
}

static void ruuvi_clear_outdoor_cb(lv_event_t *e)
{
    (void)e;
    s_ruuvi_outdoor_mac[0] = '\0';
    ruuvi_apply_config();
}

static void close_ruuvi_scan_popup(void)
{
    if (s_ruuvi_scan_popup) {
        lv_obj_del(s_ruuvi_scan_popup);
        s_ruuvi_scan_popup = NULL;
        s_ruuvi_scan_list  = NULL;
    }
}

static void ruuvi_scan_popup_close_cb(lv_event_t *e)
{
    (void)e;
    close_ruuvi_scan_popup();
}

static void ruuvi_scan_list_btn_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;

    lv_obj_t *btn = lv_event_get_target(e);
    uint32_t idx = lv_obj_get_index(btn);
    if (idx >= s_ruuvi_scan_result_count) {
        close_ruuvi_scan_popup();
        return;
    }

    const char *mac = s_ruuvi_scan_results[idx].mac;
    if (s_ruuvi_scan_target == 0) {
        strncpy(s_ruuvi_indoor_mac, mac, sizeof(s_ruuvi_indoor_mac) - 1);
        s_ruuvi_indoor_mac[sizeof(s_ruuvi_indoor_mac) - 1] = '\0';
    } else {
        strncpy(s_ruuvi_outdoor_mac, mac, sizeof(s_ruuvi_outdoor_mac) - 1);
        s_ruuvi_outdoor_mac[sizeof(s_ruuvi_outdoor_mac) - 1] = '\0';
    }

    close_ruuvi_scan_popup();
    ruuvi_apply_config();
}

static void show_ruuvi_scan_popup(void)
{
    close_ruuvi_scan_popup();
    if (s_ruuvi_scan_result_count == 0 || !s_overlay) return;

    s_ruuvi_scan_popup = lv_obj_create(s_overlay);
    lv_obj_set_size(s_ruuvi_scan_popup, 420, 320);
    lv_obj_center(s_ruuvi_scan_popup);
    lv_obj_set_style_bg_color(s_ruuvi_scan_popup, lv_color_white(), 0);
    lv_obj_set_style_radius(s_ruuvi_scan_popup, 8, 0);
    lv_obj_set_style_pad_all(s_ruuvi_scan_popup, 12, 0);
    lv_obj_set_flex_flow(s_ruuvi_scan_popup, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_shadow_width(s_ruuvi_scan_popup, 20, 0);
    lv_obj_set_style_shadow_opa(s_ruuvi_scan_popup, LV_OPA_30, 0);
    lv_obj_move_foreground(s_ruuvi_scan_popup);

    lv_obj_t *popup_hdr = lv_obj_create(s_ruuvi_scan_popup);
    lv_obj_remove_style_all(popup_hdr);
    lv_obj_set_size(popup_hdr, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(popup_hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(popup_hdr,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_bottom(popup_hdr, 8, 0);

    lv_obj_t *popup_title = lv_label_create(popup_hdr);
    lv_label_set_text(popup_title,
        s_ruuvi_scan_target == 0 ? womo_locale_get_string(STR_SENS_RUUVI_PICK_IN)
                                 : womo_locale_get_string(STR_SENS_RUUVI_PICK_OUT));
    lv_obj_set_style_text_font(popup_title, &lv_font_montserrat_16_german, 0);
    lv_obj_set_flex_grow(popup_title, 1);

    lv_obj_t *popup_close = lv_btn_create(popup_hdr);
    lv_obj_set_style_pad_all(popup_close, 6, 0);
    lv_obj_add_event_cb(popup_close, ruuvi_scan_popup_close_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *close_lbl = lv_label_create(popup_close);
    lv_label_set_text(close_lbl, LV_SYMBOL_CLOSE);

    s_ruuvi_scan_list = lv_list_create(s_ruuvi_scan_popup);
    lv_obj_set_width(s_ruuvi_scan_list, LV_PCT(100));
    lv_obj_set_flex_grow(s_ruuvi_scan_list, 1);

    for (size_t i = 0; i < s_ruuvi_scan_result_count; i++) {
        char text[160];
        snprintf(text, sizeof(text), "%.17s  %.1f\xC2\xB0" "C  %d dBm%s",
                 s_ruuvi_scan_results[i].mac, (double)s_ruuvi_scan_results[i].temp_c,
                 (int)s_ruuvi_scan_results[i].rssi,
                 s_ruuvi_scan_results[i].has_pressure ? "" : womo_locale_get_string(STR_SENS_RUUVI_NO_PRESSURE));
        lv_obj_t *btn = lv_list_add_btn(s_ruuvi_scan_list, LV_SYMBOL_BLUETOOTH, text);
        lv_obj_add_event_cb(btn, ruuvi_scan_list_btn_cb, LV_EVENT_CLICKED, NULL);
    }
}

static void ruuvi_scan_timeout_cb(lv_timer_t *t)
{
    (void)t;
    s_ruuvi_scan_timeout_timer = NULL;
    if (!s_ruuvi_scan_in_progress) return;

    if (s_ruuvi_scan_retry < RUUVI_SCAN_MAX_RETRY) {
        s_ruuvi_scan_retry++;
        char buf[48];
        snprintf(buf, sizeof(buf), womo_locale_get_string(STR_SENS_RETRY_FMT), s_ruuvi_scan_retry + 1, RUUVI_SCAN_MAX_RETRY + 1);
        rtc_tab_set_status(buf);

        s_ruuvi_scan_timeout_timer = lv_timer_create(ruuvi_scan_timeout_cb, 4000, NULL);
        if (!s_ruuvi_scan_timeout_timer) {
            s_ruuvi_scan_in_progress = false;
            rtc_tab_set_status(womo_locale_get_string(STR_SENS_TIMER_FAIL));
            return;
        }
        lv_timer_set_repeat_count(s_ruuvi_scan_timeout_timer, 1);

        esp_err_t err = womo_sensorboard_send_ruuvi_scan_request();
        if (err != ESP_OK) {
            s_ruuvi_scan_in_progress = false;
            if (s_ruuvi_scan_timeout_timer) {
                lv_timer_del(s_ruuvi_scan_timeout_timer);
                s_ruuvi_scan_timeout_timer = NULL;
            }
            rtc_tab_set_status(womo_locale_get_string(STR_SENS_SB_UNREACHABLE));
        }
        return;
    }

    s_ruuvi_scan_in_progress = false;
    rtc_tab_set_status(womo_locale_get_string(STR_SENS_SB_NO_ANSWER));
}

/* Läuft im ESP-NOW-RX- bzw. esp_timer-Task: nur ins Abholfach legen,
 * ausgewertet wird in rtc_poll_timer_cb() (LVGL-Task). */
static void ruuvi_scan_result_cb(const womo_ruuvi_scan_entry_t *entries, size_t count, void *user_data)
{
    (void)user_data;
    if (count > WOMO_RUUVI_SCAN_MAX_TAGS) count = WOMO_RUUVI_SCAN_MAX_TAGS;
    taskENTER_CRITICAL(&s_inbox_lock);
    memcpy(s_ruuvi_inbox, entries, count * sizeof(entries[0]));
    s_ruuvi_inbox_count = count;
    s_ruuvi_inbox_ready = true;
    taskEXIT_CRITICAL(&s_inbox_lock);
}

/* LVGL-Task: Ergebnis einer Ruuvi-Scan-Anfrage anzeigen */
static void ruuvi_scan_process(const womo_ruuvi_scan_entry_t *entries, size_t count)
{
    size_t stored = 0;
    for (size_t i = 0; i < count && stored < WOMO_RUUVI_SCAN_MAX_TAGS; i++) {
        s_ruuvi_scan_results[stored++] = entries[i];
    }
    s_ruuvi_scan_result_count = stored;

    if (!s_ruuvi_scan_in_progress) return;   /* verspätete Antwort nach Timeout */
    s_ruuvi_scan_in_progress = false;
    if (s_ruuvi_scan_timeout_timer) {
        lv_timer_del(s_ruuvi_scan_timeout_timer);
        s_ruuvi_scan_timeout_timer = NULL;
    }
    if (!s_overlay) return;

    if (stored == 0) {
        rtc_tab_set_status(womo_locale_get_string(STR_SENS_RUUVI_NONE));
    } else {
        char buf[48];
        if (stored == 1) snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SENS_RUUVI_FOUND_ONE));
        else             snprintf(buf, sizeof(buf), womo_locale_get_string(STR_SENS_RUUVI_FOUND_FMT), (unsigned)stored);
        rtc_tab_set_status(buf);
        show_ruuvi_scan_popup();
    }
}

static void ruuvi_scan_btn_cb(lv_event_t *e)
{
    if (s_ruuvi_scan_in_progress) {
        rtc_tab_set_status(womo_locale_get_string(STR_SENS_SCAN_BUSY));
        return;
    }

    int target = (int)(intptr_t)lv_event_get_user_data(e);

    womo_sensor_data_t sd = {0};
    bool have_sd = womo_sensorboard_get_latest_data(&sd);
    if (ruuvi_wired_active(target == 0, &sd, have_sd)) {
        rtc_tab_set_status(womo_locale_get_string(STR_SENS_WIRED_NO_SCAN));
        return;
    }

    s_ruuvi_scan_target = target;
    s_ruuvi_scan_in_progress = true;
    s_ruuvi_scan_result_count = 0;
    s_ruuvi_scan_retry = 0;
    rtc_tab_set_status(womo_locale_get_string(STR_SENS_RUUVI_SEARCHING));

    if (s_ruuvi_scan_timeout_timer) {
        lv_timer_del(s_ruuvi_scan_timeout_timer);
        s_ruuvi_scan_timeout_timer = NULL;
    }
    s_ruuvi_scan_timeout_timer = lv_timer_create(ruuvi_scan_timeout_cb, 4000, NULL);
    if (!s_ruuvi_scan_timeout_timer) {
        // Absicherung: ohne Timer bliebe s_ruuvi_scan_in_progress für immer
        // haengen (Button reagiert dann dauerhaft nicht mehr, bis das Modal
        // neu geoeffnet wird). Lieber sofort mit Fehler abbrechen.
        s_ruuvi_scan_in_progress = false;
        rtc_tab_set_status(womo_locale_get_string(STR_SENS_TIMER_FAIL));
        return;
    }
    lv_timer_set_repeat_count(s_ruuvi_scan_timeout_timer, 1);

    esp_err_t err = womo_sensorboard_send_ruuvi_scan_request();
    if (err != ESP_OK) {
        s_ruuvi_scan_in_progress = false;
        if (s_ruuvi_scan_timeout_timer) {
            lv_timer_del(s_ruuvi_scan_timeout_timer);
            s_ruuvi_scan_timeout_timer = NULL;
        }
        rtc_tab_set_status(womo_locale_get_string(STR_SENS_SB_UNREACHABLE));
    }
}

/* ── GasBee (BLE-Gaswaage): Hilfsfunktionen ─────────────────── */

/* Kabel-HX711 hat Vorrang vor den GasBees (Sensorboard meldet src "hx") –
 * Einrichten ist dann wirkungslos. */
static bool gasbee_wired_active(const womo_sensor_data_t *sd, bool have_sd)
{
    return have_sd && sd->hx711.valid && sd->hx711.is_wired;
}

static void gasbee_refresh_labels(void)
{
    womo_sensor_data_t sd = {0};
    bool have_sd = womo_sensorboard_get_latest_data(&sd);
    bool wired = gasbee_wired_active(&sd, have_sd);

    for (int i = 0; i < 2; i++) {
        if (s_gasbee_lbl[i]) {
            char buf[80];
            lv_color_t col = lv_color_hex(0x333333);
            if (wired) {
                snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_GASBEE_WIRED));
                col = lv_color_hex(0x888888);
            } else if (s_gasbee_mac[i][0] == '\0') {
                snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_GASBEE_NOT_SET));
                col = lv_color_hex(0x888888);
            } else if (have_sd && sd.hx711.is_gasbee && sd.hx711.bee[i].present) {
                const __typeof__(sd.hx711.bee[0]) *b = &sd.hx711.bee[i];
                char batt[32];
                snprintf(batt, sizeof(batt), "%s", womo_locale_get_string(STR_SENS_BATT_UNKNOWN));
                if (b->batt_valid) {
                    char pct[16];
                    snprintf(pct, sizeof(pct), womo_locale_get_string(STR_SENS_BATT_FMT), b->batt_pct);
                    snprintf(batt, sizeof(batt), "%s%s", pct,
                             b->charging ? womo_locale_get_string(STR_SENS_BATT_CHARGING) : "");
                }
                snprintf(buf, sizeof(buf), womo_locale_get_string(STR_GASBEE_STATUS_FMT), batt,
                         b->calibrated ? "" : womo_locale_get_string(STR_GASBEE_NOT_CAL),
                         b->config_mode ? womo_locale_get_string(STR_GASBEE_USB) : "");
                col = (!b->calibrated || (b->batt_valid && b->batt_pct < THRESH_GASBEE_BATT_LOW_PCT && !b->charging))
                      ? lv_color_hex(0xC62828) : lv_color_hex(0x2E7D32);
            } else {
                snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_GASBEE_NO_DATA));
            }
            lv_obj_set_style_text_color(s_gasbee_lbl[i], col, 0);
            lv_label_set_text(s_gasbee_lbl[i], buf);
        }
        if (s_gasbee_scan_btn[i]) {
            if (wired) lv_obj_add_state(s_gasbee_scan_btn[i], LV_STATE_DISABLED);
            else       lv_obj_clear_state(s_gasbee_scan_btn[i], LV_STATE_DISABLED);
        }
    }
}

static void gasbee_apply_config(void)
{
    gasbee_cfg_save(s_gasbee_mac[0], s_gasbee_mac[1]);
    womo_sensorboard_send_gasbee_config(s_gasbee_mac[0], s_gasbee_mac[1]);
    gasbee_refresh_labels();
}

static void gasbee_clear_cb(lv_event_t *e)
{
    int slot = (int)(intptr_t)lv_event_get_user_data(e);
    s_gasbee_mac[slot][0] = '\0';
    gasbee_apply_config();
    rtc_tab_set_status(womo_locale_get_string(STR_GASBEE_REMOVED));
}

/* ── TankBee: Status und Zuordnung ──────────────────────────── */

static void tankbee_refresh_labels(void)
{
    womo_sensor_data_t sd = {0};
    bool have_sd = womo_sensorboard_get_latest_data(&sd);
    /* Topic bleibt ohne Zuordnung aus → alte Werte nicht stehen lassen */
    bool topic_ok = have_sd && sd.tankbee_topic_rx_us > 0 &&
                    (esp_timer_get_time() - sd.tankbee_topic_rx_us) < 3LL * WOMO_TOPIC_TANK_ECO_INTERVAL_MS * 1000;

    for (int i = 0; i < WOMO_TANKBEE_COUNT; i++) {
        if (!s_tankbee_lbl[i]) continue;
        const __typeof__(sd.tankbee[0]) *b = &sd.tankbee[i];
        char buf[96];
        lv_color_t col = lv_color_hex(0x333333);
        if (s_tankbee_mac[i][0] == '\0') {
            snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_GASBEE_NOT_SET));
            col = lv_color_hex(0x888888);
        } else if (!topic_ok || !b->present) {
            snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_TANKBEE_NO_DATA));
        } else {
            char level[24], batt[40];
            if (!b->sensor_ok)       snprintf(level, sizeof(level), "%s", womo_locale_get_string(STR_TANKBEE_NO_SENSOR));
            else if (b->level_valid) snprintf(level, sizeof(level), "%.0f %%", (double)b->level_pct);
            else                     snprintf(level, sizeof(level), "%s", womo_locale_get_string(STR_TANKBEE_NO_LEVEL));
            if (b->batt_valid) {
                snprintf(batt, sizeof(batt), womo_locale_get_string(STR_SENS_BATT_FMT), b->batt_pct);
            } else {
                snprintf(batt, sizeof(batt), "%s", womo_locale_get_string(STR_SENS_BATT_UNKNOWN));
            }
            snprintf(buf, sizeof(buf), "%s  %s%s%s%s", level, batt,
                     b->charging    ? womo_locale_get_string(STR_SENS_BATT_CHARGING) : "",
                     b->calibrated  ? "" : womo_locale_get_string(STR_GASBEE_NOT_CAL),
                     b->config_mode ? womo_locale_get_string(STR_GASBEE_USB) : "");
            bool batt_low = b->batt_valid && b->batt_pct < THRESH_GASBEE_BATT_LOW_PCT && !b->charging;
            col = (!b->level_valid || batt_low) ? lv_color_hex(0xC62828) : lv_color_hex(0x2E7D32);
        }
        lv_obj_set_style_text_color(s_tankbee_lbl[i], col, 0);
        lv_label_set_text(s_tankbee_lbl[i], buf);
    }
}

static void tankbee_apply_config(void)
{
    esp_err_t err = tankbee_cfg_save();
    if (err != ESP_OK) ESP_LOGE(TAG, "TankBee-Zuordnung speichern fehlgeschlagen: %s", esp_err_to_name(err));
    womo_sensorboard_send_tankbee_config(s_tankbee_mac[WOMO_TANKBEE_FRESH], s_tankbee_mac[WOMO_TANKBEE_GREY],
                                         s_tankbee_mac[WOMO_TANKBEE_BLACK]);
    tankbee_refresh_labels();
}

static void tankbee_clear_cb(lv_event_t *e)
{
    int tank = (int)(intptr_t)lv_event_get_user_data(e);
    s_tankbee_mac[tank][0] = '\0';
    tankbee_apply_config();
    rtc_tab_set_status(womo_locale_get_string(STR_TANKBEE_REMOVED));
}

/* ── Einrichten-Assistent (GasBee und TankBee) ───────────────────────────────
 *
 * Der Nutzer tippt bei Flasche A/B auf "Einrichten" und steckt die Gaswaage an USB.
 * Nur eine Gaswaage an USB sendet mit Flag "Konfigurationsmodus" (Bit 3) – das
 * Sensorboard meldet auf gasbee_scan_request mit cfg_only nur diese. Dadurch ist
 * keine MAC-Auswahl nötig, auch nicht mit fremden Gaswaagen in Reichweite.
 * Danach optional Kalibrierung (Nullpunkt + Referenzgewicht) per Sensorboard/GATT.
 * TankBee läuft genauso (tankbee_scan_request), bisher ohne Kalibrierung am Display.
 */

#define GBW_SEARCH_TIMEOUT_MS  60000   /* so lange auf eine Gaswaage an USB warten */
#define GBW_POLL_MS             2000   /* Abfrageintervall Scan (cfg_only) */
#define GBW_STEP_TIMEOUT_MS    25000   /* Antwort auf einen Kalibrierschritt */
#define GBW_VERIFY_TIMEOUT_MS  20000   /* Messung nach Kalibrierung abwarten */
#define GBW_REF_MIN_G            500
#define GBW_REF_MAX_G         200000
#define GBW_TOL_REL           0.01f    /* Kalibrierung gilt als gelungen bei ±1 % … */
#define GBW_TOL_ABS_KG        0.05f    /* … mindestens aber ±50 g */


static void gbw_render(void);

static bool gbw_is_tank(void) { return s_gbw_slot >= GBW_SLOT_TANK; }

static void gbw_set_state(gbw_state_t st)
{
    s_gbw_state = st;
    s_gbw_t0 = lv_tick_get();
    s_gbw_last_poll = 0;
    gbw_render();
}

/* Asynchron löschen: wird auch aus dem Klick-Callback eines Popup-Buttons aufgerufen */
static void gbw_close_popup(void)
{
    if (s_gbw_kb) {
        lv_keyboard_set_textarea(s_gbw_kb, NULL);
        lv_obj_del_async(s_gbw_kb);
        s_gbw_kb = NULL;
    }
    if (s_gbw_popup) {
        lv_obj_del_async(s_gbw_popup);
        s_gbw_popup = NULL;
    }
    s_gbw_text = NULL;
    s_gbw_ta   = NULL;
}

/* Assistent beenden; eine laufende Kalibrier-Sitzung wird beim Sensorboard geschlossen */
static void gbw_finish(void)
{
    if (s_gbw_session) {
        womo_sensorboard_send_gasbee_cal_session(s_gbw_slot, false);
        s_gbw_session = false;
    }
    gbw_close_popup();
    s_gbw_state = GBW_OFF;
    gasbee_refresh_labels();
    tankbee_refresh_labels();
}

static const char *gbw_err_text(int err)
{
    switch (err) {
        case 0x03: case -2:
            return womo_locale_get_string(STR_GBW_ERR_NOT_CFG);
        case 0x13:
            return womo_locale_get_string(STR_GBW_ERR_REJECTED);
        case -1:
            return womo_locale_get_string(STR_GBW_ERR_BUSY);
        case -3: case -5: case -6:
            return womo_locale_get_string(STR_GBW_ERR_NO_CONN);
        default:
            return womo_locale_get_string(STR_GBW_ERR_FAILED);
    }
}

static void gbw_start_cal(void)
{
    if (!s_gbw_session) {
        womo_sensorboard_send_gasbee_cal_session(s_gbw_slot, true);
        s_gbw_session = true;
    }
    gbw_set_state(GBW_ZERO);
}

static void gbw_send_zero(void)
{
    s_gbw_retry_state = GBW_ZERO;
    if (womo_sensorboard_send_gasbee_cal(s_gbw_cand.mac, true, 0) != ESP_OK) {
        snprintf(s_gbw_msg, sizeof(s_gbw_msg), "%s", womo_locale_get_string(STR_SENS_SB_UNREACHABLE));
        gbw_set_state(GBW_ERROR);
        return;
    }
    gbw_set_state(GBW_ZERO_BUSY);
}

static void gbw_send_ref(void)
{
    const char *txt = s_gbw_ta ? lv_textarea_get_text(s_gbw_ta) : "";
    long g = strtol(txt ? txt : "", NULL, 10);
    if (g < GBW_REF_MIN_G || g > GBW_REF_MAX_G) {
        if (s_gbw_text) {
            lv_label_set_text_fmt(s_gbw_text, womo_locale_get_string(STR_GBW_REF_RANGE_FMT),
                                  GBW_REF_MIN_G, GBW_REF_MAX_G);
        }
        return;
    }
    s_gbw_ref_g = (uint32_t)g;
    s_gbw_seq_ref = s_gbw_cand.seq;
    s_gbw_retry_state = GBW_REF;
    if (womo_sensorboard_send_gasbee_cal(s_gbw_cand.mac, false, s_gbw_ref_g) != ESP_OK) {
        snprintf(s_gbw_msg, sizeof(s_gbw_msg), "%s", womo_locale_get_string(STR_SENS_SB_UNREACHABLE));
        gbw_set_state(GBW_ERROR);
        return;
    }
    gbw_set_state(GBW_REF_BUSY);
}

/* Gefundene Gaswaage der Flasche zuordnen (von der anderen Flasche ggf. entfernen) */
static void gbw_assign(void)
{
    if (gbw_is_tank()) {
        for (int i = 0; i < WOMO_TANKBEE_COUNT; i++) {
            if (strcmp(s_tankbee_mac[i], s_gbw_cand.mac) == 0) s_tankbee_mac[i][0] = '\0';
        }
        snprintf(s_tankbee_mac[s_gbw_slot - GBW_SLOT_TANK], sizeof(s_tankbee_mac[0]), "%s", s_gbw_cand.mac);
        tankbee_apply_config();
        return;
    }
    int other = 1 - s_gbw_slot;
    if (strcmp(s_gasbee_mac[other], s_gbw_cand.mac) == 0) s_gasbee_mac[other][0] = '\0';
    snprintf(s_gasbee_mac[s_gbw_slot], sizeof(s_gasbee_mac[0]), "%s", s_gbw_cand.mac);
    gasbee_apply_config();
}

/* Button 1 (rechts, Hauptaktion) bzw. 2 (links, Abbrechen/Später) */
static void gbw_btn_cb(lv_event_t *e)
{
    int btn = (int)(intptr_t)lv_event_get_user_data(e);
    switch (s_gbw_state) {
        case GBW_SEARCH:
        case GBW_ZERO_BUSY:
        case GBW_REF_BUSY:
        case GBW_VERIFY:
            gbw_finish();                         /* einziger Button: Abbrechen */
            break;
        case GBW_NOT_FOUND:
            if (btn == 1) gbw_set_state(GBW_SEARCH);
            else          gbw_finish();
            break;
        case GBW_FOUND:
            if (btn == 1 && gbw_is_tank()) {
                gbw_assign();
                gbw_set_state(GBW_DONE);
            } else if (btn == 1) {
                if (strcmp(s_gasbee_mac[s_gbw_slot], s_gbw_cand.mac) == 0) {
                    gbw_start_cal();              /* schon zugeordnet → Kalibrieren */
                } else {
                    gbw_assign();
                    gbw_set_state(GBW_CAL_ASK);
                }
            } else {
                gbw_finish();
            }
            break;
        case GBW_CAL_ASK:
            if (btn == 1) gbw_start_cal();
            else          gbw_set_state(GBW_DONE);
            break;
        case GBW_ZERO:
            if (btn == 1) gbw_send_zero();
            else          gbw_finish();
            break;
        case GBW_REF:
            if (btn == 1) gbw_send_ref();
            else          gbw_finish();
            break;
        case GBW_ERROR:
            if (btn == 1) gbw_set_state(s_gbw_retry_state);
            else          gbw_finish();
            break;
        case GBW_DONE:
        default:
            gbw_finish();
            break;
    }
}

static void gbw_kb_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_READY && s_gbw_state == GBW_REF) gbw_send_ref();
}

static lv_obj_t *gbw_add_btn(lv_obj_t *row, const char *text, int id, bool primary)
{
    lv_obj_t *b = lv_btn_create(row);
    lv_obj_set_size(b, 150, 40);
    lv_obj_set_style_radius(b, 6, 0);
    lv_obj_set_style_bg_color(b, primary ? lv_color_hex(0x1565C0) : lv_color_hex(0x757575), 0);
    lv_obj_add_event_cb(b, gbw_btn_cb, LV_EVENT_CLICKED, (void *)(intptr_t)id);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_14_german, 0);
    lv_obj_center(l);
    return b;
}

/* Text und Buttons der TankBee-Zustände. b1 = Hauptaktion (rechts), b2 = links */
static void gbw_tank_content(char *text, size_t text_sz, const char **b1, const char **b2)
{
    const int tank = s_gbw_slot - GBW_SLOT_TANK;
    const char *name = womo_locale_get_string(s_tankbee_name[tank]);

    switch (s_gbw_state) {
        case GBW_SEARCH:
            snprintf(text, text_sz, "%s", womo_locale_get_string(STR_TBW_SEARCH));
            *b2 = womo_locale_get_string(STR_GBW_BTN_CANCEL);
            break;
        case GBW_NOT_FOUND:
            snprintf(text, text_sz, "%s", womo_locale_get_string(STR_TBW_NOT_FOUND));
            *b1 = womo_locale_get_string(STR_GBW_BTN_AGAIN);
            *b2 = womo_locale_get_string(STR_GBW_BTN_CLOSE);
            break;
        case GBW_FOUND: {
            char batt[24] = "", level[24] = "";
            if (s_gbw_cand.batt_valid) snprintf(batt, sizeof(batt), womo_locale_get_string(STR_SENS_BATT_FMT), s_gbw_cand.batt_pct);
            if (s_gbw_cand.level_valid) snprintf(level, sizeof(level), "   %.0f %%", (double)s_gbw_cand.level_pct);
            int owner = -1;
            for (int i = 0; i < WOMO_TANKBEE_COUNT; i++) {
                if (strcmp(s_tankbee_mac[i], s_gbw_cand.mac) == 0) owner = i;
            }
            if (owner == tank) {
                snprintf(text, text_sz, womo_locale_get_string(STR_TBW_FOUND_SAME_FMT), batt, level, name);
                *b2 = womo_locale_get_string(STR_GBW_BTN_CLOSE);
                break;
            }
            if (owner >= 0) {
                snprintf(text, text_sz, womo_locale_get_string(STR_TBW_FOUND_MOVE_FMT), batt, level,
                         womo_locale_get_string(s_tankbee_name[owner]), name);
            } else {
                snprintf(text, text_sz, womo_locale_get_string(STR_TBW_FOUND_NEW_FMT), batt, level, name);
            }
            *b1 = womo_locale_get_string(STR_GBW_BTN_APPLY);
            *b2 = womo_locale_get_string(STR_GBW_BTN_CANCEL);
            break;
        }
        case GBW_DONE:
        default:
            snprintf(text, text_sz, womo_locale_get_string(STR_TBW_DONE_FMT),
                     s_gbw_cand.calibrated ? "" : womo_locale_get_string(STR_TBW_CAL_HINT));
            *b1 = womo_locale_get_string(STR_GBW_BTN_OK);
            break;
    }
}

/* Popup für den aktuellen Zustand neu aufbauen */
static void gbw_render(void)
{
    gbw_close_popup();
    if (s_gbw_state == GBW_OFF || !s_overlay) return;

    char text[320] = "";
    const char *b1 = NULL;   /* Hauptaktion (rechts) */
    const char *b2 = NULL;   /* Abbrechen / Später (links) */
    bool input = false;
    const char bottle = (char)('A' + s_gbw_slot);

    if (gbw_is_tank()) gbw_tank_content(text, sizeof(text), &b1, &b2);
    else switch (s_gbw_state) {
        case GBW_SEARCH:
            snprintf(text, sizeof(text), womo_locale_get_string(STR_GBW_SEARCH_FMT),
                     womo_locale_get_string(STR_GBW_COLD_HINT));
            b2 = womo_locale_get_string(STR_GBW_BTN_CANCEL);
            break;
        case GBW_NOT_FOUND:
            snprintf(text, sizeof(text), "%s", womo_locale_get_string(STR_GBW_NOT_FOUND));
            b1 = womo_locale_get_string(STR_GBW_BTN_AGAIN); b2 = womo_locale_get_string(STR_GBW_BTN_CLOSE);
            break;
        case GBW_FOUND: {
            char batt[24] = "";
            char weight[24] = "";
            if (s_gbw_cand.batt_valid) snprintf(batt, sizeof(batt), womo_locale_get_string(STR_SENS_BATT_FMT), s_gbw_cand.batt_pct);
            if (s_gbw_cand.weight_valid) snprintf(weight, sizeof(weight), "   %.1f kg", (double)s_gbw_cand.weight_kg);
            int other = 1 - s_gbw_slot;
            if (strcmp(s_gasbee_mac[s_gbw_slot], s_gbw_cand.mac) == 0) {
                snprintf(text, sizeof(text), womo_locale_get_string(STR_GBW_FOUND_SAME_FMT), batt, weight, bottle);
                b1 = womo_locale_get_string(STR_GBW_BTN_CALIBRATE); b2 = womo_locale_get_string(STR_GBW_BTN_DONE);
            } else if (strcmp(s_gasbee_mac[other], s_gbw_cand.mac) == 0) {
                snprintf(text, sizeof(text), womo_locale_get_string(STR_GBW_FOUND_MOVE_FMT),
                         batt, weight, (char)('A' + other), bottle);
                b1 = womo_locale_get_string(STR_GBW_BTN_APPLY); b2 = womo_locale_get_string(STR_GBW_BTN_CANCEL);
            } else {
                snprintf(text, sizeof(text), womo_locale_get_string(STR_GBW_FOUND_NEW_FMT), batt, weight, bottle);
                b1 = womo_locale_get_string(STR_GBW_BTN_APPLY); b2 = womo_locale_get_string(STR_GBW_BTN_CANCEL);
            }
            break;
        }
        case GBW_CAL_ASK:
            if (s_gbw_cand.calibrated) {
                snprintf(text, sizeof(text), womo_locale_get_string(STR_GBW_CAL_ASK_DONE_FMT), bottle);
                b1 = womo_locale_get_string(STR_GBW_BTN_CALIBRATE); b2 = womo_locale_get_string(STR_GBW_BTN_DONE);
            } else {
                snprintf(text, sizeof(text), womo_locale_get_string(STR_GBW_CAL_ASK_NEW_FMT), bottle);
                b1 = womo_locale_get_string(STR_GBW_BTN_CALIBRATE); b2 = womo_locale_get_string(STR_GBW_BTN_LATER);
            }
            break;
        case GBW_ZERO:
            snprintf(text, sizeof(text), "%s", womo_locale_get_string(STR_GBW_ZERO));
            b1 = womo_locale_get_string(STR_GBW_BTN_NEXT); b2 = womo_locale_get_string(STR_GBW_BTN_CANCEL);
            break;
        case GBW_ZERO_BUSY:
            snprintf(text, sizeof(text), "%s", womo_locale_get_string(STR_GBW_ZERO_BUSY));
            b2 = womo_locale_get_string(STR_GBW_BTN_CANCEL);
            break;
        case GBW_REF:
            snprintf(text, sizeof(text), "%s", womo_locale_get_string(STR_GBW_REF));
            b1 = womo_locale_get_string(STR_GBW_BTN_NEXT); b2 = womo_locale_get_string(STR_GBW_BTN_CANCEL);
            input = true;
            break;
        case GBW_REF_BUSY:
            snprintf(text, sizeof(text), "%s", womo_locale_get_string(STR_GBW_REF_BUSY));
            b2 = womo_locale_get_string(STR_GBW_BTN_CANCEL);
            break;
        case GBW_VERIFY:
            snprintf(text, sizeof(text), "%s", womo_locale_get_string(STR_GBW_VERIFY));
            b2 = womo_locale_get_string(STR_GBW_BTN_CANCEL);
            break;
        case GBW_ERROR:
            snprintf(text, sizeof(text), "%s", s_gbw_msg);
            b1 = womo_locale_get_string(STR_GBW_BTN_REPEAT); b2 = womo_locale_get_string(STR_GBW_BTN_CANCEL);
            break;
        case GBW_DONE:
            snprintf(text, sizeof(text), womo_locale_get_string(STR_GBW_DONE_FMT),
                     s_gbw_msg, s_gbw_msg[0] ? "\n\n" : "");
            b1 = womo_locale_get_string(STR_GBW_BTN_OK);
            break;
        default:
            break;
    }

    s_gbw_popup = lv_obj_create(s_overlay);
    lv_obj_set_size(s_gbw_popup, 480, input ? 230 : 260);
    if (input) lv_obj_align(s_gbw_popup, LV_ALIGN_TOP_MID, 0, 10);
    else       lv_obj_center(s_gbw_popup);
    lv_obj_set_style_bg_color(s_gbw_popup, lv_color_white(), 0);
    lv_obj_set_style_radius(s_gbw_popup, 8, 0);
    lv_obj_set_style_pad_all(s_gbw_popup, 14, 0);
    lv_obj_set_style_shadow_width(s_gbw_popup, 20, 0);
    lv_obj_set_style_shadow_opa(s_gbw_popup, LV_OPA_30, 0);
    lv_obj_set_flex_flow(s_gbw_popup, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(s_gbw_popup, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_move_foreground(s_gbw_popup);

    lv_obj_t *title = lv_label_create(s_gbw_popup);
    if (gbw_is_tank()) {
        lv_label_set_text_fmt(title, womo_locale_get_string(STR_TBW_TITLE_FMT),
                              womo_locale_get_string(s_tankbee_name[s_gbw_slot - GBW_SLOT_TANK]));
    } else {
        lv_label_set_text_fmt(title, womo_locale_get_string(STR_GBW_TITLE_FMT), bottle);
    }
    lv_obj_set_style_text_font(title, &lv_font_montserrat_16_german, 0);

    s_gbw_text = lv_label_create(s_gbw_popup);
    lv_label_set_text(s_gbw_text, text);
    lv_obj_set_width(s_gbw_text, LV_PCT(100));
    lv_obj_set_style_text_font(s_gbw_text, &lv_font_montserrat_14_german, 0);
    lv_obj_set_flex_grow(s_gbw_text, 1);

    if (input) {
        s_gbw_ta = lv_textarea_create(s_gbw_popup);
        lv_textarea_set_one_line(s_gbw_ta, true);
        lv_textarea_set_accepted_chars(s_gbw_ta, "0123456789");
        lv_textarea_set_max_length(s_gbw_ta, 6);
        lv_textarea_set_placeholder_text(s_gbw_ta, womo_locale_get_string(STR_GBW_REF_PLACEHOLDER));
        lv_obj_set_width(s_gbw_ta, 220);
        if (s_gbw_ref_g) {
            char g[12];
            snprintf(g, sizeof(g), "%lu", (unsigned long)s_gbw_ref_g);
            lv_textarea_set_text(s_gbw_ta, g);
        }

        s_gbw_kb = lv_keyboard_create(s_overlay);
        lv_keyboard_set_mode(s_gbw_kb, LV_KEYBOARD_MODE_NUMBER);
        lv_obj_set_size(s_gbw_kb, LV_PCT(70), 180);
        lv_obj_align(s_gbw_kb, LV_ALIGN_BOTTOM_MID, 0, -10);
        lv_keyboard_set_textarea(s_gbw_kb, s_gbw_ta);
        lv_obj_add_event_cb(s_gbw_kb, gbw_kb_cb, LV_EVENT_READY, NULL);
    }

    lv_obj_t *row = lv_obj_create(s_gbw_popup);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (b2) gbw_add_btn(row, b2, 2, false);
    else    { lv_obj_t *sp = lv_obj_create(row); lv_obj_remove_style_all(sp); lv_obj_set_size(sp, 1, 1); }
    if (b1) gbw_add_btn(row, b1, 1, true);
}

/* LVGL-Task: Scan-Ergebnis (cfg_only) für den Assistenten auswerten */
static void gbw_on_scan(const womo_gasbee_scan_entry_t *entries, size_t count)
{
    if (s_gbw_state == GBW_SEARCH) {
        size_t usb = 0;
        const womo_gasbee_scan_entry_t *hit = NULL;
        for (size_t i = 0; i < count; i++) {
            if (entries[i].is_tank != gbw_is_tank()) continue;
            if (entries[i].config_mode) { usb++; hit = &entries[i]; }
        }
        if (usb == 1) {
            s_gbw_cand = *hit;
            gbw_set_state(GBW_FOUND);
        } else if (usb > 1 && s_gbw_text) {
            lv_label_set_text(s_gbw_text, womo_locale_get_string(gbw_is_tank() ? STR_TBW_MULTI_USB : STR_GBW_MULTI_USB));
        }
    } else if (s_gbw_state == GBW_ZERO || s_gbw_state == GBW_REF) {
        /* Werte der Gaswaage aktuell halten (bee_seq als Bezug für die Prüfung) */
        for (size_t i = 0; i < count; i++) {
            if (strcmp(entries[i].mac, s_gbw_cand.mac) == 0) { s_gbw_cand = entries[i]; break; }
        }
    } else if (s_gbw_state == GBW_VERIFY) {
        for (size_t i = 0; i < count; i++) {
            if (strcmp(entries[i].mac, s_gbw_cand.mac) != 0) continue;
            s_gbw_cand = entries[i];
            /* Mindestens 2 Messzyklen nach dem letzten bekannten Stand: eine Messung
             * zwischen letzter Abfrage und Write könnte sonst noch unkalibriert sein */
            uint8_t seq_diff = (uint8_t)(entries[i].seq - s_gbw_seq_ref);
            if (!entries[i].calibrated || seq_diff < 2 || !entries[i].weight_valid) break;
            float want = (float)s_gbw_ref_g / 1000.0f;
            float got  = entries[i].weight_kg;
            float tol  = want * GBW_TOL_REL;
            if (tol < GBW_TOL_ABS_KG) tol = GBW_TOL_ABS_KG;
            if (fabsf(got - want) <= tol) {
                snprintf(s_gbw_msg, sizeof(s_gbw_msg), womo_locale_get_string(STR_GBW_CAL_OK_FMT),
                         (double)got, (double)want);
                if (s_gbw_session) {
                    womo_sensorboard_send_gasbee_cal_session(s_gbw_slot, false);
                    s_gbw_session = false;
                }
                gbw_set_state(GBW_DONE);
            } else {
                snprintf(s_gbw_msg, sizeof(s_gbw_msg), womo_locale_get_string(STR_GBW_CAL_MISMATCH_FMT),
                         (double)got, (double)want);
                s_gbw_retry_state = GBW_ZERO;
                gbw_set_state(GBW_ERROR);
            }
            break;
        }
    }
}

/* LVGL-Task: Ergebnis eines Kalibrierschritts */
static void gbw_on_cal_result(bool zero_step, bool ok, int err)
{
    if (zero_step && s_gbw_state == GBW_ZERO_BUSY) {
        if (ok) {
            gbw_set_state(GBW_REF);
        } else {
            snprintf(s_gbw_msg, sizeof(s_gbw_msg), womo_locale_get_string(STR_GBW_ZERO_FAIL_FMT), gbw_err_text(err));
            gbw_set_state(GBW_ERROR);
        }
    } else if (!zero_step && s_gbw_state == GBW_REF_BUSY) {
        if (ok) {
            gbw_set_state(GBW_VERIFY);
        } else {
            snprintf(s_gbw_msg, sizeof(s_gbw_msg), womo_locale_get_string(STR_GBW_REF_FAIL_FMT), gbw_err_text(err));
            gbw_set_state(GBW_ERROR);
        }
    }
}

/* LVGL-Task, alle 100 ms: Abholfach leeren, Zeitabläufe des Assistenten */
static void gbw_tick(void)
{
    uint32_t in_state = lv_tick_elaps(s_gbw_t0);
    bool polling = (s_gbw_state == GBW_SEARCH || s_gbw_state == GBW_ZERO ||
                    s_gbw_state == GBW_REF || s_gbw_state == GBW_VERIFY);

    if (polling && (s_gbw_last_poll == 0 || lv_tick_elaps(s_gbw_last_poll) >= GBW_POLL_MS)) {
        s_gbw_last_poll = lv_tick_get();
        if (s_gbw_last_poll == 0) s_gbw_last_poll = 1;
        if (gbw_is_tank()) womo_sensorboard_send_tankbee_setup_scan();
        else               womo_sensorboard_send_gasbee_setup_scan();
    }

    switch (s_gbw_state) {
        case GBW_SEARCH:
            if (in_state > GBW_SEARCH_TIMEOUT_MS) gbw_set_state(GBW_NOT_FOUND);
            break;
        case GBW_ZERO_BUSY:
        case GBW_REF_BUSY:
            if (in_state > GBW_STEP_TIMEOUT_MS) {
                snprintf(s_gbw_msg, sizeof(s_gbw_msg), "%s", womo_locale_get_string(STR_SENS_SB_NO_ANSWER));
                gbw_set_state(GBW_ERROR);
            }
            break;
        case GBW_VERIFY:
            if (in_state > GBW_VERIFY_TIMEOUT_MS) {
                snprintf(s_gbw_msg, sizeof(s_gbw_msg), "%s", womo_locale_get_string(STR_GBW_NOT_CONFIRMED));
                s_gbw_retry_state = GBW_ZERO;
                gbw_set_state(GBW_ERROR);
            }
            break;
        default:
            break;
    }
}

/* Läuft im ESP-NOW-RX- bzw. esp_timer-Task: nur ins Abholfach legen */
static void gasbee_scan_result_cb(const womo_gasbee_scan_entry_t *entries, size_t count, void *user_data)
{
    (void)user_data;
    if (count > WOMO_GASBEE_SCAN_MAX_TAGS) count = WOMO_GASBEE_SCAN_MAX_TAGS;
    taskENTER_CRITICAL(&s_inbox_lock);
    memcpy(s_gasbee_inbox, entries, count * sizeof(entries[0]));
    s_gasbee_inbox_count = count;
    s_gasbee_inbox_ready = true;
    taskEXIT_CRITICAL(&s_inbox_lock);
}

static void gasbee_cal_result_cb(bool zero_step, bool ok, int err, const char *msg, void *user_data)
{
    (void)msg; (void)user_data;
    taskENTER_CRITICAL(&s_inbox_lock);
    s_gbcal_inbox_zero  = zero_step;
    s_gbcal_inbox_ok    = ok;
    s_gbcal_inbox_err   = err;
    s_gbcal_inbox_ready = true;
    taskEXIT_CRITICAL(&s_inbox_lock);
}

/* LVGL-Timer (100 ms) des Tabs "RTC / Temp / Gas": Ergebnisse abholen, Assistent takten */
static void rtc_poll_timer_cb(lv_timer_t *t)
{
    (void)t;
    static womo_ruuvi_scan_entry_t  ruuvi[WOMO_RUUVI_SCAN_MAX_TAGS];
    static womo_gasbee_scan_entry_t bees[WOMO_GASBEE_SCAN_MAX_TAGS];
    static uint32_t last_label_refresh = 0;
    size_t n_ruuvi = 0, n_bees = 0;
    bool have_ruuvi, have_bees, have_cal, cal_zero = false, cal_ok = false;
    int cal_err = 0;

    taskENTER_CRITICAL(&s_inbox_lock);
    have_ruuvi = s_ruuvi_inbox_ready;
    if (have_ruuvi) {
        n_ruuvi = s_ruuvi_inbox_count;
        memcpy(ruuvi, s_ruuvi_inbox, n_ruuvi * sizeof(ruuvi[0]));
        s_ruuvi_inbox_ready = false;
    }
    have_bees = s_gasbee_inbox_ready;
    if (have_bees) {
        n_bees = s_gasbee_inbox_count;
        memcpy(bees, s_gasbee_inbox, n_bees * sizeof(bees[0]));
        s_gasbee_inbox_ready = false;
    }
    have_cal = s_gbcal_inbox_ready;
    if (have_cal) {
        cal_zero = s_gbcal_inbox_zero;
        cal_ok   = s_gbcal_inbox_ok;
        cal_err  = s_gbcal_inbox_err;
        s_gbcal_inbox_ready = false;
    }
    taskEXIT_CRITICAL(&s_inbox_lock);

    if (have_ruuvi) ruuvi_scan_process(ruuvi, n_ruuvi);
    if (have_bees)  gbw_on_scan(bees, n_bees);
    if (have_cal)   gbw_on_cal_result(cal_zero, cal_ok, cal_err);
    if (s_gbw_state != GBW_OFF) gbw_tick();

    ap_pwchk_tick();

    static uint32_t last_sw_refresh = 0;
    if (lv_tick_elaps(last_sw_refresh) >= 500) {
        last_sw_refresh = lv_tick_get();
        sw_refresh();
    }

    if (lv_tick_elaps(last_label_refresh) >= 2000) {
        last_label_refresh = lv_tick_get();
        gasbee_refresh_labels();
        tankbee_refresh_labels();
        ap_update_sb_label();
        pair_status_refresh();
    }
}

static void gbw_open(int slot)
{
    if (s_gbw_state != GBW_OFF) return;
    s_gbw_slot = slot;
    memset(&s_gbw_cand, 0, sizeof(s_gbw_cand));
    s_gbw_ref_g = 0;
    s_gbw_msg[0] = '\0';
    rtc_tab_set_status("");
    gbw_set_state(GBW_SEARCH);
}

static void tankbee_scan_btn_cb(lv_event_t *e)
{
    gbw_open(GBW_SLOT_TANK + (int)(intptr_t)lv_event_get_user_data(e));
}

static void gasbee_scan_btn_cb(lv_event_t *e)
{
    womo_sensor_data_t sd = {0};
    bool have_sd = womo_sensorboard_get_latest_data(&sd);
    if (gasbee_wired_active(&sd, have_sd)) {
        rtc_tab_set_status(womo_locale_get_string(STR_GASBEE_WIRED_NO_SETUP));
        return;
    }
    gbw_open((int)(intptr_t)lv_event_get_user_data(e));
}

/* Eine Konfigurationszeile: Label, MAC/Status, Aktions-Button (btn_text), Löschen-Button */
static lv_obj_t *make_cfg_row(lv_obj_t *tab, int y, womo_string_id_t name, lv_obj_t **name_out,
                              lv_obj_t **val_lbl, womo_string_id_t btn_text, int btn_w,
                              lv_event_cb_t scan_cb, lv_event_cb_t clear_cb, void *user_data)
{
    lv_obj_t *name_lbl = lv_label_create(tab);
    lv_label_set_text(name_lbl, womo_locale_get_string(name));
    lv_obj_set_style_text_font(name_lbl, &lv_font_montserrat_12_german, 0);
    if (name_out) *name_out = name_lbl;
    lv_obj_set_style_text_color(name_lbl, lv_color_hex(0x333333), 0);
    lv_obj_set_pos(name_lbl, 0, y);

    *val_lbl = lv_label_create(tab);
    lv_obj_set_style_text_font(*val_lbl, &lv_font_montserrat_12_german, 0);
    lv_obj_set_pos(*val_lbl, 64, y);
    lv_obj_set_width(*val_lbl, 330);

    lv_obj_t *scan_btn = lv_btn_create(tab);
    lv_obj_set_size(scan_btn, btn_w, 26);
    lv_obj_set_pos(scan_btn, 460 - btn_w, y - 6);
    lv_obj_set_style_bg_color(scan_btn, lv_color_hex(0x1565C0), 0);
    lv_obj_set_style_radius(scan_btn, 6, 0);
    lv_obj_set_style_border_width(scan_btn, 0, 0);
    lv_obj_add_event_cb(scan_btn, scan_cb, LV_EVENT_CLICKED, user_data);
    lv_obj_t *scan_lbl = lv_label_create(scan_btn);
    lv_label_set_text(scan_lbl, womo_locale_get_string(btn_text));
    lv_obj_set_style_text_font(scan_lbl, &lv_font_montserrat_12_german, 0);
    lv_obj_center(scan_lbl);

    lv_obj_t *clear_btn = lv_btn_create(tab);
    lv_obj_set_size(clear_btn, 28, 26);
    lv_obj_set_pos(clear_btn, 468, y - 6);
    lv_obj_set_style_bg_color(clear_btn, lv_color_hex(0x757575), 0);
    lv_obj_set_style_radius(clear_btn, 6, 0);
    lv_obj_set_style_border_width(clear_btn, 0, 0);
    lv_obj_add_event_cb(clear_btn, clear_cb, LV_EVENT_CLICKED, user_data);
    lv_obj_t *clear_lbl = lv_label_create(clear_btn);
    lv_label_set_text(clear_lbl, LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_font(clear_lbl, &lv_font_montserrat_12, 0);
    lv_obj_center(clear_lbl);

    return scan_btn;
}

/* Zeit-/RTC-Info im System-Tab (Text beim Öffnen und bei Sprachwechsel neu setzen) */
static void system_time_info_refresh(void)
{
    if (!s_time_info_lbl) return;

    const char *src_name;
    switch (womo_time_get_source()) {
        case TIME_SOURCE_NTP:          src_name = "NTP (Internet)";       break;
        case TIME_SOURCE_GPS:          src_name = "GPS (Router)";         break;
        case TIME_SOURCE_SENSOR:       src_name = "Sensorboard";          break;   /* per ESP-NOW */
        case TIME_SOURCE_INTERNAL_RTC: src_name = womo_locale_get_string(STR_TIME_SRC_RTC); break;
        default:                       src_name = "---"; break;
    }

    char sync_buf[48];
    if (womo_time_is_synced()) {
        uint32_t secs = womo_time_get_seconds_since_sync();
        if (secs < 60)
            snprintf(sync_buf, sizeof(sync_buf), womo_locale_get_string(STR_TIME_AGO_S),   (unsigned long)secs);
        else if (secs < 3600)
            snprintf(sync_buf, sizeof(sync_buf), womo_locale_get_string(STR_TIME_AGO_MIN), (unsigned long)(secs / 60));
        else
            snprintf(sync_buf, sizeof(sync_buf), womo_locale_get_string(STR_TIME_AGO_H),   (unsigned long)(secs / 3600));
    } else {
        snprintf(sync_buf, sizeof(sync_buf), "%s", womo_locale_get_string(STR_TIME_SYNC_NEVER));
    }

    extern void womo_get_rtc_battery_status(bool *valid, bool *low, bool *switched);
    bool rtc_valid = false, rtc_low = false, rtc_sw = false;
    womo_get_rtc_battery_status(&rtc_valid, &rtc_low, &rtc_sw);

    /* PCF8523 (Sensorboard) misst die Spannung nicht, er meldet nur das Flag BLF:
     * V_BAT < V_th(bat)low, typ. 2,5 V (NXP-Datenblatt Rev. 7, Abschnitt 8.5.3) */
    const char *rtc_bat = !rtc_valid ? womo_locale_get_string(STR_TIME_BATT_UNKNOWN)
                        : rtc_low    ? womo_locale_get_string(STR_TIME_BATT_LOW)
                        :              womo_locale_get_string(STR_TIME_BATT_OK);

    char text[300];
    int n = snprintf(text, sizeof(text), "%s %s\n%s %s\n%s %s",
                     womo_locale_get_string(STR_TIME_SOURCE),    src_name,
                     womo_locale_get_string(STR_TIME_LAST_SYNC), sync_buf,
                     womo_locale_get_string(STR_TIME_RTC_BATT),  rtc_bat);
    if (rtc_valid && rtc_sw && n > 0 && n < (int)sizeof(text) - 2) {
        snprintf(text + n, sizeof(text) - n, "\n%s", womo_locale_get_string(STR_TIME_RTC_POWER_LOST));
    }
    lv_label_set_text(s_time_info_lbl, text);
}

static void build_tab_sensoren(lv_obj_t *tab)
{
    make_tab_base(tab);

    /* Layout: Ruuvi ab y 0, GasBee ab y 106, gemeinsame Statuszeile y 212, TankBee ab
     * y 234. Sichtbar sind ~300 px, daher als einziger Tab senkrecht scrollbar. */
    lv_obj_add_flag(tab, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(tab, LV_DIR_VER);

    /* Ruuvi-Tag: MAC per Scan auswählen, Batteriespannung anzeigen (nur belegt,
     * wenn statt eines verkabelten BME280/680 ein Ruuvi-BLE-Tag im Einsatz ist) */
    ruuvi_cfg_load(s_ruuvi_indoor_mac, sizeof(s_ruuvi_indoor_mac),
                   s_ruuvi_outdoor_mac, sizeof(s_ruuvi_outdoor_mac));

    s_ruuvi_title_lbl = make_section_title(tab, 0, 0, MODAL_W - 2 * PAD, STR_SENS_RUUVI_SECTION);

    s_ruuvi_scan_btn_in  = make_cfg_row(tab, 44, STR_SENS_INDOOR, &s_sens_row_lbl[0],
                                        &s_ruuvi_indoor_lbl, STR_SENS_SCAN_BTN, 60,
                                        ruuvi_scan_btn_cb, ruuvi_clear_indoor_cb, (void *)0);
    s_ruuvi_scan_btn_out = make_cfg_row(tab, 74, STR_SENS_OUTDOOR, &s_sens_row_lbl[1],
                                        &s_ruuvi_outdoor_lbl, STR_SENS_SCAN_BTN, 60,
                                        ruuvi_scan_btn_cb, ruuvi_clear_outdoor_cb, (void *)1);
    /* Zweite Zeile je Ruuvi-Tag: welche Wettersensoren er hat (keine Messwerte) */
    for (int k = 0; k < 2; k++) {
        s_ruuvi_sens_lbl[k] = lv_label_create(tab);
        lv_label_set_text(s_ruuvi_sens_lbl[k], "");
        lv_obj_set_style_text_font(s_ruuvi_sens_lbl[k], &lv_font_montserrat_12_german, 0);
        lv_obj_set_style_text_color(s_ruuvi_sens_lbl[k], lv_color_black(), 0);
        lv_obj_set_pos(s_ruuvi_sens_lbl[k], 64, (k == 0 ? 44 : 74) + 15);
        lv_obj_set_width(s_ruuvi_sens_lbl[k], 330);
    }

    /* GasBee: BLE-Gaswaage je Flasche per Einrichten-Assistent (USB) zuordnen und
     * kalibrieren, Akku anzeigen (nur belegt, wenn statt der Kabelwaage (HX711)
     * GasBees im Einsatz sind) */
    gasbee_cfg_load(s_gasbee_mac[0], sizeof(s_gasbee_mac[0]),
                    s_gasbee_mac[1], sizeof(s_gasbee_mac[1]));

    s_gasbee_title_lbl = make_section_title(tab, 0, 106, MODAL_W - 2 * PAD, STR_SENS_GASBEE_SECTION);

    s_gasbee_scan_btn[0] = make_cfg_row(tab, 150, STR_SENS_BOTTLE_A, &s_sens_row_lbl[2],
                                        &s_gasbee_lbl[0], STR_SENS_SETUP_BTN, 90,
                                        gasbee_scan_btn_cb, gasbee_clear_cb, (void *)0);
    s_gasbee_scan_btn[1] = make_cfg_row(tab, 180, STR_SENS_BOTTLE_B, &s_sens_row_lbl[3],
                                        &s_gasbee_lbl[1], STR_SENS_SETUP_BTN, 90,
                                        gasbee_scan_btn_cb, gasbee_clear_cb, (void *)1);

    /* Status-/Scan-Feedback (gemeinsam für Ruuvi und GasBee) */
    s_ruuvi_status_lbl = lv_label_create(tab);
    lv_label_set_text(s_ruuvi_status_lbl, "");
    lv_obj_set_style_text_font(s_ruuvi_status_lbl, &lv_font_montserrat_12_german, 0);
    lv_obj_set_style_text_color(s_ruuvi_status_lbl, lv_color_hex(0x1565C0), 0);
    lv_obj_set_pos(s_ruuvi_status_lbl, 0, 212);
    lv_obj_set_width(s_ruuvi_status_lbl, MODAL_W - 2 * PAD);

    /* TankBee: Funk-Füllstandssensor je Tank. Rang am Sensorboard: Votronic, TankBee,
     * Stufensonde. Fäkal gibt es nur hier in den Einstellungen, nicht auf der Hauptseite. */
    tankbee_cfg_load();
    s_tankbee_title_lbl = make_section_title(tab, 0, 234, MODAL_W - 2 * PAD, STR_SENS_TANKBEE_SECTION);
    for (int i = 0; i < WOMO_TANKBEE_COUNT; i++) {
        s_tankbee_scan_btn[i] = make_cfg_row(tab, 278 + 30 * i, s_tankbee_name[i], &s_sens_row_lbl[4 + i],
                                             &s_tankbee_lbl[i], STR_SENS_SETUP_BTN, 90,
                                             tankbee_scan_btn_cb, tankbee_clear_cb, (void *)(intptr_t)i);
    }

    ruuvi_refresh_labels();
    gasbee_refresh_labels();
    tankbee_refresh_labels();
    womo_sensorboard_set_ruuvi_scan_callback(ruuvi_scan_result_cb, NULL);
    womo_sensorboard_set_gasbee_scan_callback(gasbee_scan_result_cb, NULL);
    womo_sensorboard_set_gasbee_cal_result_callback(gasbee_cal_result_cb, NULL);
    if (!s_rtc_poll_timer) s_rtc_poll_timer = lv_timer_create(rtc_poll_timer_cb, 100, NULL);
}

static void build_tab_grenzwerte(lv_obj_t *tab)
{
    make_tab_base(tab);

    s_thr_title_lbl = lv_label_create(tab);
    lv_label_set_text(s_thr_title_lbl, womo_locale_get_string(STR_THRESH_TITLE));
    lv_obj_set_style_text_font(s_thr_title_lbl, &lv_font_montserrat_16_german_bold, 0);
    lv_obj_set_style_text_color(s_thr_title_lbl, lv_color_hex(0x333333), 0);
    lv_obj_set_pos(s_thr_title_lbl, 0, 0);

    make_section_sep(tab, 26, MODAL_W - 2 * PAD);

    s_warn_hdr_lbl = lv_label_create(tab);
    lv_label_set_text(s_warn_hdr_lbl, womo_locale_get_string(STR_THRESH_WARNING));
    lv_obj_set_style_text_font(s_warn_hdr_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_warn_hdr_lbl, lv_color_hex(0xE65100), 0);
    lv_obj_set_pos(s_warn_hdr_lbl, 214, 34);

    lv_obj_t *h_alarm = lv_label_create(tab);
    lv_label_set_text(h_alarm, "Alarm");
    lv_obj_set_style_text_font(h_alarm, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(h_alarm, lv_color_hex(0xC62828), 0);
    lv_obj_set_pos(h_alarm, 404, 34);

    /* Zeilen: y relativ zum Tab-Inhalt (ohne PAD, da make_tab_base pad_all=PAD setzt) */
    make_thresh_row(tab, 54,  womo_locale_get_string(STR_THRESH_GAS),
                    &s_te.gas_warn,   &s_te.gas_crit,   false, &s_row_lbl[0]);
    make_thresh_row(tab, 98,  womo_locale_get_string(STR_THRESH_FRESH),
                    &s_te.fresh_warn, &s_te.fresh_crit, false, &s_row_lbl[1]);
    make_thresh_row(tab, 142, womo_locale_get_string(STR_THRESH_GREY),
                    &s_te.grey_warn,  &s_te.grey_crit,  true,  &s_row_lbl[2]);
}

/* ── LTE-Tab: Mobilfunk-Tarif ───────────────────────────────── */

enum { LTE_ROW_LEAD = 0, LTE_ROW_VOLUME, LTE_ROW_MANUAL };
#define LTE_STEP_PLUS  0x10   /* user_data: Zeile | LTE_STEP_PLUS */

static void lte_fmt_date(uint32_t d, char *buf, size_t len)
{
    if (d) {
        snprintf(buf, len, "%02u.%02u.%04u", (unsigned)(d % 100),
                 (unsigned)(d / 100 % 100), (unsigned)(d / 10000));
    } else {
        snprintf(buf, len, "–");
    }
}

static womo_string_id_t lte_period_str(uint8_t period)
{
    switch (period) {
        case WOMO_TARIFF_PERIOD_30D:   return STR_TARIFF_PERIOD_30D;
        case WOMO_TARIFF_PERIOD_MONTH: return STR_TARIFF_PERIOD_MONTH;
        default:                       return STR_TARIFF_PERIOD_4W;
    }
}

/* Heutiges Datum, nur mit plausibler Uhrzeit (wie die Auswertung in main.c) */
static bool lte_get_today(struct tm *tm, uint32_t *today)
{
    if (womo_time_get(tm) != ESP_OK || tm->tm_year < (2024 - 1900)) return false;
    *today = womo_tariff_date_from_tm(tm);
    return true;
}

static void lte_tab_refresh(void)
{
    if (!s_lte.val[0]) return;

    womo_tariff_cfg_t cfg;
    womo_tariff_get_cfg(&cfg);
    char buf[96];
    char date[16];

    if (cfg.lead_days) {
        snprintf(buf, sizeof(buf), womo_locale_get_string(STR_TARIFF_DAYS_FMT), (unsigned)cfg.lead_days);
    } else {
        snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_OFF));
    }
    lv_label_set_text(s_lte.val[0], buf);

    if (cfg.volume_pct) {
        snprintf(buf, sizeof(buf), "%u %%", (unsigned)cfg.volume_pct);
    } else {
        snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_OFF));
    }
    lv_label_set_text(s_lte.val[1], buf);

    lte_fmt_date(cfg.manual_due, date, sizeof(date));
    lv_label_set_text(s_lte.val[2], date);
    set_btn_str(s_lte.period_btn, lte_period_str(cfg.period));

    const uint32_t auto_due = womo_tariff_get_auto_due();
    if (auto_due) {
        lte_fmt_date(auto_due, date, sizeof(date));
        snprintf(buf, sizeof(buf), womo_locale_get_string(STR_TARIFF_AUTO_FMT), date);
    } else {
        snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_TARIFF_AUTO_NONE));
    }
    lv_label_set_text(s_lte.auto_lbl, buf);

    struct tm tm;
    uint32_t today;
    womo_tariff_state_t st;
    if (lte_get_today(&tm, &today) && womo_tariff_evaluate(&tm, &st) && st.due) {
        lte_fmt_date(st.due, date, sizeof(date));
        if (st.days_left < 0) {
            snprintf(buf, sizeof(buf), womo_locale_get_string(STR_TARIFF_NEXT_EXPIRED), date);
        } else {
            snprintf(buf, sizeof(buf), womo_locale_get_string(STR_TARIFF_NEXT_FMT), date, st.days_left);
        }
    } else {
        snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_TARIFF_NEXT_NONE));
    }
    lv_label_set_text(s_lte.next_lbl, buf);
}

static void lte_step_cb(lv_event_t *e)
{
    const int code = (int)(intptr_t)lv_event_get_user_data(e);
    const int dir  = (code & LTE_STEP_PLUS) ? 1 : -1;
    womo_tariff_cfg_t cfg;
    womo_tariff_get_cfg(&cfg);

    switch (code & 0x0F) {
        case LTE_ROW_LEAD: {
            int v = (int)cfg.lead_days + dir;
            if (v < 0) v = 0;
            if (v > TARIFF_LEAD_DAYS_MAX) v = TARIFF_LEAD_DAYS_MAX;
            cfg.lead_days = (uint8_t)v;
            break;
        }
        case LTE_ROW_VOLUME: {
            int v = (int)cfg.volume_pct + 5 * dir;
            if (v < 0) v = 0;
            if (v > TARIFF_VOLUME_PCT_MAX) v = TARIFF_VOLUME_PCT_MAX;
            cfg.volume_pct = (uint8_t)v;
            break;
        }
        case LTE_ROW_MANUAL:
            if (cfg.manual_due) {
                cfg.manual_due = womo_tariff_add_days(cfg.manual_due, dir);
            } else {
                /* Noch kein Termin: bei heute beginnen */
                struct tm tm;
                if (!lte_get_today(&tm, &cfg.manual_due)) return;
            }
            break;
        default:
            return;
    }
    womo_tariff_set_cfg(&cfg);
    lte_tab_refresh();
}

static void lte_period_cb(lv_event_t *e)
{
    (void)e;
    womo_tariff_cfg_t cfg;
    womo_tariff_get_cfg(&cfg);
    cfg.period = (uint8_t)((cfg.period + 1) % WOMO_TARIFF_PERIOD_COUNT);
    womo_tariff_set_cfg(&cfg);
    lte_tab_refresh();
}

/* "Heute aufgeladen": nächster Termin = heute + Rhythmus */
static void lte_today_cb(lv_event_t *e)
{
    (void)e;
    struct tm tm;
    uint32_t today;
    if (!lte_get_today(&tm, &today)) return;
    womo_tariff_cfg_t cfg;
    womo_tariff_get_cfg(&cfg);
    cfg.manual_due = womo_tariff_add_period(today, cfg.period, +1);
    womo_tariff_set_cfg(&cfg);
    lte_tab_refresh();
}

/* user_data 0: manuellen Termin löschen, 1: automatischen Termin verwerfen
 * (z.B. nach Tarifwechsel; kommt beim nächsten Router-Poll wieder, falls vorhanden) */
static void lte_clear_cb(lv_event_t *e)
{
    if ((intptr_t)lv_event_get_user_data(e) == 1) {
        womo_tariff_set_auto_due(0);
    } else {
        womo_tariff_cfg_t cfg;
        womo_tariff_get_cfg(&cfg);
        cfg.manual_due = 0;
        womo_tariff_set_cfg(&cfg);
    }
    lte_tab_refresh();
}

static lv_obj_t *lte_make_btn(lv_obj_t *tab, int x, int y, int w, uint32_t color,
                              const char *text, lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *btn = lv_btn_create(tab);
    lv_obj_set_size(btn, w, 30);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_style_bg_color(btn, lv_color_hex(color), 0);
    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user_data);
    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14_german, 0);
    lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
    lv_obj_center(lbl);
    return btn;
}

/* −/+/✕-Taste im Stil der Grenzwert-Zeilen (make_thresh_row): 26×26, Symbol in Standardschrift */
static lv_obj_t *lte_make_sym_btn(lv_obj_t *tab, int x, int y, uint32_t color,
                                  const char *symbol, lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *btn = lv_btn_create(tab);
    lv_obj_set_size(btn, 26, 26);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_style_bg_color(btn, lv_color_hex(color), 0);
    lv_obj_set_style_radius(btn, 4, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user_data);
    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, symbol);
    lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
    lv_obj_center(lbl);
    return btn;
}

static lv_obj_t *lte_make_label(lv_obj_t *tab, int x, int y, int w, uint32_t color)
{
    lv_obj_t *lbl = lv_label_create(tab);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14_german, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(color), 0);
    lv_obj_set_pos(lbl, x, y);
    if (w > 0) lv_obj_set_width(lbl, w);
    return lbl;
}

/* Zeile: Name | − Wert + */
static void lte_make_step_row(lv_obj_t *tab, int y, int row, womo_string_id_t name)
{
    enum { xMINUS = 210, xVAL = 238, wVAL = 110, xPLUS = 350 };
    s_lte.name[row] = lte_make_label(tab, 0, y + 6, 200, 0x222222);
    lv_label_set_text(s_lte.name[row], womo_locale_get_string(name));
    lte_make_sym_btn(tab, xMINUS, y + 2, 0x757575, LV_SYMBOL_MINUS, lte_step_cb, (void *)(intptr_t)row);
    s_lte.val[row] = lte_make_label(tab, xVAL, y + 6, wVAL, 0x1565C0);
    lv_obj_set_style_text_align(s_lte.val[row], LV_TEXT_ALIGN_CENTER, 0);
    lte_make_sym_btn(tab, xPLUS, y + 2, 0x2E7D32, LV_SYMBOL_PLUS, lte_step_cb,
                     (void *)(intptr_t)(row | LTE_STEP_PLUS));
}

static void build_tab_lte(lv_obj_t *tab)
{
    make_tab_base(tab);
    const int w = MODAL_W - 2 * PAD;

    s_lte.title = make_section_title(tab, 0, 0, w, STR_TARIFF_SECTION);
    lte_make_step_row(tab, 40,  LTE_ROW_LEAD,   STR_TARIFF_LEAD);
    lte_make_step_row(tab, 80,  LTE_ROW_VOLUME, STR_TARIFF_VOLUME);
    lte_make_step_row(tab, 120, LTE_ROW_MANUAL, STR_TARIFF_MANUAL);
    lte_make_sym_btn(tab, 396, 122, 0x757575, LV_SYMBOL_CLOSE, lte_clear_cb, (void *)(intptr_t)0);
    s_lte.today_btn = lte_make_btn(tab, 436, 120, w - 436, 0x1565C0,
                                   womo_locale_get_string(STR_TARIFF_TODAY_BTN), lte_today_cb, NULL);

    s_lte.name[3] = lte_make_label(tab, 0, 166, 200, 0x222222);
    lv_label_set_text(s_lte.name[3], womo_locale_get_string(STR_TARIFF_PERIOD));
    s_lte.period_btn = lte_make_btn(tab, 210, 160, 178, 0x1565C0, "", lte_period_cb, NULL);

    make_section_sep_at(tab, 0, 206, w);
    s_lte.auto_lbl = lte_make_label(tab, 0, 220, w - 44, 0x444444);
    lte_make_sym_btn(tab, w - 26, 216, 0x757575, LV_SYMBOL_CLOSE, lte_clear_cb, (void *)(intptr_t)1);
    s_lte.next_lbl = lte_make_label(tab, 0, 256, w, 0x222222);
    lv_obj_set_style_text_font(s_lte.next_lbl, &lv_font_montserrat_16_german, 0);

    /* Ohne RUTX11: ganze Tab-Fläche abdecken (Tarif kommt vom Router) */
    s_lte.no_router = lv_obj_create(tab);
    lv_obj_remove_style_all(s_lte.no_router);
    lv_obj_set_size(s_lte.no_router, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(s_lte.no_router, 0, 0);
    lv_obj_set_style_bg_color(s_lte.no_router, lv_color_hex(0xF5F5F5), 0);
    lv_obj_set_style_bg_opa(s_lte.no_router, LV_OPA_COVER, 0);
    lv_obj_add_flag(s_lte.no_router, LV_OBJ_FLAG_CLICKABLE);   /* Bedienelemente darunter sperren */
    lv_obj_clear_flag(s_lte.no_router, LV_OBJ_FLAG_SCROLLABLE);
    s_lte.no_router_lbl = lte_make_label(s_lte.no_router, 0, 0, w, 0x444444);
    lv_label_set_long_mode(s_lte.no_router_lbl, LV_LABEL_LONG_WRAP);
    lv_label_set_text(s_lte.no_router_lbl, womo_locale_get_string(STR_LTE_NO_ROUTER));

    lte_tab_refresh();
    router_type_refresh();
}

/* System-Tab, zwei Spalten: links Töne + Sprache, rechts Zeit / RTC */
/* Drei Spalten Töne | Sprache | Zeit / RTC, darunter Display über die ganze Breite */
/* Drei gleich breite Spalten Töne | Sprache | Zeit / RTC. Zeit/RTC eine Zeile je Angabe:
 * längste „RTC-Batterie: SCHWACH !!“ ≈ 187 px in montserrat_14_german (ohne Kerning) */
#define SYS_COL1_W   190
#define SYS_COL2_W   190
#define SYS_COL3_W   190
#define SYS_COL_GAP  ((MODAL_W - 2 * PAD - SYS_COL1_W - SYS_COL2_W - SYS_COL3_W) / 2)
#define SYS_COL2_X   (SYS_COL1_W + SYS_COL_GAP)
#define SYS_COL3_X   (SYS_COL2_X + SYS_COL2_W + SYS_COL_GAP)
#define SYS_DISP_Y   164   /* drei Zeilen Display müssen in die Tab-Höhe (302 px) passen */

static lv_obj_t *make_sound_row(lv_obj_t *tab, int y, womo_string_id_t name,
                                lv_obj_t **name_out, bool on, lv_event_cb_t cb)
{
    lv_obj_t *lbl = lv_label_create(tab);
    lv_label_set_text(lbl, womo_locale_get_string(name));
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14_german, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0x333333), 0);
    lv_obj_set_pos(lbl, 0, y + 4);
    *name_out = lbl;

    lv_obj_t *btn = lv_btn_create(tab);
    lv_obj_set_size(btn, 64, 30);
    lv_obj_set_pos(btn, SYS_COL1_W - 64, y);  /* rechtsbündig in der Spalte */
    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_t *btn_lbl = lv_label_create(btn);
    lv_obj_set_style_text_font(btn_lbl, &lv_font_montserrat_14, 0);
    lv_obj_center(btn_lbl);
    sound_btn_update(btn, on);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    return btn;
}

static void build_tab_system(lv_obj_t *tab)
{
    make_tab_base(tab);

    /* Spalte 1: Töne */
    s_sound_title_lbl = make_section_title(tab, 0, 0, SYS_COL1_W, STR_SOUND_SECTION);
    s_btn_tones = make_sound_row(tab, 40, STR_SOUND_TONES, &s_tones_lbl,
                                 display_buzzer_is_enabled(), sound_tones_cb);
    s_btn_touch = make_sound_row(tab, 86, STR_SOUND_TOUCH_CLICK, &s_touch_lbl,
                                 display_buzzer_is_click_enabled(), sound_touch_cb);

    /* Spalte 2: Sprache */
    build_lang_section(tab, SYS_COL2_X, 0, SYS_COL2_W);

    /* Spalte 3: Zeit / RTC (lange Zeilen brechen um) */
    s_time_title_lbl = make_section_title(tab, SYS_COL3_X, 0, SYS_COL3_W, STR_TIME_SECTION);
    s_time_info_lbl = lv_label_create(tab);
    lv_obj_set_style_text_font(s_time_info_lbl, &lv_font_montserrat_14_german, 0);
    lv_obj_set_style_text_color(s_time_info_lbl, lv_color_hex(0x444444), 0);
    lv_obj_set_pos(s_time_info_lbl, SYS_COL3_X, 40);
    lv_obj_set_width(s_time_info_lbl, SYS_COL3_W);
    lv_label_set_long_mode(s_time_info_lbl, LV_LABEL_LONG_WRAP);
    system_time_info_refresh();

    /* Darunter über die ganze Breite: Display */
    const int w   = MODAL_W - 2 * PAD;
    const int y0  = SYS_DISP_Y;
    const int xc  = 250;   /* Spalte der Bedienelemente */
    s_disp_title_lbl = make_section_title(tab, 0, y0, w, STR_DISP_SECTION);

    s_disp_auto_lbl = lte_make_label(tab, 0, y0 + 40, xc - 10, 0x333333);
    lv_label_set_text(s_disp_auto_lbl, womo_locale_get_string(STR_DISP_AUTO_OFF));
    /* EIN/AUS wie bei der Nachtruhe, dahinter nur bei EIN die Minuten */
    s_disp_auto_btn = lv_btn_create(tab);
    lv_obj_set_size(s_disp_auto_btn, 64, 30);
    lv_obj_set_pos(s_disp_auto_btn, xc, y0 + 34);
    lv_obj_set_style_radius(s_disp_auto_btn, 6, 0);
    lv_obj_set_style_border_width(s_disp_auto_btn, 0, 0);
    lv_obj_set_style_pad_all(s_disp_auto_btn, 0, 0);
    lv_obj_t *auto_lbl = lv_label_create(s_disp_auto_btn);
    lv_obj_set_style_text_font(auto_lbl, &lv_font_montserrat_14, 0);
    lv_obj_center(auto_lbl);
    lv_obj_add_event_cb(s_disp_auto_btn, disp_auto_toggle_cb, LV_EVENT_CLICKED, NULL);
    s_disp_auto_minus = lte_make_sym_btn(tab, xc + 76, y0 + 36, 0x1565C0, LV_SYMBOL_MINUS,
                                         disp_auto_step_cb, (void *)(intptr_t)-1);
    s_disp_auto_val_lbl = lte_make_label(tab, xc + 110, y0 + 40, 110, 0x333333);
    lv_obj_set_style_text_align(s_disp_auto_val_lbl, LV_TEXT_ALIGN_CENTER, 0);
    s_disp_auto_plus = lte_make_sym_btn(tab, xc + 228, y0 + 36, 0x1565C0, LV_SYMBOL_PLUS,
                                        disp_auto_step_cb, (void *)(intptr_t)1);

    /* Nachtruhe: EIN/AUS wie bei den Tönen */
    s_disp_quiet_lbl = lte_make_label(tab, 0, y0 + 74, xc - 10, 0x333333);
    lv_label_set_text(s_disp_quiet_lbl, womo_locale_get_string(STR_DISP_QUIET));
    s_disp_quiet_btn = lv_btn_create(tab);
    lv_obj_set_size(s_disp_quiet_btn, 64, 30);
    lv_obj_set_pos(s_disp_quiet_btn, xc, y0 + 68);
    lv_obj_set_style_radius(s_disp_quiet_btn, 6, 0);
    lv_obj_set_style_border_width(s_disp_quiet_btn, 0, 0);
    lv_obj_set_style_pad_all(s_disp_quiet_btn, 0, 0);
    lv_obj_t *quiet_lbl = lv_label_create(s_disp_quiet_btn);
    lv_obj_set_style_text_font(quiet_lbl, &lv_font_montserrat_14, 0);
    lv_obj_center(quiet_lbl);
    lv_obj_add_event_cb(s_disp_quiet_btn, disp_quiet_cb, LV_EVENT_CLICKED, NULL);

    /* Bei Landstrom immer an: rechts neben der Nachtruhe (vierte Zeile passt nicht) */
    const int shore_btn_x = w - 64;
    s_disp_shore_lbl = lte_make_label(tab, xc + 80, y0 + 74, shore_btn_x - (xc + 80) - 8, 0x333333);
    lv_label_set_long_mode(s_disp_shore_lbl, LV_LABEL_LONG_DOT);
    lv_label_set_text(s_disp_shore_lbl, womo_locale_get_string(STR_DISP_SHORE));
    s_disp_shore_btn = lv_btn_create(tab);
    lv_obj_set_size(s_disp_shore_btn, 64, 30);
    lv_obj_set_pos(s_disp_shore_btn, shore_btn_x, y0 + 68);
    lv_obj_set_style_radius(s_disp_shore_btn, 6, 0);
    lv_obj_set_style_border_width(s_disp_shore_btn, 0, 0);
    lv_obj_set_style_pad_all(s_disp_shore_btn, 0, 0);
    lv_obj_t *shore_lbl = lv_label_create(s_disp_shore_btn);
    lv_obj_set_style_text_font(shore_lbl, &lv_font_montserrat_14, 0);
    lv_obj_center(shore_lbl);
    lv_obj_add_event_cb(s_disp_shore_btn, disp_shore_cb, LV_EVENT_CLICKED, NULL);

    s_disp_wake_lbl = lte_make_label(tab, 0, y0 + 112, xc - 10, 0x333333);
    lv_label_set_text(s_disp_wake_lbl, womo_locale_get_string(STR_DISP_WAKE));
    static const int wake_w[WOMO_DISP_WAKE_COUNT] = { 80, 110, 150 };
    int x = xc;
    for (int i = 0; i < WOMO_DISP_WAKE_COUNT; i++) {
        lv_obj_t *btn = lv_btn_create(tab);
        lv_obj_set_size(btn, wake_w[i], 32);
        lv_obj_set_pos(btn, x, y0 + 104);
        lv_obj_set_style_radius(btn, 8, 0);
        lv_obj_set_style_border_width(btn, 0, 0);
        lv_obj_add_event_cb(btn, disp_wake_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        s_disp_wake_btn_lbl[i] = lv_label_create(btn);
        lv_obj_set_style_text_font(s_disp_wake_btn_lbl[i], &lv_font_montserrat_14_german, 0);
        lv_obj_center(s_disp_wake_btn_lbl[i]);
        s_disp_wake_btn[i] = btn;
        x += wake_w[i] + 8;
    }
    disp_refresh();
}

/* ── Software-Tab: Firmware-Update (network/womo_ota.c) ─────────────── */

#define SW_CONFIRM_MS   5000    /* Rückfrage „Wirklich installieren?“ gilt so lange */
#define SW_SB_FW_AGE_MS 20000   /* Version aus dem cfg-Topic (alle 10 s) */
#define SW_COLOR_HINT   0xE65100

static void sw_check_cb(lv_event_t *e)
{
    (void)e;
    womo_ota_check_now();
    s_sw_confirm_tick = 0;
    sw_refresh();
}

static void sw_install_cb(lv_event_t *e)
{
    (void)e;
    /* Erst tippen fragt nach, zweites Tippen innerhalb SW_CONFIRM_MS installiert */
    if (s_sw_confirm_tick == 0 || lv_tick_elaps(s_sw_confirm_tick) > SW_CONFIRM_MS) {
        s_sw_confirm_tick = lv_tick_get();
    } else {
        s_sw_confirm_tick = 0;
        esp_err_t err = womo_ota_install();
        ESP_LOGI(TAG, "Firmware-Update starten: %s", esp_err_to_name(err));
    }
    sw_refresh();
}

static void sw_btn_enable(lv_obj_t *btn, bool en)
{
    if (!btn) return;
    if (en) lv_obj_clear_state(btn, LV_STATE_DISABLED);
    else    lv_obj_add_state(btn, LV_STATE_DISABLED);
}

/* Werte, Buttons und Status aus womo_ota; alle 500 ms aus rtc_poll_timer_cb */
static void sw_refresh(void)
{
    bool avail = womo_ota_update_available();

    /* Tab-Titel einfärben, solange ein Update bereitliegt (Hinweis wie am Einstellungs-Button) */
    if (s_tabview) {
        lv_obj_t *tab_btn = lv_obj_get_child(lv_tabview_get_tab_bar(s_tabview), TAB_SOFTWARE);
        if (tab_btn) {
            if (avail) lv_obj_set_style_text_color(tab_btn, lv_color_hex(SW_COLOR_HINT), 0);
            else       lv_obj_remove_local_style_prop(tab_btn, LV_STYLE_TEXT_COLOR, 0);
        }
    }
    if (!s_sw_status_lbl) return;

    womo_ota_status_t st;
    womo_ota_get_status(&st);
    char sb_fw[WOMO_OTA_VERSION_MAX_LEN];
    bool have_sb = womo_sensorboard_get_fw(sb_fw, sizeof(sb_fw), SW_SB_FW_AGE_MS);

    lv_label_set_text(s_sw_val_lbl[0], womo_ota_running_version());
    if (have_sb) {
        /* Version plus Startgrund des Sensorboards (cfg.rst, Diagnose z. B. nach Unterspannung) */
        static const struct { const char *code; womo_string_id_t str; } rst_map[] = {
            { "poweron", STR_SW_RST_POWERON }, { "sleep", STR_SW_RST_SLEEP }, { "sw", STR_SW_RST_SW },
            { "panic", STR_SW_RST_PANIC }, { "wdt", STR_SW_RST_WDT }, { "brownout", STR_SW_RST_BROWNOUT },
            { "ext", STR_SW_RST_EXT }, { "usb", STR_SW_RST_EXT },
        };
        char rst[12], sb_txt[80];
        womo_sensorboard_get_reset_reason(rst, sizeof(rst));
        const char *rst_txt = rst;
        for (size_t i = 0; i < sizeof(rst_map) / sizeof(rst_map[0]); i++) {
            if (strcmp(rst, rst_map[i].code) == 0) rst_txt = womo_locale_get_string(rst_map[i].str);
        }
        if (rst[0]) {
            int n = snprintf(sb_txt, sizeof(sb_txt), "%s, ", sb_fw);
            snprintf(sb_txt + n, sizeof(sb_txt) - n, womo_locale_get_string(STR_SW_RST_FMT), rst_txt);
        } else {
            strlcpy(sb_txt, sb_fw, sizeof(sb_txt));
        }
        lv_label_set_text(s_sw_val_lbl[1], sb_txt);
    } else {
        lv_label_set_text(s_sw_val_lbl[1], womo_locale_get_string(STR_SW_NO_DATA));
    }
    lv_label_set_text(s_sw_val_lbl[2], st.latest[0] ? st.latest : womo_locale_get_string(STR_SW_UNKNOWN));
    lv_obj_set_style_text_color(s_sw_val_lbl[2], lv_color_hex(avail ? SW_COLOR_HINT : 0x333333), 0);

    bool busy = (st.phase == WOMO_OTA_SB || st.phase == WOMO_OTA_SB_RESTART ||
                 st.phase == WOMO_OTA_DISPLAY_PREP ||
                 st.phase == WOMO_OTA_DISPLAY || st.phase == WOMO_OTA_CHECKING ||
                 st.phase == WOMO_OTA_DONE);
    sw_btn_enable(s_sw_check_btn, !busy);
    sw_btn_enable(s_sw_install_btn, avail && !busy);

    bool confirm = s_sw_confirm_tick != 0 && lv_tick_elaps(s_sw_confirm_tick) <= SW_CONFIRM_MS && avail && !busy;
    if (!confirm) s_sw_confirm_tick = 0;
    set_btn_str(s_sw_install_btn, confirm ? STR_SW_INSTALL_CONFIRM : STR_SW_INSTALL);
    lv_obj_set_style_bg_color(s_sw_install_btn, lv_color_hex(confirm ? SW_COLOR_HINT : 0x2E7D32), 0);

    char buf[128];
    buf[0] = '\0';
    int pct = st.pct < 0 ? 0 : st.pct;
    bool show_bar = (st.phase == WOMO_OTA_SB || st.phase == WOMO_OTA_DISPLAY);
    switch (st.phase) {
    case WOMO_OTA_CHECKING:
        snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SW_CHECKING));
        break;
    case WOMO_OTA_SB:
        snprintf(buf, sizeof(buf), womo_locale_get_string(STR_SW_SB_FMT), pct);
        break;
    case WOMO_OTA_SB_RESTART:
        snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SW_SB_RESTART));
        break;
    case WOMO_OTA_DISPLAY_PREP:
        snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SW_DISP_DARK));
        break;
    case WOMO_OTA_DISPLAY:
        snprintf(buf, sizeof(buf), womo_locale_get_string(STR_SW_DISP_FMT), pct);
        break;
    case WOMO_OTA_DONE:
        /* Display aktualisiert → startet gleich neu; sonst war nur das Sensorboard dran */
        snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(
                 womo_version_cmp(st.latest, womo_ota_running_version()) > 0 ? STR_SW_DONE_RESTART : STR_SW_DONE));
        break;
    case WOMO_OTA_ERROR:
        switch (st.err) {
        case WOMO_OTA_ERR_CHECK:      snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SW_ERR_CHECK)); break;
        case WOMO_OTA_ERR_SB_LINK:    snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SW_ERR_SB_LINK)); break;
        case WOMO_OTA_ERR_SB:         snprintf(buf, sizeof(buf), womo_locale_get_string(STR_SW_ERR_SB_FMT), st.sb_err); break;
        case WOMO_OTA_ERR_SB_TIMEOUT: snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SW_ERR_SB_TIMEOUT)); break;
        case WOMO_OTA_ERR_DOWNLOAD:   snprintf(buf, sizeof(buf), womo_locale_get_string(STR_SW_ERR_DOWNLOAD_FMT), pct); break;
        case WOMO_OTA_ERR_NO_WIFI:    snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SW_ERR_NO_WIFI)); break;
        case WOMO_OTA_ERR_TIME:       snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SW_ERR_TIME)); break;
        case WOMO_OTA_ERR_VERIFY:     snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SW_ERR_VERIFY)); break;
        case WOMO_OTA_ERR_NO_MEM:     snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SW_ERR_NO_MEM)); break;
        default: break;
        }
        if (st.detail[0]) {   /* technischer Grund, z. B. „(ESP_ERR_HTTP_FETCH_HEADER)“ */
            size_t n = strlen(buf);
            snprintf(buf + n, sizeof(buf) - n, " (%s)", st.detail);
        }
        break;
    default:
        if (avail)           snprintf(buf, sizeof(buf), womo_locale_get_string(STR_SW_AVAILABLE_FMT), st.latest);
        else if (st.checked) snprintf(buf, sizeof(buf), "%s", womo_locale_get_string(STR_SW_UP_TO_DATE));
        break;
    }
    lv_label_set_text(s_sw_status_lbl, buf);
    lv_obj_set_style_text_color(s_sw_status_lbl,
        lv_color_hex(st.phase == WOMO_OTA_ERROR ? 0xC62828 : (avail ? SW_COLOR_HINT : 0x333333)), 0);

    if (show_bar) {
        lv_obj_clear_flag(s_sw_bar, LV_OBJ_FLAG_HIDDEN);
        lv_bar_set_value(s_sw_bar, pct, LV_ANIM_OFF);
    } else {
        lv_obj_add_flag(s_sw_bar, LV_OBJ_FLAG_HIDDEN);
    }
}

static void build_tab_software(lv_obj_t *tab)
{
    make_tab_base(tab);
    const int w  = MODAL_W - 2 * PAD;
    const int xv = 200;   /* Spalte der Werte */

    s_sw_title_lbl = make_section_title(tab, 0, 0, w, STR_SW_SECTION);
    static const womo_string_id_t names[3] = { STR_SW_DISPLAY, STR_SW_SENSORBOARD, STR_SW_LATEST };
    for (int i = 0; i < 3; i++) {
        s_sw_name_lbl[i] = lte_make_label(tab, 0, 40 + i * 28, xv - 10, 0x333333);
        lv_label_set_text(s_sw_name_lbl[i], womo_locale_get_string(names[i]));
        s_sw_val_lbl[i] = lte_make_label(tab, xv, 40 + i * 28, w - xv, 0x333333);
    }

    s_sw_check_btn   = lte_make_btn(tab, 0, 132, 220, 0x1565C0,
                                    womo_locale_get_string(STR_SW_CHECK), sw_check_cb, NULL);
    s_sw_install_btn = lte_make_btn(tab, 236, 132, 220, 0x2E7D32,
                                    womo_locale_get_string(STR_SW_INSTALL), sw_install_cb, NULL);

    s_sw_bar = lv_bar_create(tab);
    lv_obj_set_size(s_sw_bar, w, 14);
    lv_obj_set_pos(s_sw_bar, 0, 178);
    lv_bar_set_range(s_sw_bar, 0, 100);
    lv_obj_add_flag(s_sw_bar, LV_OBJ_FLAG_HIDDEN);

    s_sw_status_lbl = lte_make_label(tab, 0, 200, w, 0x333333);
    lv_label_set_long_mode(s_sw_status_lbl, LV_LABEL_LONG_WRAP);

    s_sw_hint_lbl = lte_make_label(tab, 0, 250, w, 0x666666);
    lv_label_set_long_mode(s_sw_hint_lbl, LV_LABEL_LONG_WRAP);
    lv_label_set_text(s_sw_hint_lbl, womo_locale_get_string(STR_SW_HINT));

    sw_refresh();
}

/* Servicebereich (nur nach Service-PIN): ESP-NOW-Kopplung beim Tausch eines Boards */
static void build_tab_service(lv_obj_t *tab)
{
    make_tab_base(tab);

    s_pair_title_lbl = make_section_title(tab, 0, 0, MODAL_W - 2 * PAD, STR_PAIR_SECTION);
    s_pair_status_lbl = lv_label_create(tab);
    lv_obj_set_style_text_font(s_pair_status_lbl, &lv_font_montserrat_14_german, 0);
    lv_obj_set_pos(s_pair_status_lbl, 0, 40);
    lv_obj_set_width(s_pair_status_lbl, MODAL_W - 2 * PAD);
    lv_label_set_long_mode(s_pair_status_lbl, LV_LABEL_LONG_DOT);

    lv_obj_t *hint = lv_label_create(tab);
    lv_label_set_text(hint, womo_locale_get_string(STR_PAIR_HINT));
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_12_german, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0x444444), 0);
    lv_obj_set_pos(hint, 0, 66);
    lv_obj_set_width(hint, MODAL_W - 2 * PAD);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);

    lv_obj_t *pair_btn = lv_btn_create(tab);
    lv_obj_set_size(pair_btn, 140, 34);
    lv_obj_set_pos(pair_btn, 0, 120);
    lv_obj_set_style_bg_color(pair_btn, lv_color_hex(0x1565C0), 0);
    lv_obj_set_style_radius(pair_btn, 6, 0);
    lv_obj_add_event_cb(pair_btn, pair_btn_cb, LV_EVENT_CLICKED, NULL);
    s_pair_btn_lbl = lv_label_create(pair_btn);
    lv_label_set_text(s_pair_btn_lbl, womo_locale_get_string(STR_PAIR_BTN));
    lv_obj_set_style_text_font(s_pair_btn_lbl, &lv_font_montserrat_14_german, 0);
    lv_obj_center(s_pair_btn_lbl);
    pair_status_refresh();
}

/* Nach richtiger Service-PIN: Service-Tab anhängen (einmal pro Öffnen des Modals) und zeigen */
static void svc_open(void)
{
    if (!s_tabview) return;
    if (!s_svc_tab) {
        s_svc_tab = lv_tabview_add_tab(s_tabview, womo_locale_get_string(STR_SVC_TAB));
        build_tab_service(s_svc_tab);
        ESP_LOGI(TAG, "Servicebereich geöffnet");
    }
    lv_tabview_set_active(s_tabview, TAB_COUNT, LV_ANIM_OFF);
}

/* Titel „Einstellungen“ SVC_LONGPRESS_MS gedrückt halten → Service-PIN abfragen */
static void svc_title_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        s_svc_press_tick  = lv_tick_get();
        s_svc_press_fired = false;
    } else if (code == LV_EVENT_PRESSING && !s_svc_press_fired &&
               lv_tick_elaps(s_svc_press_tick) >= SVC_LONGPRESS_MS) {
        s_svc_press_fired = true;
        if (s_svc_tab) {
            svc_open();
        } else if (!s_ap_pwchk_popup) {
            ap_pwchk_show(PWCHK_SVC, NULL);
        }
    }
}

static void build_tab_ap(lv_obj_t *tab)
{
    make_tab_base(tab);

    lv_obj_t *title = lv_label_create(tab);
    lv_label_set_text(title, "WLAN-Verbindung (AP)");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_16_german_bold, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0x333333), 0);
    lv_obj_set_pos(title, 0, 0);

    make_section_sep(tab, 26, MODAL_W - 2 * PAD);

    /* Gespeicherter AP */
    s_ap_saved_lbl = lv_label_create(tab);
    lv_obj_set_style_text_font(s_ap_saved_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_pos(s_ap_saved_lbl, 0, 36);
    ap_update_saved_label();

    /* WLAN des Sensorboards (aus ctrl), rechte Hälfte */
    s_ap_sb_lbl = lv_label_create(tab);
    lv_obj_set_style_text_font(s_ap_sb_lbl, &lv_font_montserrat_14_german, 0);
    lv_obj_set_pos(s_ap_sb_lbl, (MODAL_W - 2 * PAD) / 2, 36);
    lv_obj_set_width(s_ap_sb_lbl, (MODAL_W - 2 * PAD) / 2);
    lv_label_set_long_mode(s_ap_sb_lbl, LV_LABEL_LONG_DOT);
    ap_update_sb_label();

    /* Scan-Zeile: Button + Spinner */
    lv_obj_t *scan_row = lv_obj_create(tab);
    lv_obj_remove_style_all(scan_row);
    lv_obj_set_size(scan_row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_pos(scan_row, 0, 66);
    lv_obj_set_flex_flow(scan_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(scan_row,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(scan_row, 8, 0);
    lv_obj_clear_flag(scan_row, LV_OBJ_FLAG_SCROLLABLE);

    s_ap_scan_btn = lv_btn_create(scan_row);
    lv_obj_set_style_bg_color(s_ap_scan_btn, lv_color_hex(0x1565C0), 0);
    lv_obj_set_style_pad_ver(s_ap_scan_btn, 6, 0);
    lv_obj_set_style_pad_hor(s_ap_scan_btn, 14, 0);
    lv_obj_add_event_cb(s_ap_scan_btn, ap_scan_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *scan_lbl = lv_label_create(s_ap_scan_btn);
    lv_label_set_text(scan_lbl, "Netze suchen");
    lv_obj_set_style_text_font(scan_lbl, &lv_font_montserrat_14, 0);

    s_ap_scan_spinner = lv_spinner_create(scan_row);
    lv_spinner_set_anim_params(s_ap_scan_spinner, 1000, 60);
    lv_obj_set_size(s_ap_scan_spinner, 28, 28);
    lv_obj_add_flag(s_ap_scan_spinner, LV_OBJ_FLAG_HIDDEN);

    /* Status-Label */
    s_ap_scan_status_lbl = lv_label_create(tab);
    lv_label_set_text(s_ap_scan_status_lbl, "");
    lv_obj_set_style_text_font(s_ap_scan_status_lbl, &lv_font_montserrat_12_german, 0);
    lv_obj_set_style_text_color(s_ap_scan_status_lbl, lv_color_hex(0x444444), 0);
    lv_obj_set_pos(s_ap_scan_status_lbl, 0, 110);
    lv_obj_set_width(s_ap_scan_status_lbl, MODAL_W - 2 * PAD);
    lv_label_set_long_mode(s_ap_scan_status_lbl, LV_LABEL_LONG_DOT);

    /* Passwort-Label + Textarea (initial verborgen) */
    s_ap_password_lbl = lv_label_create(tab);
    lv_label_set_text(s_ap_password_lbl, "Passwort:");
    lv_obj_set_style_text_font(s_ap_password_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_ap_password_lbl, lv_color_hex(0x333333), 0);
    lv_obj_set_pos(s_ap_password_lbl, 0, 134);
    lv_obj_add_flag(s_ap_password_lbl, LV_OBJ_FLAG_HIDDEN);

    s_ap_password_area = lv_textarea_create(tab);
    lv_textarea_set_password_mode(s_ap_password_area, true);
    lv_textarea_set_password_show_time(s_ap_password_area, 800);
    lv_textarea_set_placeholder_text(s_ap_password_area, "Passwort eingeben");
    lv_textarea_set_max_length(s_ap_password_area, 64);
    lv_obj_set_size(s_ap_password_area, MODAL_W - 2 * PAD, 38);
    lv_obj_set_pos(s_ap_password_area, 0, 156);
    lv_obj_set_style_pad_all(s_ap_password_area, 6, 0);
    lv_obj_add_event_cb(s_ap_password_area, ap_password_event_cb, LV_EVENT_ALL, NULL);
    womo_keyboard_add_pw_toggle(s_ap_password_area);   /* Auge: Klartext ein/aus */
    lv_obj_add_flag(s_ap_password_area, LV_OBJ_FLAG_HIDDEN);

    /* Speichern-Button (initial verborgen) */
    s_ap_save_btn = lv_btn_create(tab);
    lv_obj_set_size(s_ap_save_btn, 140, 38);
    lv_obj_set_pos(s_ap_save_btn, 0, 202);
    lv_obj_set_style_bg_color(s_ap_save_btn, lv_color_hex(0x2E7D32), 0);
    lv_obj_set_style_radius(s_ap_save_btn, 6, 0);
    lv_obj_set_style_border_width(s_ap_save_btn, 0, 0);
    lv_obj_add_event_cb(s_ap_save_btn, ap_save_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *save_lbl = lv_label_create(s_ap_save_btn);
    lv_label_set_text(save_lbl, "Speichern");
    lv_obj_set_style_text_font(save_lbl, &lv_font_montserrat_14, 0);
    lv_obj_center(save_lbl);
    lv_obj_add_flag(s_ap_save_btn, LV_OBJ_FLAG_HIDDEN);

    /* Router-Typ: RUTX11 | Kein Router (womo_router_cfg, wirkt sofort) */
    make_section_sep(tab, 250, MODAL_W - 2 * PAD);
    s_rtr_title_lbl = lte_make_label(tab, 0, 266, 110, 0x333333);
    lv_label_set_text(s_rtr_title_lbl, womo_locale_get_string(STR_ROUTER_SECTION));
    static const int rtr_w[WOMO_ROUTER_TYPE_COUNT] = { 110, 150 };
    int x = 120;
    for (int i = 0; i < WOMO_ROUTER_TYPE_COUNT; i++) {
        lv_obj_t *btn = lv_btn_create(tab);
        lv_obj_set_size(btn, rtr_w[i], 32);
        lv_obj_set_pos(btn, x, 260);
        lv_obj_set_style_radius(btn, 8, 0);
        lv_obj_set_style_border_width(btn, 0, 0);
        lv_obj_add_event_cb(btn, router_type_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        s_rtr_btn_lbl[i] = lv_label_create(btn);
        lv_obj_set_style_text_font(s_rtr_btn_lbl[i], &lv_font_montserrat_14_german, 0);
        lv_obj_center(s_rtr_btn_lbl[i]);
        s_rtr_btn[i] = btn;
        x += rtr_w[i] + 8;
    }
    router_type_refresh();
}

/* ── Public API ─────────────────────────────────────────────── */

bool womo_settings_modal_is_open(void)
{
    return (s_overlay != NULL);
}

void womo_settings_modal_show(lv_obj_t *parent)
{
    if (s_overlay) {
        lv_obj_move_foreground(s_overlay);
        return;
    }

    womo_thresholds_get(&s_te);
    s_tud_cnt = 0;
    s_ap_selected_ssid[0] = '\0';
    s_ap_scan_in_progress = false;
    s_ap_connect_task = NULL;
    s_ruuvi_scan_in_progress = false;
    s_ruuvi_scan_result_count = 0;

    /* ── Overlay ──────────────────────────────────────────── */
    s_overlay = lv_obj_create(parent);
    lv_obj_set_size(s_overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(s_overlay, 0, 0);
    lv_obj_set_style_bg_color(s_overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_overlay, LV_OPA_50, 0);
    lv_obj_set_style_border_width(s_overlay, 0, 0);
    lv_obj_set_style_pad_all(s_overlay, 0, 0);
    lv_obj_clear_flag(s_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_overlay, overlay_click_cb, LV_EVENT_CLICKED, NULL);

    /* ── Panel ────────────────────────────────────────────── */
    s_panel = lv_obj_create(s_overlay);
    lv_obj_set_size(s_panel, MODAL_W, MODAL_H);
    lv_obj_align(s_panel, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(s_panel, lv_color_hex(0xF5F5F5), 0);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_panel, 12, 0);
    lv_obj_set_style_border_width(s_panel, 1, 0);
    lv_obj_set_style_border_color(s_panel, lv_color_hex(0xBBBBBB), 0);
    lv_obj_set_style_pad_all(s_panel, 0, 0);
    lv_obj_clear_flag(s_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_panel, LV_OBJ_FLAG_CLICKABLE);

    /* ── Kopfzeile ────────────────────────────────────────── */
    lv_obj_t *header = lv_obj_create(s_panel);
    lv_obj_set_size(header, MODAL_W, HDR_H);
    lv_obj_set_pos(header, 0, 0);
    lv_obj_set_style_bg_color(header, lv_color_hex(0x1565C0), 0);
    lv_obj_set_style_bg_opa(header, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(header, 0, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_pad_all(header, 0, 0);
    lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *title = lv_label_create(header);
    lv_label_set_text(title, womo_locale_get_string(STR_SETTINGS_TITLE));
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(title, lv_color_white(), 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, PAD, 0);
    s_title_lbl = title;
    lv_obj_add_flag(title, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(title, 10);
    lv_obj_add_event_cb(title, svc_title_event_cb, LV_EVENT_ALL, NULL);

    lv_obj_t *close_btn = lv_btn_create(header);
    lv_obj_set_size(close_btn, 36, 32);
    lv_obj_align(close_btn, LV_ALIGN_RIGHT_MID, -PAD, 0);
    lv_obj_set_style_bg_color(close_btn, lv_color_hex(0xC62828), 0);
    lv_obj_set_style_radius(close_btn, 4, 0);
    lv_obj_set_style_border_width(close_btn, 0, 0);
    lv_obj_set_style_pad_all(close_btn, 0, 0);
    lv_obj_add_event_cb(close_btn, close_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *close_lbl = lv_label_create(close_btn);
    lv_label_set_text(close_lbl, LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_color(close_lbl, lv_color_white(), 0);
    lv_obj_center(close_lbl);

    /* ── Tabview ──────────────────────────────────────────── */
    lv_obj_t *tabview = lv_tabview_create(s_panel);
    lv_tabview_set_tab_bar_position(tabview, LV_DIR_TOP);
    lv_tabview_set_tab_bar_size(tabview, TAB_BAR_H);
    lv_obj_set_pos(tabview, 0, HDR_H);
    lv_obj_set_size(tabview, MODAL_W, MODAL_H - HDR_H);
    lv_obj_set_style_bg_color(tabview, lv_color_hex(0xF5F5F5), 0);
    lv_obj_set_style_pad_all(tabview, 0, 0);
    lv_obj_clear_flag(tabview, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *tab_bar = lv_tabview_get_tab_bar(tabview);
    lv_obj_set_style_bg_color(tab_bar, lv_color_hex(0xE0E0E0), 0);
    lv_obj_set_style_bg_opa(tab_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(tab_bar, &lv_font_montserrat_14_german, 0);

    /* Reihenfolge = enum TAB_*, erster Tab (Grenzwerte) ist beim Öffnen aktiv */
    lv_obj_t *tab_thresh = lv_tabview_add_tab(tabview, womo_locale_get_string(STR_SET_TAB_THRESH));
    lv_obj_t *tab_sens   = lv_tabview_add_tab(tabview, womo_locale_get_string(STR_SET_TAB_SENSORS));
    lv_obj_t *tab_lte    = lv_tabview_add_tab(tabview, womo_locale_get_string(STR_SET_TAB_LTE));
    lv_obj_t *tab_ap     = lv_tabview_add_tab(tabview, womo_locale_get_string(STR_SET_TAB_AP));
    lv_obj_t *tab_sys    = lv_tabview_add_tab(tabview, womo_locale_get_string(STR_SET_TAB_SYSTEM));
    lv_obj_t *tab_sw     = lv_tabview_add_tab(tabview, womo_locale_get_string(STR_SET_TAB_SOFTWARE));

    s_tabview = tabview;  /* für Tab-Texte bei Sprachwechsel */

    build_tab_ap(tab_ap);
    build_tab_sensoren(tab_sens);
    build_tab_grenzwerte(tab_thresh);
    build_tab_lte(tab_lte);
    build_tab_system(tab_sys);
    build_tab_software(tab_sw);

    /* ── QWERTZ-Tastatur auf Overlay (für AP-Passwort) ────── */
    s_ap_keyboard = lv_keyboard_create(s_overlay);
    lv_obj_set_size(s_ap_keyboard, LV_PCT(90), 180);
    lv_obj_align(s_ap_keyboard, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_keyboard_set_textarea(s_ap_keyboard, NULL);
    lv_obj_add_flag(s_ap_keyboard, LV_OBJ_FLAG_HIDDEN);
    womo_keyboard_apply_qwertz(s_ap_keyboard);

    /* ── Locale-Callback einmalig registrieren ────────────── */
    if (!s_locale_cb_reg) {
        womo_locale_register_change_cb(settings_locale_cb);
        s_locale_cb_reg = true;
    }

    ESP_LOGI(TAG, "Einstellungs-Modal geöffnet");
}

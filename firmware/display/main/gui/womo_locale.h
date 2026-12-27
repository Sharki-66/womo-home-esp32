/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef WOMO_LOCALE_H
#define WOMO_LOCALE_H

#include <stdint.h>

// Supported locales
typedef enum {
    WOMO_LOCALE_DE = 0,  // German
    WOMO_LOCALE_EN = 1,  // English
    WOMO_LOCALE_MAX
} womo_locale_t;

// String IDs for all translatable strings
typedef enum {
    STR_TITLE,
    STR_MODE,
    STR_STATUS,
    STR_WIFI,
    STR_WIFI_DISCONNECTED,
    STR_TEMP,
    STR_HUMID,
    STR_PRESS,
    STR_GAS,
    STR_IMU,
    STR_WEIGHT,
    STR_BATTERY,
    STR_TANKS,
    STR_SENSOR_WAITING,
    STR_SENSOR_PACKETS,
    STR_SENSOR_TIMEOUT_LABEL,
    STR_SENSOR_TIMEOUT_SOURCE,
    STR_SENSOR_WAITING_HELLO,
    STR_SENSOR_INVALID_DATA,
    // Status values
    STR_STATUS_OK,
    STR_STATUS_WARNING,
    STR_STATUS_CRITICAL,
    STR_STATUS_ERROR,
    // Mode values
    STR_MODE_DAY,
    STR_MODE_NIGHT,
    STR_MODE_SUNRISE,
    STR_MODE_SUNSET,
    // Connectivity dialog
    STR_CONNECTIVITY_TITLE,
    STR_AP_SECTION_TITLE,
    STR_AP_STATUS_ACTIVE,
    STR_AP_STATUS_INACTIVE,
    STR_WIFI_SECTION_TITLE,
    STR_WIFI_ENABLE_SWITCH,
    STR_WIFI_SCAN_BUTTON,
    STR_WIFI_SCANNING_STATUS,
    STR_WIFI_SELECT_PLACEHOLDER,
    STR_WIFI_PASSWORD_LABEL,
    STR_WIFI_PASSWORD_PLACEHOLDER,
    STR_WIFI_NO_RESULTS,
    STR_WIFI_STATUS_CONNECTING,
    STR_WIFI_STATUS_DISCONNECTED,
    STR_WIFI_STATUS_ERROR,
    STR_WIFI_ACTION_NOT_AVAILABLE,
    STR_WIFI_CONNECT_BUTTON,
    STR_WIFI_CANCEL_BUTTON,
    STR_LTE_SECTION_TITLE,
    STR_LTE_ENABLE_SWITCH,
    STR_LTE_STATUS_WAITING,
    STR_LTE_STATUS_OFFLINE,
    STR_LTE_STATUS_DISABLING,
    STR_LTE_STATUS_ENABLING,
    STR_MODAL_CLOSE_BUTTON,
    // Gas bottle dialog
    STR_GAS_MODAL_TITLE_FRONT,
    STR_GAS_MODAL_TITLE_REAR,
    STR_GAS_MODAL_QUESTION,
    STR_GAS_MODAL_BTN_YES,
    STR_GAS_MODAL_BTN_NO,
    // Air value headings
    STR_AIR_OUTDOOR,
    STR_AIR_INDOOR,
    // Weekdays
    STR_WEEKDAY_SUN,
    STR_WEEKDAY_MON,
    STR_WEEKDAY_TUE,
    STR_WEEKDAY_WED,
    STR_WEEKDAY_THU,
    STR_WEEKDAY_FRI,
    STR_WEEKDAY_SAT,
    // Settings modal – threshold section
    STR_THRESH_TITLE,
    STR_THRESH_WARNING,
    STR_THRESH_GAS,
    STR_THRESH_FRESH,
    STR_THRESH_GREY,
    // Router LEDs modal
    STR_ROUTER_LEDS_TITLE,
    STR_ROUTER_LEDS_POWER_ON,
    STR_ROUTER_LEDS_POWER_OFF,
    STR_ROUTER_LEDS_WIFI_DISCONNECTED,
    STR_ROUTER_LEDS_LTE_OFFLINE,
    // Tank captions
    STR_TANK_FRESH,
    STR_TANK_GREY,
    STR_TANK_BLACK,
    STR_TANK_FRESH_PLACEHOLDER,
    // Gas bottle position labels
    STR_GAS_FRONT,
    STR_GAS_REAR,
    // Settings modal title
    STR_SETTINGS_TITLE,
    // Sound section in settings
    STR_SOUND_SECTION,
    STR_SOUND_TONES,
    STR_SOUND_TOUCH_CLICK,
    // Battery label
    STR_BATTERY_KFZ,
    // Forecast modal
    STR_FORECAST_TITLE,
    // Settings modal – Tabs
    STR_SET_TAB_AP,
    STR_SET_TAB_SENSORS,
    STR_SET_TAB_THRESH,
    STR_SET_TAB_SYSTEM,
    STR_SET_TAB_SOFTWARE,
    // Settings modal – System-Tab
    STR_ON,
    STR_OFF,
    STR_LANG_SECTION,
    STR_TIME_SECTION,
    STR_TIME_SOURCE,
    STR_TIME_LAST_SYNC,
    STR_TIME_RTC_BATT,
    STR_TIME_SRC_RTC,
    STR_TIME_SYNC_NEVER,
    STR_TIME_AGO_S,       // Format mit %lu
    STR_TIME_AGO_MIN,     // Format mit %lu
    STR_TIME_AGO_H,       // Format mit %lu
    STR_TIME_BATT_UNKNOWN,
    STR_TIME_BATT_LOW,
    STR_TIME_BATT_OK,
    STR_TIME_RTC_POWER_LOST,
    // Settings modal – Sensoren-Tab
    STR_SENS_RUUVI_SECTION,
    STR_SENS_GASBEE_SECTION,
    STR_SENS_TANKBEE_SECTION,
    STR_SENS_INDOOR,
    STR_SENS_OUTDOOR,
    STR_SENS_BOTTLE_A,
    STR_SENS_BOTTLE_B,
    STR_SENS_SCAN_BTN,
    STR_SENS_SETUP_BTN,
    // Unwetter-Auswertung (womo_weather_warn) – Bezeichnungen nach DWD
    STR_WARN_WIND_GUSTS,
    STR_WARN_WIND_STORM,
    STR_WARN_WIND_STORM_SEVERE,
    STR_WARN_WIND_HURRICANE_LIKE,
    STR_WARN_WIND_HURRICANE,
    STR_WARN_WIND_EXTREME,
    STR_WARN_RAIN_HEAVY,
    STR_WARN_RAIN_HEAVY_SEVERE,
    STR_WARN_RAIN_HEAVY_EXTREME,
    STR_WARN_RAIN_LONG,
    STR_WARN_RAIN_LONG_SEVERE,
    STR_WARN_RAIN_LONG_EXTREME,
    STR_WARN_SNOW_LIGHT,
    STR_WARN_SNOW,
    STR_WARN_SNOW_SEVERE,
    STR_WARN_SNOW_EXTREME,
    STR_WARN_THUNDER,
    STR_WARN_THUNDER_HAIL,
    STR_WARN_ICE,
    STR_WARN_ICE_GLAZE,
    STR_WARN_FROST,
    STR_WARN_FROST_SEVERE,
    STR_WARN_HEAT,
    STR_WARN_HEAT_EXTREME,
    STR_WARN_FMT_UPTO,       // Format: Name, Wert (%.0f), Einheit
    STR_WARN_FMT_SUM,        // Format: Name, Wert (%.0f), Einheit, Stunden (%u)
    STR_WARN_FMT_DOWNTO,     // Format: Name, Wert (%.0f)
    STR_WARN_FMT_FEELS,      // Format: Name, Wert (%.0f)
    // Unwetter – Anzeige (Forecast-Modal, Popup)
    STR_WARN_NONE,
    STR_WARN_HDR_ONE,        // Format: Anzahl (%u)
    STR_WARN_HDR_MANY,       // Format: Anzahl (%u)
    STR_WARN_MORE,           // Format: Anzahl (%u)
    STR_WARN_SOURCE,
    STR_WARN_POPUP_TITLE,
    STR_WARN_LOCATION,       // Format: Ortsname (%s)
    // Mobilfunk-Tarif (Einstellungs-Tab LTE, Fehlerliste)
    STR_SET_TAB_LTE,
    STR_TARIFF_SECTION,
    STR_TARIFF_LEAD,
    STR_TARIFF_VOLUME,
    STR_TARIFF_MANUAL,
    STR_TARIFF_PERIOD,
    STR_TARIFF_TODAY_BTN,
    STR_TARIFF_DAYS_FMT,
    STR_TARIFF_PERIOD_4W,
    STR_TARIFF_PERIOD_30D,
    STR_TARIFF_PERIOD_MONTH,
    STR_TARIFF_AUTO_FMT,
    STR_TARIFF_AUTO_NONE,
    STR_TARIFF_NEXT_FMT,
    STR_TARIFF_NEXT_EXPIRED,
    STR_TARIFF_NEXT_NONE,
    STR_TARIFF_SRC_SOON,
    STR_TARIFF_SRC_EXPIRED,
    STR_TARIFF_SRC_DATA,
    // Fehler-Stapel: Quellennamen (Reihenfolge wie sensor_err_src_t in main.c)
    STR_ERR_SRC_GAS,
    STR_ERR_SRC_FRESH,
    STR_ERR_SRC_GREY,
    STR_ERR_SRC_BAT,
    STR_ERR_SRC_LINK,
    STR_ERR_SRC_IAQ,
    STR_ERR_SRC_TARIFF,
    STR_ERR_SRC_DATA,
    STR_ERR_SRC_GASBEE,
    STR_ERR_SRC_TANKBEE,
    STR_TANKBEE_SRC_BATT_LOW,
    STR_ERR_SRC_PRESS,
    // Fehler-Stapel: Gründe (Statuszeile + Log)
    STR_ERR_SRC_TANK,
    STR_ERR_REASON_NO_DATA,
    STR_ERR_REASON_PCT,
    STR_ERR_REASON_GAS_PCT,
    STR_ERR_SRC_GASUSE,
    STR_ERR_REASON_GAS_SWITCH,
    STR_ERR_REASON_GAS_LEAK,
    // GasBee-Akku (Fehler-Stapel, Tab Sensoren, Einrichten-Assistent)
    STR_GASBEE_SRC_BATT_LOW,
    STR_GASBEE_SRC_COLD_CHARGE,
    STR_SENS_BATT_FMT,
    STR_SENS_BATT_UNKNOWN,
    STR_SENS_BATT_CHARGING,
    STR_GBW_COLD_HINT,
    // Tab Sensoren: Ruuvi, GasBee, Einrichten-Assistent
    STR_SENS_WIRED_PRIORITY,
    STR_SENS_NOT_CONFIGURED,
    STR_SENS_RUUVI_BATT_FMT,
    STR_SENS_RUUVI_SAVED,
    STR_SENS_RUUVI_PICK_IN,
    STR_SENS_RUUVI_PICK_OUT,
    STR_SENS_RUUVI_NO_PRESSURE,
    STR_SENS_RETRY_FMT,
    STR_SENS_TIMER_FAIL,
    STR_SENS_SB_UNREACHABLE,
    STR_SENS_SB_NO_ANSWER,
    STR_SENS_RUUVI_NONE,
    STR_SENS_RUUVI_FOUND_ONE,
    STR_SENS_RUUVI_FOUND_FMT,
    STR_SENS_SCAN_BUSY,
    STR_SENS_WIRED_NO_SCAN,
    STR_SENS_RUUVI_SEARCHING,
    STR_GASBEE_WIRED,
    STR_GASBEE_NOT_SET,
    STR_GASBEE_STATUS_FMT,
    STR_GASBEE_NOT_CAL,
    STR_GASBEE_USB,
    STR_GASBEE_NO_DATA,
    STR_GASBEE_REMOVED,
    STR_GASBEE_WIRED_NO_SETUP,
    STR_TANKBEE_NO_DATA,
    STR_TANKBEE_NO_SENSOR,
    STR_TANKBEE_NO_LEVEL,
    STR_TANKBEE_REMOVED,
    STR_TBW_TITLE_FMT,
    STR_TBW_SEARCH,
    STR_TBW_MULTI_USB,
    STR_TBW_NOT_FOUND,
    STR_TBW_FOUND_SAME_FMT,
    STR_TBW_FOUND_MOVE_FMT,
    STR_TBW_FOUND_NEW_FMT,
    STR_TBW_DONE_FMT,
    STR_TBW_CAL_HINT,
    STR_GBW_TITLE_FMT,
    STR_GBW_SEARCH_FMT,
    STR_GBW_MULTI_USB,
    STR_GBW_NOT_FOUND,
    STR_GBW_FOUND_SAME_FMT,
    STR_GBW_FOUND_MOVE_FMT,
    STR_GBW_FOUND_NEW_FMT,
    STR_GBW_CAL_ASK_DONE_FMT,
    STR_GBW_CAL_ASK_NEW_FMT,
    STR_GBW_ZERO,
    STR_GBW_ZERO_BUSY,
    STR_GBW_REF,
    STR_GBW_REF_RANGE_FMT,
    STR_GBW_REF_PLACEHOLDER,
    STR_GBW_REF_BUSY,
    STR_GBW_VERIFY,
    STR_GBW_DONE_FMT,
    STR_GBW_CAL_OK_FMT,
    STR_GBW_CAL_MISMATCH_FMT,
    STR_GBW_ZERO_FAIL_FMT,
    STR_GBW_REF_FAIL_FMT,
    STR_GBW_NOT_CONFIRMED,
    STR_GBW_ERR_NOT_CFG,
    STR_GBW_ERR_REJECTED,
    STR_GBW_ERR_BUSY,
    STR_GBW_ERR_NO_CONN,
    STR_GBW_ERR_FAILED,
    STR_GBW_BTN_CANCEL,
    STR_GBW_BTN_AGAIN,
    STR_GBW_BTN_CLOSE,
    STR_GBW_BTN_CALIBRATE,
    STR_GBW_BTN_DONE,
    STR_GBW_BTN_APPLY,
    STR_GBW_BTN_LATER,
    STR_GBW_BTN_NEXT,
    STR_GBW_BTN_REPEAT,
    STR_GBW_BTN_OK,
    // Einstellungen > AP: Wechsel des ESP32-WLANs
    STR_AP_SB_SENDING,
    STR_AP_CONNECTING_FMT,
    STR_AP_CONNECTED_FMT,
    STR_AP_CONNECT_FAIL_FMT,
    STR_AP_SB_NO_ACK,
    STR_AP_SB_REJECTED,
    STR_AP_SB_CONNECTED_FMT,
    STR_AP_SB_TRIAL,
    STR_AP_SB_OFFLINE,
    STR_AP_SB_NO_DATA,
    STR_AP_OPEN_NOT_ALLOWED,
    STR_AP_SCAN_OPEN_SUFFIX,
    STR_AP_PASS_TOO_SHORT_FMT,
    STR_AP_PWCHK_TITLE_FMT,
    STR_AP_PWCHK_HINT,
    STR_AP_PWCHK_WRONG_FMT,
    STR_AP_PWCHK_LOCKED_FMT,
    STR_AP_PWCHK_UNLOCKED,
    STR_AP_PWCHK_CONFIRM,
    STR_AP_PWCHK_CANCEL,
    STR_AP_PWCHK_PLACEHOLDER,
    // Einstellungen > System: ESP-NOW-Kopplung
    STR_PAIR_SECTION,
    STR_PAIR_BTN,
    STR_PAIR_PAIRED_FMT,
    STR_PAIR_ACTIVE_FMT,
    STR_PAIR_NONE,
    STR_PAIR_HINT,
    // Einstellungen: Servicebereich (Titel 5 s drücken + Service-PIN)
    STR_SVC_TAB,
    STR_SVC_PIN_TITLE,
    STR_SVC_PIN_HINT,
    STR_SVC_PIN_PLACEHOLDER,
    STR_SVC_PIN_WRONG_FMT,
    // Einstellungen > System: Display
    STR_DISP_SECTION,
    STR_DISP_AUTO_OFF,
    STR_DISP_AUTO_OFF_FMT,
    STR_DISP_WAKE,
    STR_DISP_WAKE_NEVER,
    STR_DISP_WAKE_ALARM,
    STR_DISP_WAKE_ALL,
    STR_DISP_QUIET,
    STR_DISP_SHORE,
    // Meldungsprotokoll (langer Druck auf die Statuszeile)
    STR_SENS_RUUVI_TH,
    STR_SENS_RUUVI_THP,
    STR_EVT_TITLE,
    STR_EVT_CLEAR,
    STR_EVT_CLEAR_CONFIRM,
    STR_EVT_YES,
    STR_EVT_NO,
    STR_EVT_EMPTY,
    STR_EVT_NO_SD,
    STR_EVT_WARN,
    STR_EVT_ALARM,
    STR_EVT_ACK,
    STR_EVT_OK,
    STR_EVT_BOOT_FMT,
    STR_EVT_UPTIME_FMT,
    STR_SW_SECTION,
    STR_SW_DISPLAY,
    STR_SW_SENSORBOARD,
    STR_SW_LATEST,
    STR_SW_UNKNOWN,
    STR_SW_NO_DATA,
    STR_SW_CHECK,
    STR_SW_INSTALL,
    STR_SW_INSTALL_CONFIRM,
    STR_SW_UP_TO_DATE,
    STR_SW_AVAILABLE_FMT,
    STR_SW_CHECKING,
    STR_SW_SB_FMT,
    STR_SW_SB_RESTART,
    STR_SW_DISP_FMT,
    STR_SW_DONE_RESTART,
    STR_SW_DONE,
    STR_SW_ERR_CHECK,
    STR_SW_ERR_SB_LINK,
    STR_SW_ERR_SB_FMT,
    STR_SW_ERR_SB_TIMEOUT,
    STR_SW_ERR_VERIFY,
    STR_SW_ERR_NO_MEM,
    STR_SW_HINT,
    STR_SW_DISP_DARK,
    STR_SW_ERR_NO_WIFI,
    STR_SW_ERR_TIME,
    STR_SW_ERR_DOWNLOAD_FMT,
    STR_SW_RST_FMT,
    STR_SW_RST_POWERON,
    STR_SW_RST_SLEEP,
    STR_SW_RST_SW,
    STR_SW_RST_PANIC,
    STR_SW_RST_WDT,
    STR_SW_RST_BROWNOUT,
    STR_SW_RST_EXT,
    // Router-Typ (Einstellungen > AP) und Hinweise ohne RUTX11
    STR_ROUTER_SECTION,
    STR_ROUTER_TYPE_RUTX11,
    STR_ROUTER_TYPE_NONE,
    STR_ROUTER_NONE_HINT,
    STR_LTE_NO_ROUTER,
    // Standort von Hand (Wetter-Modal, Ortssuche Open-Meteo)
    STR_PLACE_TITLE,
    STR_PLACE_PLACEHOLDER,
    STR_PLACE_SEARCH,
    STR_PLACE_SEARCHING,
    STR_PLACE_NONE_FOUND,
    STR_PLACE_ERROR,
    STR_PLACE_NO_WIFI,
    STR_PLACE_SELECT,
    STR_PLACE_CURRENT_FMT,
    STR_PLACE_CURRENT_NONE,
    STR_PLACE_CLEAR,
    STR_PLACE_HINT,
    // AP-Tab: Rückfrage, wenn das Sensorboard die WLAN-Daten nicht quittiert
    STR_AP_SB_CONFIRM_TITLE,
    STR_AP_SB_CONFIRM_TEXT,
    STR_AP_SB_CONFIRM_SWITCH,
    STR_AP_SB_CONFIRM_CANCEL,
    STR_AP_SB_CANCELLED,
    STR_AP_FALLBACK_FMT,
    // Innenluft als Text (IAQ-Stufen)
    STR_AIR_TEXT_FMT,
    STR_AIR_Q_VERY_GOOD,
    STR_AIR_Q_GOOD,
    STR_AIR_Q_MODERATE,
    STR_AIR_Q_POOR,
    STR_AIR_Q_VERY_POOR,
    STR_AIR_Q_CALIB,
    STR_AIR_Q_NONE,
    STR_AIR_ACC_FMT,      // „Kal. %u/3“ – BSEC-IAQ-Genauigkeit (Innenluft, Vollansicht)
    STR_AIR_ACC_NONE,     // „Kal. -“
    // Max value
    STR_MAX
} womo_string_id_t;

/**
 * @brief Initialize locale system
 */
void womo_locale_init(void);

/**
 * @brief Set current locale
 * @param locale Locale to set (DE or EN)
 */
void womo_locale_set(womo_locale_t locale);

/**
 * @brief Get current locale
 * @return Current locale
 */
womo_locale_t womo_locale_get(void);

/**
 * @brief Get string for current locale
 * @param str_id String ID
 * @return Pointer to string (never NULL)
 */
const char* womo_locale_get_string(womo_string_id_t str_id);

/**
 * @brief Get weekday string for current locale
 * @param day Day of week (0=Sunday, 1=Monday, ...)
 * @return Pointer to string (never NULL)
 */
const char* womo_locale_get_weekday(uint8_t day);

/**
 * @brief Register a callback that is called whenever the locale changes.
 *        Maximum 4 callbacks can be registered.
 * @param cb Callback function (must not be NULL)
 */
void womo_locale_register_change_cb(void (*cb)(void));

#endif // WOMO_LOCALE_H

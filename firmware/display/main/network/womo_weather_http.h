/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef WOMO_WEATHER_HTTP_H
#define WOMO_WEATHER_HTTP_H

#include "esp_err.h"
#include "womo_weather_warn.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Parsed weather data from Open-Meteo current API.
 */
typedef struct {
    bool valid;                 ///< True when the HTTP request and JSON parse succeeded
    int weather_id;             ///< WMO weather code from Open-Meteo (e.g. 0, 3, 61, 95)
    bool is_night;              ///< True when API reports is_day == 0
    float temperature_c;        ///< Current temperature in °C
    float feels_like_c;         ///< Not provided by Open-Meteo (kept for compatibility, set 0)
    float pressure_hpa;         ///< Atmospheric pressure in hPa (pressure_msl)
    float humidity_percent;     ///< Relative humidity in % (relative_humidity_2m)
    float wind_speed_ms;        ///< Wind speed in m/s (wind_speed_10m)
    char description[48];       ///< Short text derived from WMO code (ASCII)
} womo_weather_http_data_t;

#define WOMO_FORECAST_DAYS 5

/**
 * @brief One day of daily forecast data from Open-Meteo.
 */
typedef struct {
    bool  valid;
    char  date[11];          ///< ISO date "YYYY-MM-DD"
    int   weather_code;      ///< WMO code for the day
    float temp_max_c;        ///< Max temperature in °C
    float temp_min_c;        ///< Min temperature in °C
    float precip_mm;         ///< Precipitation sum in mm
    int   rain_prob_pct;     ///< Max precipitation probability 0–100 %
    float wind_max_ms;       ///< Max wind speed in m/s
    float sunshine_h;        ///< Sunshine duration in hours
} womo_weather_forecast_day_t;

/**
 * @brief 5-day forecast result.
 */
typedef struct {
    bool valid;
    womo_weather_forecast_day_t day[WOMO_FORECAST_DAYS];
} womo_weather_forecast_t;

typedef void (*womo_weather_http_callback_t)(const womo_weather_http_data_t *data, void *user_data);

/** Callback invoked when the 5-day forecast has been updated. */
typedef void (*womo_weather_forecast_callback_t)(const womo_weather_forecast_t *forecast, void *user_data);

/**
 * @brief Start periodic weather updates from Open-Meteo.
 *
 * Requires Wi-Fi to be connected. Configuration values (coordinates,
 * refresh interval) are read from sdkconfig (menuconfig).
 *
 * @param callback Function invoked on every successful update (may be NULL).
 * @param user_data Opaque pointer forwarded to the callback.
 * @return ESP_OK on success, ESP_ERR_INVALID_STATE if already running,
 *         or ESP_ERR_INVALID_ARG when mandatory configuration is missing.
 */
esp_err_t womo_weather_http_start(womo_weather_http_callback_t callback, void *user_data);

/**
 * @brief Stop the periodic weather update task.
 */
esp_err_t womo_weather_http_stop(void);

/**
 * @brief Returns true when the weather update task is active.
 */
bool womo_weather_http_is_running(void);

/**
 * @brief Update the GPS coordinates used for weather queries.
 *
 * Call this whenever a valid GPS fix is obtained. The next weather
 * fetch will use these coordinates instead of the default (Rodgau).
 * Thread-safe (called from router_poll_task, consumed by weather task).
 *
 * @param lat  Latitude  in decimal degrees
 * @param lon  Longitude in decimal degrees
 */
void womo_weather_http_set_location(double lat, double lon);

/**
 * @brief Position, die auch das Wetter nutzt (Live-GPS > Standort von Hand >
 * letzte GPS-Position aus NVS).
 *
 * Liest beim ersten Aufruf das NVS – nur aus Task mit internem Stack aufrufen
 * (LVGL-Task).
 *
 * @return false, wenn keine Position bekannt ist.
 */
bool womo_weather_http_get_position(double *lat, double *lon);

/**
 * @brief Standort von Hand (womo_place) setzen oder löschen (valid=false).
 *
 * Rangfolge der Position: Live-GPS (womo_weather_http_set_location) >
 * Standort von Hand > letzte GPS-Position aus NVS. Ändert sich die genutzte
 * Position, wird sofort neu abgerufen. Thread-safe.
 */
void womo_weather_http_set_manual_location(bool valid, double lat, double lon);

/**
 * @brief Live-GPS verwerfen (Router-Typ „kein Router“): ab jetzt gilt der
 * Standort von Hand bzw. die NVS-Position.
 */
void womo_weather_http_clear_live(void);

/**
 * @brief Vorgemerkte Position ins NVS schreiben (nur bei Bewegung > ~550 m).
 * Nur aus Task mit internem Stack aufrufen (LVGL-Task, ui_update_timer_cb).
 */
void womo_weather_http_flush(void);

/**
 * @brief Register a callback for 5-day forecast updates.
 *
 * Must be called before or after womo_weather_http_start(); the callback
 * is invoked from the weather task every time a successful daily fetch
 * completes.
 */
void womo_weather_http_set_forecast_callback(womo_weather_forecast_callback_t cb, void *user_data);

/**
 * @brief Callback für die eigene Unwetter-Auswertung registrieren.
 *
 * Wird nach jedem erfolgreichen Abruf aus dem Wetter-Task aufgerufen
 * (auch ohne Warnungen, dann count == 0). Auswertung siehe womo_weather_warn.h.
 */
void womo_weather_http_set_warn_callback(womo_weather_warn_cb_t cb, void *user_data);

#ifdef __cplusplus
}
#endif

#endif // WOMO_WEATHER_HTTP_H

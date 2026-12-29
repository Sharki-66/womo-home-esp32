/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

/*
 * WoMoHome Display Firmware – Zentrale Konfiguration
 * ESP32-S3-Touch-LCD-7 (Waveshare)
 *
 * ====================================================================================
 * Log-Level Konfiguration (ESP_LOG_NONE/ERROR/WARN/INFO/DEBUG/VERBOSE)
 * Hier zentral je Modul einstellen, ohne Code zu ändern.
 * ====================================================================================
 */

// ── Kern ────────────────────────────────────────────────────────────────────────────
#define LOG_LEVEL_MAIN           ESP_LOG_INFO   // main.c (womo_main) – vorübergehend INFO für Hardware-Tests (2026-10-26)
#define LOG_LEVEL_UI             ESP_LOG_WARN   // ui/main.c (WaveShare_7_UI)

// ── Hardware / Treiber ───────────────────────────────────────────────────────────────
#define LOG_LEVEL_LVGL_PORT      ESP_LOG_WARN   // hardware/lvgl_port.c
#define LOG_LEVEL_DISPLAY_HW     ESP_LOG_WARN   // hardware/waveshare_rgb_lcd_port.c
#define LOG_LEVEL_POWER          ESP_LOG_INFO   // hardware/womo_power.c (Eco-Wechsel, zum Messen)

// ── Sensorboard-Link (ESP-NOW) ────────────────────────────────────────────────────────────────────────────
#define LOG_LEVEL_SENSORBOARD          ESP_LOG_WARN   // sensorboard/womo_sensorboard.c

// ── Netzwerk ─────────────────────────────────────────────────────────────────────────
#define LOG_LEVEL_WIFI           ESP_LOG_WARN   // network/womo_wifi.c + ESP-IDF Netz (WLAN-Treiber "wifi", esp_netif etc.)
#define LOG_LEVEL_WEATHER_HTTP   ESP_LOG_WARN   // network/womo_weather_http.c
#define LOG_LEVEL_WEATHER_WARN   ESP_LOG_WARN   // network/womo_weather_warn.c
#define LOG_LEVEL_GEOCODE        ESP_LOG_WARN   // network/womo_geocode.c
#define LOG_LEVEL_ROUTER_UCI     ESP_LOG_WARN   // network/womo_router_uci.c
#define LOG_LEVEL_HTTP_MUTEX     ESP_LOG_WARN   // network/womo_http_mutex.c
#define LOG_LEVEL_BUZZER_HTTP    ESP_LOG_WARN   // network/womo_buzzer_http.c

// ── Speicher ─────────────────────────────────────────────────────────────────────────
#define LOG_LEVEL_SD             ESP_LOG_WARN   // storage/womo_sd.c

// ── Zeit ─────────────────────────────────────────────────────────────────────────────
#define LOG_LEVEL_TIME           ESP_LOG_WARN   // time/womo_time.c
#define LOG_LEVEL_SUN_CALC       ESP_LOG_WARN   // time/womo_sun_calc.c

// ── GUI / Theme ──────────────────────────────────────────────────────────────────────
#define LOG_LEVEL_THEME          ESP_LOG_WARN   // gui/womo_theme.c
#define LOG_LEVEL_WEATHER_WIDGET ESP_LOG_WARN   // gui/womo_weather.c
#define LOG_LEVEL_BATTERY        ESP_LOG_WARN   // gui/womo_battery.c
#define LOG_LEVEL_TANK           ESP_LOG_WARN   // gui/womo_tank.c
#define LOG_LEVEL_GAS            ESP_LOG_WARN   // gui/womo_gas_bottle.c
#define LOG_LEVEL_THRESHOLDS     ESP_LOG_WARN   // gui/womo_thresholds.c
#define LOG_LEVEL_FONTS          ESP_LOG_WARN   // gui/womo_fonts_german.c
#define LOG_LEVEL_FORECAST_MODAL ESP_LOG_WARN   // gui/womo_forecast_modal.c
#define LOG_LEVEL_CONN_MODAL     ESP_LOG_WARN   // gui/womo_connectivity_modal.c
#define LOG_LEVEL_SETTINGS_MODAL ESP_LOG_INFO   // gui/womo_settings_modal.c – vorübergehend INFO für Hardware-Tests (2026-10-26)
#define LOG_LEVEL_ROUTER_LEDS    ESP_LOG_WARN   // gui/womo_router_leds_modal.c

// ====================================================================================
// Buzzer – Piezo on Display-Board
// GPIO6: als ADC herausgeführt, keine andere Funktion → Piezo anschließen
// ====================================================================================
#define DISPLAY_BUZZER_GPIO          6
#define DISPLAY_BUZZER_LEDC_MODE     LEDC_LOW_SPEED_MODE
#define DISPLAY_BUZZER_LEDC_TIMER    LEDC_TIMER_0
#define DISPLAY_BUZZER_LEDC_CHANNEL  LEDC_CHANNEL_0
#define DISPLAY_BUZZER_LEDC_BITS     LEDC_TIMER_10_BIT
#define DISPLAY_BUZZER_DUTY          (512)   /* 50% duty bei 10-Bit */

// Optionales Live-Sound-Studio via HTTP API + SPIFFS-Seite
// 1 = aktiv, 0 = vollständig auskompiliert
#define WOMO_ENABLE_BUZZER_STUDIO_HTTP 0

// VORÜBERGEHEND (2026-12-29): Gewichte/Gasstatus nach /sdcard/logs/gas.csv, siehe
// storage/womo_gas_log.h. Nach der Auswertung samt Modul entfernen.
#define WOMO_ENABLE_GAS_LOG            1

// ====================================================================================
// Material Symbols Icons – UTF-8-kodierte Codepoints für runde Buttons
// Font: lv_font_material_16.c (MaterialSymbolsOutlined.ttf, 16 px)
// ====================================================================================
#define ICON_BOLT                "\xEE\x90\xB0"   // U+E430 bolt
#define ICON_MUSIC_NOTE          "\xEE\x90\x85"   // U+E405 music_note          → Multimedia-Button
#define ICON_LIGHTBULB           "\xEE\xBF\xB8"   // U+EFF8 lightbulb_circle
#define ICON_SETTINGS            "\xEE\xA2\xB8"   // U+E8B8 settings            → Einstellungen-Button
#define ICON_GPS_FIXED           "\xEE\xA2\x8E"   // U+E88E gps_fixed
#define ICON_NEAR_ME             "\xEE\x95\xA9"   // U+E569 near_me
#define ICON_MY_LOCATION         "\xEE\x95\x9C"   // U+E55C my_location         → GPS-Button
#define ICON_POWER_SETTINGS_NEW  "\xEE\xA2\xAC"   // U+E8AC power_settings_new  → 12V-Button
#define ICON_LIGHT_OFF           "\xEE\xA6\xB8"   // U+E9B8 light_off           → Backlight-Button
#define ICON_ELECTRIC_BOLT       "\xEE\xA8\x8B"   // U+EA0B electric_bolt       → Landstrom-Anzeige
#define ICON_CHARGER             "\xEE\x8A\xAE"   // U+E2AE charger             → Landstrom-Lader

// ====================================================================================
// Hintergrundbild
// Das Ducato-Bild ist als kompaktes A8-Asset in die Firmware eingebettet.
// Tag/Nacht wird nur per Recolor umgeschaltet, kein SD-Zugriff und kein
// zweiter dekodierter Framebuffer in PSRAM.
// Logo: transparentes PNG auf SD-Karte, wird optional über das Bild gelegt.
// ====================================================================================
#define WOMO_BG_IMAGE_DAY_COLOR    0xFFFFFF
#define WOMO_BG_IMAGE_NIGHT_COLOR  0x9CA3AF
#define WOMO_LOGO_IMAGE            "/sdcard/images/Malibu-Logo.png"

// ====================================================================================
// Screenshot
// Long-Press (400 ms) auf einen unsichtbaren Hotspot oben rechts speichert BMP auf SD-Card.
// Der Hotspot liegt auf lv_layer_top() über allen Modals (screenshot_hotspot_create in main.c).
// In der Ecke liegen nur Labels ohne Touch-Funktion; bei offenem Modal deckt er dort
// das Overlay ab (Klick in die Ecke schließt das Modal dann nicht).
// Pfad:    /sdcard/screenshots/screen_JJJJMMTT_HHMMSS.bmp, existiert er schon → _1, _2 …
//          (nie überschreiben). ~1,1 MB pro Bild (800×480, 24 Bit).
// Stack:   PSRAM (MALLOC_CAP_SPIRAM), 32 KiB  – FAT-I/O
// Methode: Liest Frame-Buffer direkt (RGB565, existiert bereits im PSRAM) und
//          schreibt ihn ohne Zwischenpuffer als BMP. Kein lv_snapshot, kein lodepng.
// 1 = aktiv, 0 = vollständig auskompiliert
// ====================================================================================
#define WOMO_ENABLE_SCREENSHOT        0
#define WOMO_SCREENSHOT_DIR           "/sdcard/screenshots"
#define WOMO_SCREENSHOT_STACK_SIZE    (32768)
#define WOMO_SCREENSHOT_TASK_PRIORITY (3)
#define WOMO_SCREENSHOT_HOTSPOT_SIZE  (60)   // Kantenlänge Hotspot oben rechts in px
#define WOMO_SCREENSHOT_MAX_SUFFIX    (99)   // max. _1 … _99 je Sekunde

// ====================================================================================
// Strom sparen bei dunklem Hintergrundlicht (hardware/womo_power.c)
// Messung 2026-10-26 (INA226, Einheit Display + Sensorboard): normal 3,3 W,
// Hintergrundlicht aus 1,8 W, davon Sensorboard 0,7 W → Display dunkel ≈ 1,1 W.
// Mit Eco (8 MHz Pixeltakt + DFS 80–240 MHz): Hintergrundlicht aus 1,5 W gesamt
// → Display dunkel ≈ 0,8 W (Messung 2026-10-26).
// Pixeltakt: ST7262-Datenblatt nennt 23–27 MHz, wir laufen bereits mit 16 MHz.
// Wie weit es tiefer geht, ist nur am Gerät zu prüfen (Bild nach dem Aufwachen!).
// 16 MHz ≈ 39 Bilder/s, 8 MHz ≈ 20, 4 MHz ≈ 10 (820 × 500 Takte pro Bild).
// WOMO_PM_DFS_ENABLE 1 braucht CONFIG_PM_ENABLE=y; 0 = nur Pixeltakt (zum Messen).
// ====================================================================================
#define WOMO_ECO_PCLK_HZ              (8 * 1000 * 1000)
#define WOMO_PM_DFS_ENABLE            1
#define WOMO_PM_CPU_MAX_MHZ           240
#define WOMO_PM_CPU_MIN_MHZ           80

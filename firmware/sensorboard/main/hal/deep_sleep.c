/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

#include "deep_sleep.h"
#include "sensor_config.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "driver/touch_pad.h"
#include "sensors/hx711_sensor.h"
#include "sensors/bno055_sensor.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <inttypes.h>

static const char *TAG = "deep_sleep";

#define WAKEUP_TOUCH_PAD  TOUCH_PAD_NUM6

/* Initiale Baseline (einmalig beim Boot gespeichert). */
static uint32_t s_initial_benchmark = 0;
static uint32_t s_threshold         = 0;


esp_err_t deep_sleep_init(void)
{
    ESP_ERROR_CHECK(touch_pad_init());
    touch_pad_set_voltage(TOUCH_HVOLT_2V7, TOUCH_LVOLT_0V5, TOUCH_HVOLT_ATTEN_1V);
    ESP_ERROR_CHECK(touch_pad_config(WAKEUP_TOUCH_PAD));

    touch_filter_config_t filter_cfg = {
        .mode         = TOUCH_PAD_FILTER_IIR_16,
        .debounce_cnt = 1,
        .noise_thr    = 0,
        .jitter_step  = 4,
        .smh_lvl      = TOUCH_PAD_SMOOTH_IIR_2,
    };
    touch_pad_filter_set_config(&filter_cfg);
    touch_pad_filter_enable();

    touch_pad_set_fsm_mode(TOUCH_FSM_MODE_TIMER);
    touch_pad_fsm_start();

    vTaskDelay(pdMS_TO_TICKS(500));

    /* Rohwert als Baseline verwenden — der Hardware-Filter (smooth/benchmark)
     * liefert auf diesem ESP32-S3 0x3FFFFF. Rohwert ist stabil (~16000). */
    touch_pad_read_raw_data(WAKEUP_TOUCH_PAD, &s_initial_benchmark);
    s_threshold = s_initial_benchmark * SENSOR_WAKEUP_TOUCH_THRESHOLD_PCT / 100;
    touch_pad_set_thresh(WAKEUP_TOUCH_PAD, s_threshold);

    ESP_LOGI(TAG, "Touch bereit: GPIO%d, Baseline=%" PRIu32 ", Schwelle=+%" PRIu32,
             SENSOR_WAKEUP_GPIO, s_initial_benchmark, s_threshold);
    return ESP_OK;
}

static void touch_monitor_task(void *arg)
{
    (void)arg;
    ESP_LOGI(TAG, "Touch-Monitor aktiv (GPIO%d).", SENSOR_WAKEUP_GPIO);

    bool was_touched = false;
    uint32_t log_count = 0;

    while (true) {
        uint32_t raw = 0;
        touch_pad_read_raw_data(WAKEUP_TOUCH_PAD, &raw);

        int32_t delta = (int32_t)raw - (int32_t)s_initial_benchmark;
        bool touched  = (delta > (int32_t)s_threshold);

        /* Alle 5 s Diagnose-Log (50 × 100 ms) */
        if (++log_count >= 50) {
            ESP_LOGI(TAG, "Touch-Diag: roh=%" PRIu32 " baseline=%" PRIu32
                     " delta=%" PRId32 " schwelle=+%" PRIu32 " touched=%d",
                     raw, s_initial_benchmark, delta, s_threshold, (int)touched);
            log_count = 0;
        }

        if (touched && !was_touched) {
            ESP_LOGW(TAG, "<<< TOUCH! >>> GPIO%d | roh=%" PRIu32
                     " delta=+%" PRId32 " schwelle=+%" PRIu32,
                     SENSOR_WAKEUP_GPIO, raw, delta, s_threshold);
        }
        was_touched = touched;

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void deep_sleep_start_monitor(void)
{
    xTaskCreate(touch_monitor_task, "touch_mon", 3072, NULL, 3, NULL);
}

bool deep_sleep_wakeup_by_touch(void)
{
    return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TOUCHPAD;
}

bool deep_sleep_is_cold_boot(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON:
    case ESP_RST_BROWNOUT:      /* wach weiterlaufen würde bei schwacher Versorgung in eine Schleife führen */
    case ESP_RST_UNKNOWN:
        return true;
    case ESP_RST_DEEPSLEEP:
        return !deep_sleep_wakeup_by_touch();
    default:                    /* SW (OTA), PANIC, *_WDT, EXT, USB, JTAG, SDIO, CPU_LOCKUP … */
        return false;
    }
}

const char *deep_sleep_reset_reason_code(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "poweron";
    case ESP_RST_EXT:       return "ext";
    case ESP_RST_SW:        return "sw";
    case ESP_RST_PANIC:     return "panic";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:       return "wdt";
    case ESP_RST_DEEPSLEEP: return "sleep";
    case ESP_RST_BROWNOUT:  return "brownout";
    case ESP_RST_USB:       return "usb";
    default:                return "other";
    }
}

void deep_sleep_enter_cold(void)
{
    ESP_LOGI(TAG, "Cold Boot → Deep Sleep. Touch auf GPIO%d weckt das System.", SENSOR_WAKEUP_GPIO);

    /* Display AUS: GPIO7 LOW + RTC Hold */
    rtc_gpio_init(SENSOR_DISPLAY_PWR_GPIO);
    rtc_gpio_set_direction(SENSOR_DISPLAY_PWR_GPIO, RTC_GPIO_MODE_OUTPUT_ONLY);
    rtc_gpio_set_level(SENSOR_DISPLAY_PWR_GPIO, 0);
    rtc_gpio_pulldown_dis(SENSOR_DISPLAY_PWR_GPIO);
    rtc_gpio_pullup_dis(SENSOR_DISPLAY_PWR_GPIO);
    rtc_gpio_hold_en(SENSOR_DISPLAY_PWR_GPIO);

    /* 12V Bordnetz: kein Puls (bistabiles Relais, Zustand unbekannt) — nur LOW einfrieren */
    gpio_set_direction(SENSOR_PWR_12V_ON_GPIO,  GPIO_MODE_OUTPUT);
    gpio_set_direction(SENSOR_PWR_12V_OFF_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(SENSOR_PWR_12V_ON_GPIO,  0);
    gpio_set_level(SENSOR_PWR_12V_OFF_GPIO, 0);
    gpio_hold_en(SENSOR_PWR_12V_ON_GPIO);
    gpio_hold_en(SENSOR_PWR_12V_OFF_GPIO);

    /* Multimedia (Radio) AUS. Kein Hold: einfaches N-MOSFET-Gate, kein
     * bistabiles Relais – ein kurzer Floating-Glitch beim Schlafen hat keine
     * dauerhafte Wirkung, wird beim nächsten Boot ohnehin neu auf LOW gesetzt. */
    gpio_set_direction(SENSOR_MULTIMEDIA_PWR_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(SENSOR_MULTIMEDIA_PWR_GPIO, 0);

    /* Licht/Pumpe AUS. Firmware-Ansteuerung noch nicht implementiert (Pin-
     * Reservierung), aber sicherer Ruhezustand schon beim Schlafen/Boot nötig.
     * Gleiches Prinzip wie Multimedia: kein Hold nötig. */
    gpio_set_direction(SENSOR_LIGHT_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(SENSOR_LIGHT_GPIO, 0);
    gpio_set_direction(SENSOR_PUMP_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(SENSOR_PUMP_GPIO, 0);

    /* RS485-DE / Legacy GPIO LOW. Kein Hold: seit ESP-NOW-Migration liest/
     * schreibt niemand mehr auf diesem Bus, Floating hat keine Wirkung mehr. */
    gpio_set_direction(SENSOR_ESPNOW_DE_LEGACY_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(SENSOR_ESPNOW_DE_LEGACY_GPIO, 0);

    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
    esp_sleep_enable_touchpad_wakeup();
    esp_deep_sleep_start();
    /* Kehrt nicht zurück */
}

void deep_sleep_enter(void)
{
    ESP_LOGI(TAG, "Deep Sleep. Touch-Wakeup auf GPIO%d (HW, Schwelle=+%" PRIu32 ").",
             SENSOR_WAKEUP_GPIO, s_threshold);

    /* ── Peripherie abschalten ─────────────────────────────────────── */

    /* Display 5V abschalten: GPIO7 LOW → Q5 (2N7002) sperrt → R21 zieht Q4-Gate auf 5V → AUS.
     * LOW im RTC-Hold einfrieren, damit Display auch im Deep Sleep aus bleibt. */
    rtc_gpio_init(SENSOR_DISPLAY_PWR_GPIO);
    rtc_gpio_set_direction(SENSOR_DISPLAY_PWR_GPIO, RTC_GPIO_MODE_OUTPUT_ONLY);
    rtc_gpio_set_level(SENSOR_DISPLAY_PWR_GPIO, 0);
    rtc_gpio_pulldown_dis(SENSOR_DISPLAY_PWR_GPIO);
    rtc_gpio_pullup_dis(SENSOR_DISPLAY_PWR_GPIO);
    rtc_gpio_hold_en(SENSOR_DISPLAY_PWR_GPIO);
    ESP_LOGI(TAG, "Display 5V AUS: GPIO%d → RTC OUTPUT LOW + Hold (Q5 sperrt)", SENSOR_DISPLAY_PWR_GPIO);

    /* HX711: Power-Down (SCK HIGH > 60 µs → ~0,1 µA statt 1,5 mA) */
    hx711_app_sleep();

    /* BNO055: Suspend-Modus (~0,2 µA statt 12,3 mA) */
    bno055_app_sleep();

    /* 12V Bordnetz AUS: bistabiles Relais – Puls SENSOR_PWR_12V_PULSE_MS auf GPIO12, dann LOW */
    gpio_set_direction(SENSOR_PWR_12V_OFF_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_direction(SENSOR_PWR_12V_ON_GPIO,  GPIO_MODE_OUTPUT);
    gpio_set_level(SENSOR_PWR_12V_ON_GPIO,  0);   /* sicher LOW */
    gpio_set_level(SENSOR_PWR_12V_OFF_GPIO, 1);   /* AUS-Puls starten */
    vTaskDelay(pdMS_TO_TICKS(SENSOR_PWR_12V_PULSE_MS));  /* Puls */
    gpio_set_level(SENSOR_PWR_12V_OFF_GPIO, 0);   /* Puls beenden → LOW */
    gpio_hold_en(SENSOR_PWR_12V_ON_GPIO);         /* LOW einfrieren im Sleep */
    gpio_hold_en(SENSOR_PWR_12V_OFF_GPIO);
    ESP_LOGI(TAG, "LBE 12V AUS (GPIO%d Puls %d ms abgeschlossen)",
             SENSOR_PWR_12V_OFF_GPIO, SENSOR_PWR_12V_PULSE_MS);

    /* Multimedia (Radio) abschalten. Kein Hold: einfaches N-MOSFET-Gate, kein
     * bistabiles Relais – ein kurzer Floating-Glitch beim Schlafen hat keine
     * dauerhafte Wirkung, wird beim nächsten Boot ohnehin neu auf LOW gesetzt. */
    gpio_set_direction(SENSOR_MULTIMEDIA_PWR_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(SENSOR_MULTIMEDIA_PWR_GPIO, 0);

    /* Licht/Pumpe AUS. Firmware-Ansteuerung noch nicht implementiert (Pin-
     * Reservierung), aber sicherer Ruhezustand schon beim Schlafen/Boot nötig.
     * Gleiches Prinzip wie Multimedia: kein Hold nötig. */
    gpio_set_direction(SENSOR_LIGHT_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(SENSOR_LIGHT_GPIO, 0);
    gpio_set_direction(SENSOR_PUMP_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(SENSOR_PUMP_GPIO, 0);

    /* Ehemaliger RS485-DE (GPIO8): weiterhin LOW setzen (kein Empfangsstrom),
     * aber kein Hold mehr – seit ESP-NOW-Migration liest/schreibt niemand
     * mehr auf diesem Bus, Floating im Sleep hat keine Wirkung mehr. */
    gpio_set_direction(SENSOR_ESPNOW_DE_LEGACY_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(SENSOR_ESPNOW_DE_LEGACY_GPIO, 0);

    /* ── Sleep einleiten ───────────────────────────────────────────── */

    /* RTC_PERIPH eingeschaltet lassen, damit die Touch-FSM im Deep Sleep
     * weiter läuft.  Ohne diese Zeile fährt ESP-IDF die RTC-Peripherie
     * herunter → Touch-FSM stoppt → kein Wakeup möglich. */
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);

    esp_sleep_enable_touchpad_wakeup();
    esp_deep_sleep_start();
    /* Kehrt nicht zurück */
}

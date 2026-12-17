/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_place.c – Standort von Hand + Ortssuche (Open-Meteo Geocoding)
 */
#include "womo_place.h"

#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "cJSON.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "womo_http_mutex.h"
#include "isrg_root_x1_pem.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "place";

#define NVS_NS            "womo_loc"
#define PLACE_BUF_SIZE    6144    /* 5 Treffer ≈ 2,5 KB */
#define PLACE_TASK_STACK  7168    /* wie geocode_task (TLS + cJSON) */
#define PLACE_TASK_PRIO   4
#define PLACE_URL_LEN     320

/* ── Gespeicherter Standort ─────────────────────────────── */
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static womo_place_t s_place;
static bool         s_place_valid = false;
static womo_place_change_cb_t s_change_cb = NULL;

/* ── Suche ──────────────────────────────────────────────── */
static TaskHandle_t s_task = NULL;
static char s_query[WOMO_PLACE_QUERY_LEN];
static char s_lang[4];
static womo_place_search_result_t s_result;   /* Abholfach */
static bool s_result_ready = false;

typedef struct {
    char   *buf;
    size_t  len;
    esp_err_t err;
} place_resp_t;

void womo_place_init(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
    womo_place_t p = {0};
    size_t len = sizeof(p.name);
    int32_t lat = 0, lon = 0;
    if (nvs_get_str(h, "name", p.name, &len) == ESP_OK &&
        nvs_get_i32(h, "lat_e6", &lat) == ESP_OK &&
        nvs_get_i32(h, "lon_e6", &lon) == ESP_OK) {
        p.lat = lat / 1e6;
        p.lon = lon / 1e6;
        taskENTER_CRITICAL(&s_lock);
        s_place = p;
        s_place_valid = true;
        taskEXIT_CRITICAL(&s_lock);
        ESP_LOGI(TAG, "Standort von Hand aus NVS: %s (%.4f / %.4f)", p.name, p.lat, p.lon);
    }
    nvs_close(h);
}

bool womo_place_get(womo_place_t *out)
{
    taskENTER_CRITICAL(&s_lock);
    bool valid = s_place_valid;
    if (valid && out) *out = s_place;
    taskEXIT_CRITICAL(&s_lock);
    return valid;
}

void womo_place_set(const womo_place_t *place)
{
    taskENTER_CRITICAL(&s_lock);
    if (place) {
        s_place = *place;
        s_place_valid = true;
    } else {
        s_place_valid = false;
    }
    taskEXIT_CRITICAL(&s_lock);

    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        if (place) {
            nvs_set_str(h, "name", place->name);
            nvs_set_i32(h, "lat_e6", (int32_t)lround(place->lat * 1e6));
            nvs_set_i32(h, "lon_e6", (int32_t)lround(place->lon * 1e6));
        } else {
            nvs_erase_all(h);
        }
        nvs_commit(h);
        nvs_close(h);
    } else {
        ESP_LOGW(TAG, "NVS nicht beschreibbar – Standort gilt nur bis zum Neustart");
    }
    if (place) {
        ESP_LOGI(TAG, "Standort von Hand: %s (%.4f / %.4f)", place->name, place->lat, place->lon);
    } else {
        ESP_LOGI(TAG, "Standort von Hand gelöscht");
    }
    if (s_change_cb) s_change_cb();
}

void womo_place_register_change_cb(womo_place_change_cb_t cb)
{
    s_change_cb = cb;
}

/* ── HTTP ───────────────────────────────────────────────── */

static esp_err_t place_http_event(esp_http_client_event_t *evt)
{
    place_resp_t *r = (place_resp_t *)evt->user_data;
    if (!r) return ESP_FAIL;
    if (evt->event_id == HTTP_EVENT_ON_DATA && evt->data && evt->data_len > 0) {
        if (r->len + evt->data_len >= PLACE_BUF_SIZE) {
            r->err = ESP_ERR_NO_MEM;
            return ESP_FAIL;
        }
        memcpy(r->buf + r->len, evt->data, evt->data_len);
        r->len += evt->data_len;
    } else if (evt->event_id == HTTP_EVENT_ERROR) {
        r->err = ESP_FAIL;
    }
    return ESP_OK;
}

/* Prozent-Kodierung (RFC 3986, nicht reservierte Zeichen bleiben) */
static void url_encode(const char *in, char *out, size_t out_len)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p && o + 4 < out_len; p++) {
        if (isalnum(*p) || *p == '-' || *p == '_' || *p == '.' || *p == '~') {
            out[o++] = (char)*p;
        } else {
            out[o++] = '%';
            out[o++] = hex[*p >> 4];
            out[o++] = hex[*p & 0x0F];
        }
    }
    out[o] = '\0';
}

static void place_parse(const char *json, womo_place_search_result_t *res)
{
    cJSON *root = cJSON_Parse(json);
    if (!root) {
        res->err = ESP_FAIL;
        return;
    }
    const cJSON *arr = cJSON_GetObjectItem(root, "results");   /* fehlt bei 0 Treffern */
    const cJSON *it;
    cJSON_ArrayForEach(it, arr) {
        if (res->count >= WOMO_PLACE_SEARCH_MAX) break;
        const cJSON *name = cJSON_GetObjectItem(it, "name");
        const cJSON *adm  = cJSON_GetObjectItem(it, "admin1");
        const cJSON *cc   = cJSON_GetObjectItem(it, "country_code");
        const cJSON *lat  = cJSON_GetObjectItem(it, "latitude");
        const cJSON *lon  = cJSON_GetObjectItem(it, "longitude");
        if (!cJSON_IsString(name) || !cJSON_IsNumber(lat) || !cJSON_IsNumber(lon)) continue;
        womo_place_t *p = &res->items[res->count];
        if (cJSON_IsString(adm) && adm->valuestring[0]) {
            snprintf(p->name, sizeof(p->name), "%s, %s", name->valuestring, adm->valuestring);
        } else {
            strlcpy(p->name, name->valuestring, sizeof(p->name));
        }
        p->lat = lat->valuedouble;
        p->lon = lon->valuedouble;
        res->country[res->count][0] = '\0';
        if (cJSON_IsString(cc)) strlcpy(res->country[res->count], cc->valuestring, sizeof(res->country[0]));
        res->count++;
    }
    cJSON_Delete(root);
}

static void place_task(void *arg)
{
    (void)arg;
    womo_place_search_result_t *res = heap_caps_calloc(1, sizeof(*res), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    place_resp_t resp = {
        .buf = heap_caps_malloc(PLACE_BUF_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
        .len = 0,
        .err = ESP_OK,
    };
    char *url = heap_caps_malloc(PLACE_URL_LEN, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    esp_err_t err = ESP_ERR_NO_MEM;
    if (res && resp.buf && url) {
        char q[WOMO_PLACE_QUERY_LEN * 3 + 1];
        url_encode(s_query, q, sizeof(q));
        snprintf(url, PLACE_URL_LEN,
                 "https://geocoding-api.open-meteo.com/v1/search?name=%s&count=%d&language=%s&format=json",
                 q, WOMO_PLACE_SEARCH_MAX, s_lang);

        esp_http_client_config_t cfg = {
            .url           = url,
            .method        = HTTP_METHOD_GET,
            .timeout_ms    = 8000,
            .event_handler = place_http_event,
            .user_data     = &resp,
            .cert_pem      = isrg_root_x1_pem,
        };
        esp_http_client_handle_t client = esp_http_client_init(&cfg);
        if (client) {
            int status = 0;
            /* TLS-Mutex: nur eine HTTPS-Session gleichzeitig, cleanup im Mutex */
            if (womo_http_mutex_acquire() == ESP_OK) {
                err = esp_http_client_perform(client);
                status = esp_http_client_get_status_code(client);
                esp_http_client_cleanup(client);
                womo_http_mutex_release();
            } else {
                esp_http_client_cleanup(client);
                err = ESP_ERR_TIMEOUT;
            }
            if (err == ESP_OK && resp.err != ESP_OK) err = resp.err;
            if (err == ESP_OK && status != 200) {
                ESP_LOGW(TAG, "Ortssuche HTTP %d", status);
                err = ESP_FAIL;
            }
            if (err == ESP_OK) {
                resp.buf[resp.len] = '\0';
                res->err = ESP_OK;
                place_parse(resp.buf, res);
                err = res->err;
            }
        }
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Ortssuche „%s“ fehlgeschlagen: %s", s_query, esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "Ortssuche „%s“: %u Treffer", s_query, res->count);
    }

    taskENTER_CRITICAL(&s_lock);
    if (res) {
        s_result = *res;
    } else {
        memset(&s_result, 0, sizeof(s_result));
    }
    s_result.err = err;
    if (err != ESP_OK) s_result.count = 0;
    s_result_ready = true;
    taskEXIT_CRITICAL(&s_lock);

    heap_caps_free(url);
    heap_caps_free(resp.buf);
    heap_caps_free(res);
    s_task = NULL;
    vTaskDelete(NULL);
}

esp_err_t womo_place_search_start(const char *query, const char *lang)
{
    if (!query || !query[0]) return ESP_ERR_INVALID_ARG;
    if (s_task) return ESP_ERR_INVALID_STATE;
    strlcpy(s_query, query, sizeof(s_query));
    strlcpy(s_lang, (lang && lang[0]) ? lang : "de", sizeof(s_lang));
    taskENTER_CRITICAL(&s_lock);
    s_result_ready = false;
    taskEXIT_CRITICAL(&s_lock);

    if (xTaskCreateWithCaps(place_task, "place_task", PLACE_TASK_STACK, NULL, PLACE_TASK_PRIO,
                            &s_task, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        s_task = NULL;
        ESP_LOGW(TAG, "place_task nicht erstellt");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

bool womo_place_search_busy(void)
{
    return s_task != NULL;
}

bool womo_place_search_take(womo_place_search_result_t *out)
{
    taskENTER_CRITICAL(&s_lock);
    bool ready = s_result_ready;
    if (ready) {
        if (out) *out = s_result;
        s_result_ready = false;
    }
    taskEXIT_CRITICAL(&s_lock);
    return ready;
}

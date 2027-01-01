/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * HTTP-Server für Parkhilfe (Künstlicher Horizont).
 *
 * - /api/imu  → JSON mit IMU-Snapshot
 * - /         → dashboard.html
 * - /...      → statische Dateien aus sensorboard/web/, in die App eingebettet
 *               (EMBED_FILES), damit ein OTA-Update sie mitbringt
 */

#include "network/wifi/sensor_http.h"

#include "esp_http_server.h"
#include "esp_log.h"
#include "sensor_config.h"
#include "sensors/bno055_sensor.h"
#include "network/espnow_modem.h"
#include "network/wifi/sensor_wifi.h"
#include "network/ota_update.h"
#include "cJSON.h"

#include <stdio.h>
#include <string.h>

#define TAG "sensor_http"

static httpd_handle_t s_server   = NULL;

// ── Eingebettete Webdateien (main/CMakeLists.txt, EMBED_FILES) ──────────

#define WEB_FILE(sym) \
    extern const uint8_t _binary_##sym##_start[]; \
    extern const uint8_t _binary_##sym##_end[];
WEB_FILE(dashboard_html)
WEB_FILE(horizon_html)
WEB_FILE(favicon_ico)
WEB_FILE(Ducato_grau_png)
WEB_FILE(Ducato_weiss_png)

typedef struct {
    const char    *uri;
    const uint8_t *start;
    const uint8_t *end;
} web_file_t;

static const web_file_t s_web_files[] = {
    { "/dashboard.html",  _binary_dashboard_html_start,   _binary_dashboard_html_end   },
    { "/horizon.html",    _binary_horizon_html_start,     _binary_horizon_html_end     },
    { "/favicon.ico",     _binary_favicon_ico_start,      _binary_favicon_ico_end      },
    { "/Ducato-grau.png", _binary_Ducato_grau_png_start,  _binary_Ducato_grau_png_end  },
    { "/Ducato-weiss.png",_binary_Ducato_weiss_png_start, _binary_Ducato_weiss_png_end },
};

// ── Content-Type Erkennung ──────────────────────────────────────────────

static const char *content_type_for(const char *path)
{
    const char *ext = strrchr(path, '.');
    if (!ext) return "application/octet-stream";
    if (strcmp(ext, ".html") == 0) return "text/html";
    if (strcmp(ext, ".css")  == 0) return "text/css";
    if (strcmp(ext, ".js")   == 0) return "application/javascript";
    if (strcmp(ext, ".json") == 0) return "application/json";
    if (strcmp(ext, ".ico")  == 0) return "image/x-icon";
    if (strcmp(ext, ".png")  == 0) return "image/png";
    if (strcmp(ext, ".svg")  == 0) return "image/svg+xml";
    return "application/octet-stream";
}

// ── /api/cmd Handler ────────────────────────────────────────────────────

static esp_err_t cmd_post_handler(httpd_req_t *req)
{
    char body[256] = {0};
    int received = httpd_req_recv(req, body, sizeof(body) - 1);
    if (received <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "No body");
        return ESP_FAIL;
    }
    body[received] = '\0';

    cJSON *root = cJSON_Parse(body);
    if (!root) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON");
        return ESP_FAIL;
    }

    // Freigabeliste: über HTTP (ohne Anmeldung, jeder im WLAN) nur ungefährliche
    // Kommandos. 12V schalten, WLAN- und Sensor-Konfiguration nur am Display.
    static const char *const allowed[] = {
        "radio_on", "radio_off", "gas_bottle_replace", "gas_select", "imu_zero",
    };
    const cJSON *j_cmd = cJSON_GetObjectItem(root, "cmd");
    const char *cmd = cJSON_IsString(j_cmd) ? j_cmd->valuestring : NULL;
    bool permitted = false;
    for (size_t i = 0; cmd && i < sizeof(allowed) / sizeof(allowed[0]); i++) {
        if (strcmp(cmd, allowed[i]) == 0) {
            permitted = true;
            break;
        }
    }
    if (!permitted) {
        ESP_LOGW(TAG, "/api/cmd: Kommando '%s' über HTTP gesperrt", cmd ? cmd : "?");
        cJSON_Delete(root);
        httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Command not allowed via HTTP");
        return ESP_FAIL;
    }

    esp_err_t err = espnow_modem_execute_cmd_json(root);
    const char *resp = (err == ESP_OK) ? "{\"ok\":true}" : "{\"ok\":false}";
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_send(req, resp, -1);
    cJSON_Delete(root);
    return ESP_OK;
}

// ── /api/status Handler ─────────────────────────────────────────────────

static esp_err_t status_get_handler(httpd_req_t *req)
{
    char ssid[33] = {0};
    int8_t rssi = 0;
    bool connected = sensor_wifi_is_connected();
    sensor_wifi_get_ap_info(ssid, sizeof(ssid), &rssi);
    const char *ip = sensor_wifi_get_ip_str();

    char buf[192];
    int len = snprintf(buf, sizeof(buf),
        "{\"connected\":%s,\"ssid\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,\"fw\":\"%s\"}",
        connected ? "true" : "false",
        ssid, ip ? ip : "", (int)rssi, ota_update_running_version());

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    return httpd_resp_send(req, buf, len);
}

// ── /api/data Handler ───────────────────────────────────────────────────

static esp_err_t data_get_handler(httpd_req_t *req)
{
    char *json = NULL;
    if (espnow_modem_get_snapshot(&json) != ESP_OK || !json) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Snapshot failed");
        return ESP_FAIL;
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    esp_err_t err = httpd_resp_send(req, json, strlen(json));
    free(json);
    return err;
}

// ── /api/imu Handler ────────────────────────────────────────────────────

static esp_err_t imu_get_handler(httpd_req_t *req)
{
    // Auto-Fast-Mode: Jeder /api/imu-Aufruf verlängert das 2s-Fenster.
    // Solange horizon.html pollt (alle 500ms), bleibt der BNO055 schnell.
    // Wird die Seite geschlossen → kein Poll mehr → Fast-Mode läuft nach 2s aus.
    bno055_app_request_fast(2000, 200);

    bno055_imu_snapshot_t snap;
    bool ok = bno055_imu_get_snapshot(&snap);

    char buf[256];
    int len = snprintf(buf, sizeof(buf),
        "{\"ok\":%s,"
         "\"yaw_deg\":%.1f,"
         "\"roll_deg\":%.2f,"
         "\"pitch_deg\":%.2f,"
         "\"cal\":[%u,%u,%u,%u],"
         "\"calibrated\":%s}",
        (ok && snap.valid) ? "true" : "false",
        snap.yaw_deg, snap.roll_deg, snap.pitch_deg,
        snap.cal_sys, snap.cal_gyro, snap.cal_accel, snap.cal_mag,
        snap.calibrated ? "true" : "false");

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    return httpd_resp_send(req, buf, len);
}

// ── Statische Datei Handler ─────────────────────────────────────────────

static esp_err_t static_file_handler(httpd_req_t *req)
{
    const char *uri = req->uri;

    // "/" → "/dashboard.html"
    if (strcmp(uri, "/") == 0) {
        uri = "/dashboard.html";
    }

    // "/horizon" oder "/horizon.html" → für Parkhilfe weiterhin nutzbar
    char clean_uri[128];
    strlcpy(clean_uri, uri, sizeof(clean_uri));
    char *q = strchr(clean_uri, '?');
    if (q) *q = '\0';

    const web_file_t *file = NULL;
    for (size_t i = 0; i < sizeof(s_web_files) / sizeof(s_web_files[0]); i++) {
        if (strcmp(clean_uri, s_web_files[i].uri) == 0) {
            file = &s_web_files[i];
            break;
        }
    }
    if (!file) {
        ESP_LOGW(TAG, "404: %s", clean_uri);
        httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "File not found");
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, content_type_for(clean_uri));
    /* HTML nie cachen – Bilder/Assets dürfen gecacht bleiben */
    if (strstr(clean_uri, ".html") != NULL) {
        httpd_resp_set_hdr(req, "Cache-Control", "no-store, no-cache, must-revalidate");
        httpd_resp_set_hdr(req, "Pragma", "no-cache");
    }

    /* EMBED_FILES hängt kein '\0' an (anders als EMBED_TXTFILES) → Länge = end - start */
    return httpd_resp_send(req, (const char *)file->start, file->end - file->start);
}

// ── Public API ──────────────────────────────────────────────────────────

esp_err_t sensor_http_start(void)
{
    if (s_server) {
        ESP_LOGW(TAG, "HTTP-Server läuft bereits");
        return ESP_OK;
    }

    // HTTP-Server konfigurieren
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port      = SENSOR_HTTP_PORT;
    config.uri_match_fn     = httpd_uri_match_wildcard;
    config.max_open_sockets = 4;
    config.lru_purge_enable = true;

    esp_err_t err = httpd_start(&s_server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start fehlgeschlagen: %s", esp_err_to_name(err));
        return err;
    }

    // Routen registrieren (spezifisch zuerst)
    static const httpd_uri_t uri_cmd = {
        .uri     = "/api/cmd",
        .method  = HTTP_POST,
        .handler = cmd_post_handler,
    };
    httpd_register_uri_handler(s_server, &uri_cmd);

    static const httpd_uri_t uri_status = {
        .uri     = "/api/status",
        .method  = HTTP_GET,
        .handler = status_get_handler,
    };
    httpd_register_uri_handler(s_server, &uri_status);

    static const httpd_uri_t uri_data = {
        .uri     = "/api/data",
        .method  = HTTP_GET,
        .handler = data_get_handler,
    };
    httpd_register_uri_handler(s_server, &uri_data);

    static const httpd_uri_t uri_imu = {
        .uri      = "/api/imu",
        .method   = HTTP_GET,
        .handler  = imu_get_handler,
    };
    httpd_register_uri_handler(s_server, &uri_imu);

    static const httpd_uri_t uri_static = {
        .uri      = "/*",
        .method   = HTTP_GET,
        .handler  = static_file_handler,
    };
    httpd_register_uri_handler(s_server, &uri_static);

    ESP_LOGI(TAG, "✓ HTTP-Server gestartet auf Port %d", SENSOR_HTTP_PORT);
    return ESP_OK;
}

esp_err_t sensor_http_stop(void)
{
    if (!s_server) {
        return ESP_OK;
    }
    httpd_stop(s_server);
    s_server = NULL;
    ESP_LOGI(TAG, "HTTP-Server gestoppt");
    return ESP_OK;
}

bool sensor_http_is_running(void)
{
    return (s_server != NULL);
}

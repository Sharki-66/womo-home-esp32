# System Patterns — WoMoHome Display

## High-Level Architektur

```
ESP-NOW  ──►  espnow_rx (womo_sensorboard)  ──►  s_latest_data (Mutex)
                                               │
                                    ui_update_timer_cb (500 ms)
                                               │
                          ┌────────────────────┼────────────────────┐
                          ▼                    ▼                    ▼
                    Widget-Update        Error-Stack          Router-Overlay
                    (bat/tank/gas…)      (9 Quellen)          (WiFi-Pill)

router_poll_task (15 s)  ──►  s_router_ap / s_router_wifi / s_router_lte
                         ──►  womo_tariff (Termin/Volumen, alle 30 min, nur RAM)
                                               │
                                    ui_update_timer_cb liest s_router_reachable
```

## Modulstruktur

| Verzeichnis | Inhalt |
|---|---|
| `main/main.c` | Zentrale Orchestrierung (~5700 Zeilen): Tasks, Timer, UI-Build, Callbacks |
| `main/gui/` | LVGL-Modale und Widgets: `womo_connectivity_modal`, `womo_settings_modal`, `womo_weather`, `womo_thresholds`, `womo_tariff` (Mobilfunk-Tarif), `womo_display_cfg` (Hintergrundbeleuchtung), `womo_theme` |
| `main/network/` | HTTP-Clients: `womo_wifi` (ESP32-STA), `womo_router_uci` (RUTX11), `womo_buzzer_http` |
| `main/espnow/` | ESP-NOW-Transport (`womo_espnow`: Init, Kopplung + Verschlüsselung, Senden/Empfangen) |
| `main/sensorboard/` | Sensorboard-Protokoll (`womo_sensorboard`: JSON-Parsing, Kommandos/ACK, Heartbeat, Merge-Snapshot) |

## Datenpfad ESP-NOW → GUI

1. Sensorboard sendet JSON-Topics per ESP-NOW (ein Frame ≤ 250 Byte; bis 2026-06 RS485)
2. Empfangs-Task `espnow_rx` (Core 0) übergibt an `womo_sensorboard.c`, das die Topics parsed und schreibt in `s_latest_data` (geschützt per Mutex)
3. `ui_update_timer_cb` läuft alle 500 ms auf dem LVGL-Task (Core 1)
4. Timer liest `s_latest_data` snapshot, aktualisiert alle Widgets und Error-Stack
5. Gerätezuordnung (GasBee/TankBee/Ruuvi): Display ist Quelle der Wahrheit (NVS), Sensorboard meldet im Topic `cfg` eine CRC-32 seiner aktiven Filter (`firmware/shared/womo_cfg_sync.h`); `womo_sensorboard.c` sendet bei Abweichung `gasbee_config` + `ruuvi_config` neu (max. alle `WOMO_CFG_SYNC_RETRY_MS`)
6. Router-Daten kommen separat aus `router_poll_task` (alle 15 s) → `s_router_reachable`, `s_router_ap`, `s_router_wifi`, `s_router_lte`

## Konnektivitäts-Logik

- `s_router_reachable`: **nur** `true` wenn `womo_router_get_wifi_status()` (HTTP/UCI) `ESP_OK` zurückgibt. LTE- und AP-Abfragen liefern `ESP_OK` auch ohne Router → nicht für Reachability verwenden.
- WiFi/LTE-Pill-Button: zeigt AP-Status (grüne Mittelsektion = ESP32 mit WLAN verbunden), WiFi-Icon links, LTE-Icon rechts
- `update_router_btn_overlay()`: färbt `wifi_ap_section` grün/grau, wird in `ui_update_timer_cb` aufgerufen

## Error-Stack (9 Quellen)

Quellen: Gas, Frischwasser, Grauwasser, Batterie, Sensorboard-Timeout, IAQ (Luftqualität, nicht in der Innenluft-Ansicht „Einfach“), Tarif (Ablauf), Daten (Restvolumen), GasBee (Akku < 10 % / Laden < 0 °C). Tarif/Daten/GasBee nur WARNING, Quellennamen über `STR_ERR_SRC_*`, Text dynamisch über `sensor_err_src_label()`. Die Auswertung läuft nur bei gültigen Sensordaten und geschlossenem Konnektivitäts-Modal (frühes `return` in `ui_update_timer_cb`).

```c
sensor_err_state_t:
  .current   – aktuell aus Schwellwert-Vergleich
  .latched   – sticky (bleibt bis ack + 3 s stabil OK)
  .acked     – durch Touch auf Status-Label gesetzt
  .ok_streak – Zähler für Debounce (Schwelle: 6 = 3 s)
```

- Widget-Farben folgen `.current` (Echtzeit)
- `current` nur über `sensor_err_raise(src, lvl, grund)` anheben; der Grund (z. B. „Gas Vorne 8%“, „Tank: keine Daten“, `STR_ERR_REASON_*`) landet in `sensor_err_reason[]` und in der Statuszeile, jede Änderung von `current` als `Alarm <Quelle>: …` im Log (2026-12-04)
- Gas/Tank-Füllstand: Status je Flasche/Tank in `s_gas_status[]`/`s_tank_status[]` (neu bewertet bei Wertänderung), **jeden Tick** in den Stapel – vorher nur im Änderungs-Tick → Alarm nach Quittierung bei jeder Schwankung neu
- „Keine Daten“ (bat/tank/gas): Grenze 3 × Sendeintervall, min. 30 s; bei `ctrl.eco` (`power.sb_eco`) und 3 Eco-Intervalle danach die `*_ECO_INTERVAL_MS` aus `womo_config.h` – vorher fest 60 s = Eco-Intervall → Fehlalarme bei dunklem Display. Fehlendes `tank` → Quelle FRESH mit Text „Tank: keine Daten“
- Buzzer löst auf steigender Flanke von unacknowledged `stack_max` aus

## Patterns

- **Snapshot-Prinzip**: UI-Callbacks lesen immer einen vollständigen Snapshot, nie Teilfelder direkt aus geteiltem State
- **Modale**: `womo_*_modal_show()` erzeugt Modal neu, `_refresh()` aktualisiert es, `_is_open()` für Guard
- **NVS-Namespaces**: `womo_ap_cfg` (AP-Credentials), `rtr_wifi` (Router-WiFi-Pool, max. 20 MRU), `womo_thr` (Schwellwerte), `womo_tariff` (Tarif-Einstellungen + letzter Auto-Termin), `womo_disp` (Display-Aus-Automatik, Nachtruhe, Einschalten bei Meldung), `espnow_peer` (gekoppeltes Sensorboard)
- **NVS nur aus Tasks mit internem Stack**: Flash-Schreiben schaltet den Cache ab → Task-Stack im PSRAM löst Assert `s_task_stack_is_sane_when_cache_frozen` aus. LVGL-Task (intern) darf, `router_poll_task` und `sensorboard_init_task` (PSRAM) nicht → dort nur RAM setzen + Dirty-Flag, Flush im LVGL-Tick (`womo_tariff_flush()`)
- **LVGL-Thread-Safety**: Alle LVGL-Aufrufe nur im LVGL-Task (Core 1) oder unter `lv_lock()`

## Patterns vermeiden

- Keine LVGL-Aufrufe aus `espnow_rx`/`womo_sensorboard`-Callbacks oder `router_poll_task` direkt
- Kein NVS-Schreiben aus Tasks mit PSRAM-Stack (`router_poll_task`, `xTaskCreateWithCaps(... MALLOC_CAP_SPIRAM)`)
- LVGL-Symbole (`LV_SYMBOL_*`) nicht mit `*_german`-Fonts – die enthalten sie nicht; Symbol-Tasten ohne eigene Schrift (wie `make_thresh_row`)
- Keine blockierenden HTTP-Calls im LVGL-Task
- Kein Polling in Busy-Loops — immer Tasks mit `vTaskDelay` oder Event-Groups

## Entscheidungen (Kurzfassung, Details im Git-Verlauf)

| Thema | Entscheidung | Verworfen / Grund |
|---|---|---|
| Unwetter (2026-10-20) | Eigene Auswertung der Open-Meteo-Stundenwerte nach DWD-Kriterien (`womo_weather_warn.c`) | Meteoalarm (Endpunkt 404), MeteoGate-EDR (nur ganze Länder, bis ~850 KB) |
| Sicherheit ESP-NOW (2026-10-25) | Gegenstelle fest im NVS, CCMP-Verschlüsselung (PMK/LMK), Kopplung beim ersten Kontakt bzw. „Neu koppeln“; HTTP `/api/cmd` nur `radio_*`, `gas_bottle_replace`, `imu_zero` | HMAC (keine Vertraulichkeit, Frame-Größe), HTTPS (Aufwand/RAM). Lücke: Koppelt sich in einem offenen Sensorboard-Fenster ein Fremdgerät, bleibt es gekoppelt bis „Neu koppeln“ (ohne Schlüssel kann es nichts lesen/senden) |
| Service vs. Kunde (2026-10-25) | Kopplung im Service-Tab (Geste + PIN), AP-Tab bleibt Kundenfunktion mit Abfrage des alten Passworts, Service-PIN als Ausweg | – |
| WLAN-Wechsel (2026-10-25/12-18) | Sensorboard bekommt `wifi_config` vor dem Display-Wechsel und testet selbst; seit 12-18 bestimmt das Display Netz und Kanal, das Sensorboard folgt | Display zuerst wechseln (scheitert bei Kanalwechsel) |
| Router-Scan (2026-08-30) | `womo_router_wifi_scan()` nie auf dem aktiven STA-Interface (`device_is_sta()`) | Scan auf dem Uplink fror die Verbindung ein |
| `s_router_reachable` | Nur über WiFi-UCI | LTE/AP-Abfragen liefern `ESP_OK` auch ohne Router |
| Betrieb ohne RUTX11 (2026-12-17) | Router-Typ im AP-Tab, Ortssuche Open-Meteo Geocoding im Wetter-Modal | „Automatisch“ (ausgeschalteter RUTX11 = kein Router), Nominatim-Suche (1 Abfrage/s) |
| Nachtruhe (2026-12-06) | Eigener Schalter „Nachtruhe 22-8 Uhr“, Standard EIN | Uhrzeiten einstellbar (später möglich) |
| Strom sparen Display (2026-10-26) | Pixeltakt 8 MHz + DFS bei dunklem Licht (1,8 → 1,5 W) | WLAN-Stromsparen/ESP-NOW-Fenster (Datenverlust, ~0,1 W). Display nachts stromlos: zurückgestellt (Backlog) |
| OTA (2026-12-06) | GitHub Releases, gemeinsame Version, signierte Images ohne Secure Boot, Rollback, Display-Download bei dunklem Bildschirm | `SPIRAM_XIP_FROM_PSRAM` + `LCD_RGB_ISR_IRAM_SAFE` (~2 MB PSRAM, Bandbreite) |
| GasBee-Kältewarnung (2026-10-24) | Außentemperatur `bme_out` < 0 °C beim Laden | Chiptemperatur nRF52840: ±5 °C laut Product Specification (docs.nordicsemi.com/r/bundle/ps_nrf52840/page/temp.html), beim Laden Eigenerwärmung |
| Git (2026-10-21) | Direkt auf `main`, Branch + PR nur bei grundlegenden Design-/Systementscheidungen | – |

# Claude Code — WoMoHome Sensorboard

## Vor substanzieller Arbeit
Alle Dateien unter `memory-bank/` lesen (Reihenfolge: projectbrief → productContext / techContext / systemPatterns → activeContext → progress). Erst dann planen oder umsetzen.

## Build & Flash
Build, Flash und Monitor werden vom Nutzer über VS Code Tasks gestartet — nur erklären, keine Befehle ausführen.

## Kritische Hardware-Constraints

| Constraint | Grund |
|---|---|
| Start: Kaltstart-Deep-Sleep nur nach Einschalten, Unterspannung und Deep-Sleep-Wakeup ohne Touch (`deep_sleep_is_cold_boot()`); Software-Neustart (OTA), Absturz, Watchdog, Reset/USB laufen wach weiter (Entscheidung 2026-12-07) | Sonst schliefe das Board nach dem OTA-Neustart ein (neues Image nie bestätigt → Rollback beim Wecken, Test 2026-12-06), und jeder Absturz schaltete das Display ab. Startgrund im Log (`Startgrund: …`) und im `cfg`-Topic (`rst`). `esp_restart()` nur über `ota_restart()` (hält GPIO7/Display-5V per `gpio_hold_en()` über den Reset). Nebenwirkung: nach USB-Flash/Reset-Taste wach, inkl. 12V-EIN-Puls |
| Topics erst nach `espnow_modem_set_sensors_ready()` (Ende `app_main`), Getter NULL-sicher (`mutex_take()` in Ruuvi/GasBee) | ESP-NOW startet vor den Sensoren; nach dem OTA-Neustart sendet das laufende Display sofort → Initial-Burst traf den noch fehlenden Ruuvi-Mutex (Assert `xQueueSemaphoreTake`, Core Dump 2026-12-08). Damit war auch das Abschalten der Display-5V beim Absturz-Neustart erklärt (Display-Update brach ab) |
| Partition `coredump` (128 KB, 0x820000) mit `CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH` (ELF) | Abstürze aufklären ohne laufenden Monitor (2× ungeklärter Absturz beim OTA-Test 2026-12); Kurzfassung beim Start (`coredump_report()` in `app_main.c`), Auslesen siehe README |
| GPIO8 (ehemals RS485-DE, `SENSOR_ESPNOW_DE_LEGACY_GPIO`): im Deep-Sleep **LOW** halten | Altlast aus RS485-Zeit, Transceiver ist seit der ESP-NOW-Migration aus dem Schaltplan entfernt |
| GPIO7 (Display 5V): **HIGH=EIN, LOW/Hi-Z=AUS** | Neue Platine: Q5 (2N7002) als Treiber vor Q4 (AO3401A) — OUTPUT HIGH jetzt sicher. Rev 0.6: gleiches Prinzip mit Q2 → Q1 → J1 |
| GPIO35, GPIO36, GPIO37: **nicht verwenden** | Intern vom Octal-PSRAM (N16R8) belegt |
| GPIO11/12 (12V-Relais): im Ruhezustand **LOW** | Bistabiles Relais — versehentlicher Puls schaltet Bordnetz |
| `SENSOR_BOARD_REV` (5/6) muss zur verbauten Platine passen | Ab Rev 0.6 sind 12V EIN/AUS getauscht (GPIO12 = EIN, GPIO11 = AUS); falscher Wert schaltet das Bordnetz verkehrt herum |
| INA226 auf Rev 0.6: Vin+/Vin- kurzgeschlossen (Schaltplanfehler, Fix Rev 0.6a) | Messwerte erst nach Hardware-Umbau sinnvoll, Details `hardware/schematics/Sensorboard/memory-bank/` |
| Relais-Puls: `SENSOR_PWR_12V_PULSE_MS` (500 ms), eine Konstante für alle 3 Puls-Stellen | 100 ms reichten dem Relais nicht zum Umschalten |
| GPIO14 (12V-Sense): Eingang, aktiver Pegel per `SENSOR_PWR_12V_SENSE_ACTIVE_HIGH` (1 = HIGH, im Fahrzeug bestätigt 2026-12-22) | `ctrl.pwr_on` meldet den gemessenen Bordnetzzustand. EBL erwartet an 12V EIN/AUS Pull-to-GND: Rev 0.5 hatte dort P-Kanal-FETs (Relais schaltete nie), ab Rev 0.6 Q6/Q7 = IRLML6244 N-Kanal gegen GND (J5.1/J5.2) – am EBL im Ducato getestet 2026-12-22, Sense-Polarität bestätigt |

## ESP-NOW-Protokoll (Kurzfassung)
Seit 2026-06 ESP-NOW statt RS485 (Commit `e1eae83`). Transport `network/espnow_transport.c`, Topics/Kommandos `network/espnow_modem.c` (internes Präfix `modem_*`).
Ein Frame = ein ESP-NOW-Paket mit unformatiertem JSON, max. `WOMO_ESPNOW_MAX_PAYLOAD` (250 Byte). Kanal = Kanal des Displays (Sensorboard folgt, s. u.), sonst `WOMO_ESPNOW_CHANNEL_FALLBACK`. Kopplung + Verschlüsselung (seit 2026-10-25): Jedes Board speichert die MAC der Gegenstelle im NVS (`espnow_peer`/`mac`) und nimmt Nutzdaten **nur per verschlüsseltem Unicast** (CCMP, `WOMO_ESPNOW_PMK`/`LMK` aus `womo_credentials.h`) von ihr an. Broadcast ist nicht verschlüsselbar und trägt nur den Kopplungs-Beacon `{"type":"pair"}` (alle 1 s), Nutzdaten ohne Kopplung werden nicht gesendet (`ESP_ERR_INVALID_STATE`). Kopplungsfenster: beide, solange keine Gegenstelle gespeichert ist; Display 60 s nach „Neu koppeln“ (Einstellungen > Service), schließt beim ersten verschlüsselten Frame; Sensorboard, solange seit `WOMO_ESPNOW_LINK_DEAD_MS` (10 s) nichts vom Display kam. Im Fenster wird ein fremder Beacon als neue Gegenstelle übernommen. Konstanten in `firmware/shared/womo_config.h`. Display sendet alle 2 s `hb`. Sobald seit Boot ein Frame vom gekoppelten Display kam (`espnow_transport_peer_known()`), werden die Topics freigeschaltet und einmal komplett gesendet. `hello`/`hb` sendet das Sensorboard nicht mehr, `display_ready` kommt vom Display nicht mehr.

**WLAN: Sensorboard folgt dem Display (seit 2026-12-18, `network/wifi/sensor_wifi.c`):** Alle Treiberaufrufe (connect, disconnect, set_config, Scan, set_channel) macht nur `wifi_ctl_task`; Event-Handler, `wifi_config` (`sensor_wifi_set_credentials`), Eco und hb setzen nur Merker. Das Display meldet im `hb` `ch` und `ssid` (`sensor_wifi_display_info`), daraus: (1) WLAN nur auf dem Kanal des Displays (Probe dort, dann `WIFI_FAST_SCAN` mit Kanal; landet `GOT_IP` doch auf anderem Kanal → trennen), beim Start zuerst auf dem im NVS gespeicherten Display-Kanal (`wifi_cfg`/`home_ch`); (2) Display in anderem Netz → `wifi_pass_request` höchstens alle `WOMO_WIFI_CRED_REQ_INTERVAL_MS` (30 s), nach wiederholt gescheiterter Anmeldung alle `WOMO_WIFI_AUTHFAIL_REQ_INTERVAL_MS` (5 min); (3) `WOMO_ESPNOW_SEARCH_AFTER_MS` (30 s) nichts vom gekoppelten Display (`espnow_transport_is_paired`, `..._last_peer_rx_us`) → WLAN trennen, Kanäle 1–13 je `WOMO_ESPNOW_SEARCH_DWELL_MS` abhören (zuerst der gespeicherte), danach dort verbinden; ohne Erfolg Pause 1 → 10 min, WLAN dazwischen normal (nicht während OTA: `ota_update_is_busy`). Probebetrieb neuer Zugangsdaten: Wechsel erst `WIFI_TRIAL_DELAY_MS` (400 ms) nach dem Kommando, damit das `cmd_ack` noch auf dem alten Kanal rausgeht (vorher oft verloren → Auslöser der Trennung am 2026-12-17); speichert nur, wenn `GOT_IP` wirklich im neuen Netz; zurück nach `SENSOR_WIFI_RETRY_MAX` Fehlversuchen oder `WOMO_WIFI_TRIAL_TIMEOUT_MS` (45 s); 60 s Schonfrist ohne Rückfrage/Kanaltrennung, weil das Display erst danach wechselt. Ohne bekanntes Display (nie gehört) bisheriges Verhalten: Router-Kanal absuchen, alle 2–5 min alle Kanäle. `esp_wifi_set_storage(WIFI_STORAGE_RAM)`. Log-Tag `sensor_wifi` auf INFO (`LOG_LEVEL_SENSOR_WIFI`).

**Eco-Modus (seit 2026-10-25, `hal/power_mode.c`):** Das Display schickt in jedem `hb` das Feld `eco` (`true` = Hintergrundlicht aus – Ruhezeit, Taste oder Automatik; bei Änderung sofort). Ohne Landstrom (`ac_present`) spart das Sensorboard dann: BLE-Scan nur in Fenstern (GasBee-Burst-Takt gelernt, Ruuvi alle `SENSOR_ECO_RUUVI_PERIOD_S`), WLAN zum Router getrennt (kein Web-Dashboard/NTP, ESP-NOW bleibt auf dem Kanal), BNO055 in Suspend, Topics mit `WOMO_TOPIC_*_ECO_INTERVAL_MS`. `ctrl.eco:true` meldet den aktiven Modus. Ohne `hb` für `SENSOR_ECO_REQUEST_TIMEOUT_MS` → Normal. Zurück auf Normal: alle Topics sofort einmal. Stufen einzeln abschaltbar (`SENSOR_ECO_*` in `sensor_config.h`). Immer aktiv: Takt 80–240 MHz (`CONFIG_PM_ENABLE`, `SENSOR_PM_DFS_ENABLE`), kein Light Sleep.
Jedes Frame: `{ type|cmd, seq, need_ack?, … }`. ACK vom Sensorboard: `{ type:"cmd_ack", ack_seq, status:"ok"|"error", cmd, err? }`, ACK vom Display: `{ type:"ack", ack_seq, status }`.

Topics (Round-Robin, max. 1 pro 100 ms, Intervalle aus `firmware/shared/womo_config.h`):

| Topic | Intervall | Kernfelder |
|---|---|---|
| `ctrl` | 2 s | `pwr_on` (12V-Sense GPIO14, s. u.), `radio_on`, `ac_present`, `eco` (nur `true` im Eco-Modus), `rtc_bat_low` (PCF8523-Flag BLF: Knopfzelle < typ. 2,5 V, keine Spannungsmessung), `rtc_bat_switched` (BSF beim Start: Sensorboard war ohne Strom, RTC lief auf Knopfzelle), `ssid` (verbundenes WLAN, leer = keins), `rssi` (nur wenn verbunden), `wifi_trial` (nur `true` beim Testen neuer Zugangsdaten), `uptime`, `heap` (ehemals `hb`) |
| `imu` | 2 s | `yaw_deg`, `pitch_deg`, `roll_deg`, `hdg`, `cal`, `calibrated` |
| `elec` | 1 s | `v_bus`, `i_a`, `p_w`, `v_shunt_mv` |
| `bat` | 5 s | `b1`, `b2` (V), `nc1`, `nc2` |
| `tank` | 10 s | `t1`, `t2` (%), `t1_l`, `t2_l` (L), Rate-Felder; `s1`/`s2` = aktive Quelle (`"V"` Votronic GPIO1/2, `"B"` TankBee, `"S"` Original-Elektrodensonde J2/J3 GPIO10/9 in 25-%-Stufen, dann Rate-Felder 0); `SENSOR_TANKx_SRC` AUTO = Votronic ab 50 mV, sonst TankBee (zugeordnet, kalibriert, aktuell), sonst Sonde |
| `hx` | 10 s | `src` (`hx`/`ble`/`none`), `a`, `b` (kg), `sum`, `nc`; bei `src:"ble"` `batt_a_mv`, `batt_a_pct`, `chg_a`, `cal_a`, `cfg_a` (nur wenn an USB/Konfigurationsmodus, analog `_b`) |
| `gas` | 10 s | `src`, `active` (0/1, 2 = beide, -1), `sw?`, `leak?`, `net` (Restgas), `rate1h`, `rate2h`, `rest_h`, … (Logik `sensors/gas_usage.c`) |
| `bme_in` | 10 s | `chip`, `addr`, `temp_c`, `rh_pct`, `press_hpa`, `ts`; nur BME680: `gas_kohm` sowie – erst nach BSEC-Burn-in – `iaq`, `iaq_acc` (0–3), `eco2_ppm`, `bvoc_ppm`; Ruuvi-Fallback zusätzlich `batt_mv` |
| `bme_out` | 10 s | `chip`, `addr`, `temp_c`, `rh_pct`, `press_hpa`, `ts`; bei Trend `press_trend_state` (`fall_fast`/`fall_slow`/`steady`/`rise_slow`/`rise_fast`) + `press_trend_hpa_h`; nur BME680: `gas_kohm`; kein IAQ/BSEC außen; Ruuvi-Fallback zusätzlich `batt_mv` |

`bme_in`/`bme_out` mit `chip:"ruuvi"` enthalten seit 2026-12-21 `press` (bool, Ruuvi misst selbst Luftdruck). Ohne eigenen Drucksensor ist `press_hpa` in `bme_out` der Innendruck.
| `ruuvi_scan` | nur auf Anfrage | ein Frame pro Tag: `sid`, `idx`, `cnt` (0 = keiner) + `mac`, `rssi`, `temp_c`, `has_pressure`, `age_s` – alle zuletzt gesehenen Ruuvi-Tags (unabhängig vom Filter), Antwort auf `ruuvi_scan_request` |
| `gasbee_scan` | nur auf Anfrage | ein Frame pro GasBee: `sid`, `idx`, `cnt` (0 = keine) + `mac`, `rssi`, `weight_kg`, `batt_mv`, `batt_pct`, `chg`, `cal`, `cfg`, `bee_seq`, `age_s` – alle gesehenen GasBees, Antwort auf `gasbee_scan_request` |
| `gasbee_cal_result` | nach `gasbee_cal` | `step` (`zero`/`ref`), `ok`, `err` (0 ok, > 0 ATT-Fehler der GasBee, < 0 Sensorboard-Fehler, s. `gasbee_gatt_cal.h`), `msg` |
| `tankbee` | 10 s (Eco 60 s), nur mit zugeordneter TankBee | je zugeordnetem Tank ein Objekt `fresh`/`grey`/`black`: `lvl` (%, nur wenn gültig), `mv`, `bat` (%), `fl` (Bitfeld `WOMO_TANKBEE_FL_*` in `womo_config.h`: 1 aktuelle Daten, 2 kalibriert, 4 lädt, 8 USB, 16 Sensor ok, 32 Messbereich überschritten; 0 = keine aktuellen Daten) |
| `tankbee_scan` | nur auf Anfrage | wie `gasbee_scan`, statt `weight_kg` der Füllstand `lvl` (%), Antwort auf `tankbee_scan_request` |
| `cfg` | 10 s (Eco 60 s) | `crc` – CRC-32 über die genutzte Gerätezuordnung (GasBee A/B, Ruuvi innen/außen, bei Belegung TankBee Frisch/Grau/Fäkal, `firmware/shared/womo_cfg_sync.h`); Display sendet bei Abweichung `gasbee_config`, `ruuvi_config` und `tankbee_config` neu (höchstens alle `WOMO_CFG_SYNC_RETRY_MS`); `fw` = eigene Firmware-Version (OTA-Vergleich im Display); `rst` = Startgrund (`poweron`, `sleep`, `sw`, `panic`, `wdt`, `brownout`, `ext`, `usb`, `other`) |
| `ota` | bei Änderung | Stand des Firmware-Updates nach `cmd:"ota_start"`: `state` (`run`/`done`/`error`), `pct` (0–100, -1 = Größe unbekannt), `err` (`no_wifi`, `http`, `version`, `verify`, `flash`, `no_mem`) – `done` = geprüft, Neustart folgt |

Display → Sensorboard (Kommandos per `cmd`): `pwr_12v_on/off`, `radio_on/off`, `tare_a/b`, `imu_zero`, `gas_bottle_replace`, `wifi_config` (`ssid`, `pass` mit ≥ `WOMO_WIFI_PASS_MIN_LEN` Zeichen, sonst Fehler-ACK – Sensorboard testet die Daten: erst nach erfolgreicher Verbindung ins NVS, nach `SENSOR_WIFI_RETRY_MAX` Fehlversuchen zurück auf die alten; `cmd_ack` heißt nur „empfangen“, Ergebnis über `ssid`/`wifi_trial` im `ctrl`), `ruuvi_config` (`indoor_mac`, `outdoor_mac` – MAC-Filter für Ruuvi-BLE-Scanner, NVS `ruuvi_cfg`, leer = Slot deaktiviert), `ruuvi_scan_request` (fordert `ruuvi_scan`-Antwort an), `gasbee_config` (`bottle_a_mac`, `bottle_b_mac` – Zuordnung GasBee → Flasche, NVS `gasbee_cfg`), `gasbee_scan_request` (optional `cfg_only:true` = nur GasBees an USB, zuletzt ≤ `SENSOR_GASBEE_CFG_MAX_AGE_S` gesehen), `tankbee_config` (`fresh_mac`, `grey_mac`, `black_mac` – Zuordnung TankBee → Tank, NVS `tankbee_cfg`), `tankbee_scan_request` (wie `gasbee_scan_request`), `gasbee_cal_start`/`gasbee_cal_end` (`slot` 0/1 – Kalibrier-Sitzung: Flasche solange `nc`, Rate ruht, max. `SENSOR_GASBEE_CAL_SESSION_MAX_S`), `gasbee_cal` (`mac`, `step` `zero`/`ref`, `g` – GATT-Write an die GasBee, Ergebnis als `gasbee_cal_result`), `ota_start` (`version` – lädt `sensorboard.bin` des GitHub-Releases `v<version>` per HTTPS über das eigene WLAN, URL aus `WOMO_OTA_IMAGE_URL_FMT`; Fortschritt/Fehler als Topic `ota`, siehe `firmware/shared/OTA.md`).

**Bees (`network/bee_ble_scanner.c`):** ein Scanner für GasBee und TankBee (Slots `bee_slot_t`), gemeinsame Konstanten `SENSOR_BEE_*`.

**Gas-Quelle:** Sind beide Flaschen einer GasBee zugeordnet, ist der HX711 aus (`gas_source_update_hx711()` beim Start und nach `gasbee_config`, `hx711_app_set_disabled()`: keine Messung, keine Logs, seit 2026-12-19). Sonst hat das HX711-Modul am Kabel Vorrang; ohne Modul kommen die Gewichte von den GasBees (BLE-Advertising v1, kein Connect, Format in `README.md`). GasBee unter 1 kg = leer (0 %), `nc` nur ohne Werte bzw. unkalibriert; HX711 unter 1 kg = `nc`. Details: `memory-bank/systemPatterns.md`.

**BSEC-Takt (seit 2026-12-19, `sensors/bme680_sensor.c`):** BSEC verlangt genau 3 s (LP). `bsec_sensor_control()` bekommt bis 1 s Verspätung den Soll-Zeitpunkt (`next_call`), darüber die aktuelle Zeit (Neuaufsetzen, WARN „zu spät – Takt neu aufgesetzt“); ist `next_call` überfällig, misst die Schleife sofort. Vorher blieb nach einer einzigen Verspätung ein 5,3-s-Takt (volle `BME680_LOG_INTERVAL_MS`-Pause), BSEC setzte den Einlauf zurück, `iaq_acc` blieb 0 („kalibriert ...“ am Display). `SENSOR_BME680_BSEC_STATE_VERSION` 4 verwirft den in diesem Takt gelernten Zustand (Vorversion wird gelöscht).

**Protokolländerungen immer in `memory-bank/systemPatterns.md` und `README.md` nachpflegen.**

## Dokumentation mitpflegen
Bei Protokoll- oder Hardware-Änderungen aktualisieren:
- `memory-bank/systemPatterns.md` (Protokoll, Architektur)
- `memory-bank/activeContext.md` (laufende Arbeit, Kalibrierungen)
- `memory-bank/progress.md` (Meilensteine, offene TODOs)
- `README.md` (öffentliche Referenz)
- `sensor_config.h` (Pin-/Kalibrierungskonstanten)

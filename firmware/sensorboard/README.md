# WoMoHome Sensorboard Firmware

ESP-IDF v5.5.2 · ESP32-S3-WROOM-1 (N16R8)

## Hardware

| Komponente | Beschreibung | Bus / Pin |
|---|---|---|
| **MCU** | Heemol ESP32-S3 N16R8 DevKitC-1 | — |
| **IMU** | BNO055 – Lage, Kompass, Kalibrierung | I2C 0x28 |
| **Klima innen** | BME680 – Temp, Feuchte, Druck, IAQ (BSEC 3.3V) | I2C 0x76 |
| **Klima außen** | BME280 oder BME260 – Temp, Feuchte, Druck, Trend (1h/3h) | I2C 0x77 |
| **Gasfüllstand** | HX711 – 2× Wägezelle (Kanal A + B) | DOUT=GPIO47, SCK=GPIO45 |
| **GasBee** | BLE-Gaswaage (`firmware/gasbee_nrf`), bis zu 2× (Flasche A/B) – passiver Scan, Advertising-Format v1, nur wenn kein HX711-Modul am Kabel | BLE |
| **INA226** | Strom-/Leistungsmessung Eigenverbrauch Sensorboard-/Display-Einheit (Vbus 0–36V, ±81,92mV Shunt) | I2C 0x40 |
| **Batterien** | 2× ADC mit Spannungsteiler | Kfz=GPIO4, Board=GPIO5 |
| **TankBee** | BLE-Füllstandssensor (`firmware/tankbee_nrf`), bis zu 3× (Frisch/Grau/Fäkal) – passiver Scan, Advertising-Format v1 | BLE |
| **Tanks** | 2× Votronic kapazitiv (0–1V) | Frisch=GPIO1 (100L), Grau=GPIO2 (92L); ab Rev 0.6 an J9/J10 |
| **Tanksonden alt** (ab Rev 0.6) | 2× Schaudt-LT-45x-Sonde (4 Edelstahl-Elektroden) über Widerstandsnetz, 0/25/50/75/100 % | Frisch J2=GPIO10, Grau J3=GPIO9 |
| **RTC** | PCF8523 – Echtzeituhr | I2C 0x68 |
| **ESP-NOW** | Funkverbindung zum Display (ersetzt seit 2026-06 RS485/MAX3485, Transceiver aus Schaltplan entfernt) | GPIO8 (ehem. DE) im Deep-Sleep LOW |
| **I2C** | 100 kHz, interne Pull-ups | SDA=GPIO16, SCL=GPIO15 |
| **RGB-LED** | WS2812 (onboard) | GPIO48 |

### Steuer-/Sense-GPIOs

| GPIO | Funktion | Richtung |
|---|---|---|
| 6  | Touch-Wakeup (TOUCH_PAD_NUM6) | Eingang |
| 7  | Display 5V (Rev 0.5: Q5 2N7002 → Q4 AO3401A; Rev 0.6: Q2 → Q1 → J1) HIGH=ein, LOW/Hi-Z=aus | Ausgang |
| 11 | 12V Bordnetz EIN (Rev 0.5) / **AUS (Rev 0.6)** (bistabiles Relais, Puls) | Ausgang |
| 12 | 12V Bordnetz AUS (Rev 0.5) / **EIN (Rev 0.6)** (bistabiles Relais, Puls) | Ausgang |
| 13 | Multimedia Power (HIGH=ein; Rev 0.6: 2N7002 → IRLML2244 High-Side, J5.10) | Ausgang |
| 14 | 12V Bordnetz Feedback | Eingang |
| 17 | Pumpe (reserviert, Firmware TODO; J5.8; Schaltplan bis Rev 0.6 fälschlich „Licht“, ab 0.6a korrigiert) | Ausgang |
| 18 | Licht (reserviert, Firmware TODO; J5.9; Schaltplan bis Rev 0.6 fälschlich „Pumpe“, ab 0.6a korrigiert) | Ausgang |
| 21 | 230V AC Sense | Eingang |

### Spannungsteiler (ADC)
Alle Batterie-/Sense-Kanäle: **100 kΩ / 22 kΩ** Teiler → Faktor 122/22.
- Batterien: 12V → ~2,17V am ADC (BZV55B3V3 Zener-Schutz)
- Tanks: Votronic 0–1V → direkt am ADC, Grau 0–1000 mV = 0–100%, Frisch über Kennlinie mV → Liter (`SENSOR_TANK1_VOTRONIC_CURVE`, Tankelektrode 15-50 K, Skala 50 cm): Kontakt ab ca. 10 l, voll bei 1860 mV = 100 l, Zwischenwerte aus der Füllzeit geschätzt. Unter ca. 10 l ist die Sonde trocken, die kürzere Stufensonde zeigt dann 0 %. `/api/data` liefert im Objekt `tank` zusätzlich die Rohspannungen beider Sensoren: `v1_mv`/`v2_mv` (Votronic), `st1_mv`/`st2_mv` (Stufensonde, ab Rev 0.6). Ab Rev 0.6: 4k7 in Reihe, BZV55B3V3 am ADC, 100k nach GND, Sensorversorgung +12V an J9/J10 Pin 1
- Tanksonden alt (ab Rev 0.6): Pull-up 10k an 3,3V, Stufenwiderstände 1k/2k2/4k7/10k an Pin 1–4 (= Voll/3/4/1/2/1/4 laut Datenblatt LT 45x), Pin 5 = Basis/GND, 10k zum ADC. Quelle pro Tank per `SENSOR_TANK1_SRC`/`SENSOR_TANK2_SRC`: VOTRONIC, STAGES oder AUTO (Standard): Votronic hat Vorrang ab `SENSOR_TANKx_VOTRONIC_MIN_MV` (50 mV, leerer Tank misst 7 mV), darunter (Votronic fehlt oder leer) gilt eine zugeordnete, kalibrierte TankBee mit aktuellen Daten, zuletzt die Stufensonde; Log `TANK-QUELLE`, Wechsel setzt die Rate-Basis zurück; Stufenschwellen `SENSOR_TANKx_STAGE_*_MV` (im Fahrzeug eingemessen 2026-12-27, Grau vorläufig bis zur Tankreinigung, Rohwerte `st1_mv`/`st2_mv` in `/api/data`). Bei Stufensonde keine Verbrauchsrate (`*_rate*`, `*_rest_h` = 0), leer und nicht gesteckt sind nicht unterscheidbar.
- Nicht angeschlossen: < 1V → `nc=true`

## ESP-NOW-Protokoll (Topic-basiert)
Ein JSON-Frame pro ESP-NOW-Paket, max. 250 Byte (`WOMO_ESPNOW_MAX_PAYLOAD`). Kanal = WLAN-Kanal, sonst `WOMO_ESPNOW_CHANNEL_FALLBACK` (`firmware/shared/womo_config.h`). Kopplung + Verschlüsselung (seit 2026-10-25): Jedes Board speichert die MAC der Gegenstelle im NVS (`espnow_peer`/`mac`) und nimmt Nutzdaten **nur per verschlüsseltem Unicast** (CCMP, `WOMO_ESPNOW_PMK`/`LMK` aus `womo_credentials.h`) von ihr an. Broadcast ist nicht verschlüsselbar und trägt nur den Kopplungs-Beacon `{"type":"pair"}` (alle 1 s), Nutzdaten ohne Kopplung werden nicht gesendet (`ESP_ERR_INVALID_STATE`). Kopplungsfenster: beide, solange keine Gegenstelle gespeichert ist; Display 60 s nach „Neu koppeln“ (Einstellungen > Service), schließt beim ersten verschlüsselten Frame; Sensorboard, solange seit `WOMO_ESPNOW_LINK_DEAD_MS` (10 s) nichts vom Display kam. Im Fenster wird ein fremder Beacon als neue Gegenstelle übernommen. Konstanten in `firmware/shared/womo_config.h`. Sobald seit Boot ein Frame vom gekoppelten Display kam (Display sendet alle 2 s `hb`), schaltet das Sensorboard die Topics frei und sendet einen Initial-Burst aller Topics. Round-Robin, max. 1 Topic pro 100 ms. Jedes Frame enthält `seq`, optional `need_ack`; Kommandos werden mit `{ type:"cmd_ack", ack_seq, status, cmd, err? }` quittiert. `hello`/`hb` sendet das Sensorboard nicht mehr (Diagnose steckt in `ctrl`).

**Eco-Modus (seit 2026-10-25, `hal/power_mode.c`):** Das Display schickt in jedem `hb` das Feld `eco` (`true` = Hintergrundlicht aus – Ruhezeit, Taste oder Automatik; bei Änderung sofort). Ohne Landstrom (`ac_present`) spart das Sensorboard dann: BLE-Scan nur in Fenstern (GasBee-Burst-Takt gelernt, Ruuvi alle `SENSOR_ECO_RUUVI_PERIOD_S`), Topics mit `WOMO_TOPIC_*_ECO_INTERVAL_MS`. `ctrl.eco:true` meldet den aktiven Modus. Ohne `hb` für `SENSOR_ECO_REQUEST_TIMEOUT_MS` → Normal. Zurück auf Normal: alle Topics sofort einmal. WLAN und BNO055 bleiben seit 2027-01-01 an, damit Parkhilfe und Dashboard auch bei dunklem Display gehen (`SENSOR_ECO_WIFI_OFF`, `SENSOR_ECO_IMU_SUSPEND` = 0). Stufen einzeln abschaltbar (`SENSOR_ECO_*` in `sensor_config.h`). Immer aktiv: Takt 80–240 MHz (`CONFIG_PM_ENABLE`, `SENSOR_PM_DFS_ENABLE`), kein Light Sleep. Eco-Intervalle: `ctrl`/`elec` 10 s, `bat` 30 s, übrige 60 s.

| Topic | Intervall | Felder |
|---|---|---|
| `ctrl` | 2 s (Eco 10 s) | `pwr_on` (12V-Sense GPIO14, s. u.), `radio_on`, `ac_present`, `uptime`, `heap`, `ssid` (verbundenes WLAN, leer = keins); optional: `eco` (nur `true`), `rtc_bat_low`, `rtc_bat_switched`, `rssi`, `wifi_trial` |
| `imu` | 2 s | `yaw_deg`, `pitch_deg`, `roll_deg`, `hdg`, `cal:{sys,gyro,acc,mag}`, `calibrated`, `ts` |
| `bat` | 5 s | `b1`, `b2` (Volt), `nc1`, `nc2` |
| `tank` | 10 s | `t1`, `t2` (%), `nc1`, `nc2`, `t1_l`, `t2_l` (Liter), `t1_rate1h`, `t1_rate2h`, `t1_rest_h`, `t2_rate1h`, `t2_rate2h`, `t2_rest_h` `s1`, `s2` (aktive Quelle `"V"` Votronic / `"B"` TankBee / `"S"` Stufensonde; bei `"S"`: `t1`/`t2` nur 0/25/50/75/100, Rate-Felder 0) |
| `hx` | 10 s | `src` (`hx`/`ble`/`none`), `a`, `b` (kg, optional), `sum` (optional), `nc`, `ts`; nur bei `src:"ble"` je Flasche `batt_a_mv`/`batt_a_pct`, `chg_a`, `cal_a`, `cfg_a` (nur wenn an USB/Konfigurationsmodus, analog `_b`) |
| `gas` | 10 s | `src`, `active` (0 Vorne, 1 Hinten, -1 keine), `net` (Restgas), `rate?` (kg/h, 12-h-Durchschnitt, 0 = unter 25 g/h, fehlt = noch unbekannt), `rest_h`, `net_a`, `net_b`, `cap_kg`, `pct`, `pct_a`, `pct_b` |
| `bme_in` | 10 s | `chip` (`bme680`/`bme280`/`bme260`/`ruuvi`), `addr`?, `temp_c`, `rh_pct`, `press_hpa`, `ts`; BME680 zusätzlich: `gas_kohm`? (wenn Gas gültig) sowie `iaq`, `iaq_acc` (0–3), `eco2_ppm`, `bvoc_ppm` – erst nach BSEC-Burn-in (fehlen während der Stabilisierung); bei Ruuvi-Fallback zusätzlich `batt_mv`? |
| `bme_out` | 10 s | `chip`, `addr`?, `temp_c`, `rh_pct`, `press_hpa`, `ts`, `press_trend_state`?, `press_trend_hpa_h`?, `gas_kohm`? (wenn Gas gültig); **kein `iaq`/`eco2`/`bvoc` für den Außensensor**; bei Ruuvi-Fallback zusätzlich `batt_mv`? |
| `elec` | 1 s | `v_bus` (V), `i_a` (A), `p_w` (W), `v_shunt_mv` (mV), `ts`; `nc=true` wenn INA226 nicht gefunden |
| `ruuvi_scan` | nur auf Anfrage | ein Frame pro Tag: `sid`, `idx`, `cnt` (0 = keiner) + `mac`, `rssi`, `temp_c`, `has_pressure`, `age_s` – alle gesehenen Ruuvi-Tags (ungefiltert), Antwort auf `cmd:"ruuvi_scan_request"` |
| `gasbee_scan` | nur auf Anfrage | ein Frame pro GasBee: `sid`, `idx`, `cnt` (0 = keine) + `mac`, `rssi`, `weight_kg`, `batt_mv`, `batt_pct`, `chg`, `cal`, `cfg`, `bee_seq`, `age_s` – alle gesehenen GasBees (ungefiltert), Antwort auf `cmd:"gasbee_scan_request"` |
| `gasbee_cal_result` | nach `gasbee_cal` | `step` (`zero`/`ref`), `ok`, `err` (0 ok, > 0 ATT-Fehler der GasBee, < 0 Sensorboard-Fehler, s. `gasbee_gatt_cal.h`), `msg` |
| `tankbee` | 10 s (Eco 60 s), nur mit zugeordneter TankBee | je zugeordnetem Tank ein Objekt `fresh`/`grey`/`black`: `lvl` (%, nur wenn gültig), `mv`, `bat` (%), `fl` (Bitfeld `WOMO_TANKBEE_FL_*` in `womo_config.h`: 1 aktuelle Daten, 2 kalibriert, 4 lädt, 8 USB, 16 Sensor ok, 32 Messbereich überschritten; 0 = keine aktuellen Daten) |
| `tankbee_scan` | nur auf Anfrage | wie `gasbee_scan`, statt `weight_kg` der Füllstand `lvl` (%), Antwort auf `tankbee_scan_request` |
| `cfg` | 10 s (Eco 60 s) | `crc` – CRC-32 über die genutzte Gerätezuordnung (GasBee A/B, Ruuvi innen/außen, bei Belegung TankBee Frisch/Grau/Fäkal, `firmware/shared/womo_cfg_sync.h`); Display sendet bei Abweichung `gasbee_config`, `ruuvi_config` und `tankbee_config` neu (höchstens alle `WOMO_CFG_SYNC_RETRY_MS`); `fw` = eigene Firmware-Version (OTA-Vergleich im Display); `rst` = Startgrund (`poweron`, `sleep`, `sw`, `panic`, `wdt`, `brownout`, `ext`, `usb`, `other`) |
| `ota` | bei Änderung | Stand des Firmware-Updates nach `cmd:"ota_start"`: `state` (`run`/`done`/`error`), `pct` (0–100, -1 = Größe unbekannt), `err` (`no_wifi`, `http`, `version`, `verify`, `flash`, `no_mem`) – `done` = geprüft, Neustart folgt |

**Ruuvi-MAC-Konfiguration:** Display → Sensorboard `cmd:"ruuvi_config"` (`indoor_mac`, `outdoor_mac`) setzt den MAC-Filter des Ruuvi-BLE-Scanners zur Laufzeit und persistiert ihn in NVS (`ruuvi_cfg`); leer = Slot deaktiviert. Kein Compile-Time-Default mehr. Ohne Kabelsensor und ohne Ruuvi-Empfang seit `SENSOR_RUUVI_STALE_S` (300 s) fehlt in `bme_in`/`bme_out` das Feld `chip` = kein Sensor, das Display zeigt „--“ (seit 2026-12-29).

### GasBee BLE (Gaswaage, Advertising-Format v1)

Quelle der Vorgabe: `firmware/gasbee_nrf` (XIAO nRF52840; GasBee und TankBee liegen seit 2026-12-29 im privaten Repo `womo-bees`, Pfade `firmware/gasbee_nrf`, `firmware/tankbee_nrf` und `hardware/Gaswaage` meinen dieses). Das Sensorboard **scannt passiv** (`bee_ble_scanner.c`, gemeinsam mit der TankBee). Verbunden wird nur zur Kalibrierung, wenn die GasBee an USB hängt (`gasbee_gatt_cal.c`).

- GasBee misst alle 5 min (Testmodus: 1 min) und sendet danach 10 Advertising-Pakete im 1-s-Abstand, alle mit derselben `seq`. Ausgewertet wird nur das erste Paket einer neuen `seq` (jede `seq` ≠ der letzten gilt als neu).
- Erkennung: Complete Local Name `"GasBee"` + Manufacturer Data mit Company-ID `0xFFFF` (SIG-reserviert für Tests/interne Nutzung) und Format-Version 1. Unbekannte Version → Paket verwerfen.
- Unterscheidung mehrerer GasBees per (random static, fester) BLE-Adresse → Zuordnung Flasche A/B per MAC.

| Byte (nach Company-ID) | Typ | Feld | Ungültig |
|---|---|---|---|
| 0 | uint8 | Format-Version = 1 | – |
| 1–2 | int16 LE | Bruttogewicht der Waage in 10 g (±327,67 kg), ohne Tara | `0x8000` |
| 3–4 | uint16 LE | Akkuspannung in mV | `0xFFFF` |
| 5 | uint8 | Sequenzzähler, +1 pro Messzyklus (255 → 0) | – |
| 6 | uint8 | Flags: Bit 0 HX711 ok, Bit 1 Akku lädt, Bit 2 kalibriert, Bit 3 Konfigurationsmodus (USB angesteckt, Sekundentakt, Messung alle 5 s, verbindbar), Bit 4–7 reserviert (ignoriert) | – |

Tara, Voll-Referenz, Netto, Füllstand und Verbrauchsrate berechnet das Sensorboard genau wie beim Kabel-HX711. Akku-% per LiPo-Kennlinie `SENSOR_BEE_LIPO_CURVE` (TODO: am echten Akku verifizieren). Veraltet nach `SENSOR_BEE_STALE_MS` (2 Zyklen + Sendefenster) ohne neue `seq`.

**Quellenwahl (`sensors/gas_source.c`):** Beide Flaschen einer GasBee zugeordnet → HX711 aus (keine Messung, keine Fehlermeldungen). Sonst: HX711-Modul am Kabel vorhanden (DOUT antwortet) → HX711 liefert A+B (Vorrang). Sonst GasBee A/B, sofern aktuell. Sonst `nc`. Eine fehlende Wägezelle bei vorhandenem HX711-Modul ist nicht erkennbar – dieser Mischbetrieb ist nicht vorgesehen. Beim Wechsel HX711 ↔ GasBee wird die Basis der Verbrauchsrate neu gesetzt.

**nc vs. leer (`gas`-Topic `nc_a`/`nc_b`):** GasBee: `nc` nur, wenn keine aktuellen Werte kommen (veraltet, HX711-Fehler-Flag oder **unkalibriert**); gültiger Wert unter `SENSOR_GAS_NO_BOTTLE_THRESHOLD_KG` (1 kg, keine Flasche auf der Waage) = **leer** → `pct_a` 0, Gas-Alarm im Display. HX711 am Kabel: unter Schwelle weiterhin `nc` (abgesteckte Wägezelle sonst nicht erkennbar). Leere Waage wird weder als aktive Flasche gewählt noch als Voll-Referenz übernommen.

**Gasentnahme je Flasche (`sensors/gas_usage.c`, neu 2027-01-01):** Alle 10 min ein Gewicht, geglättet per Median über 2 h, daraus stündlich ein Verlaufswert. Verbrauch = Differenz zum Stand vor 12 h (`GAS_USAGE_HOURS`), erster Wert ab 6 h Abstand, unter `WOMO_GAS_RATE_MIN_KGPH` (25 g/h, Schwankung der unbenutzten Flasche) `rate` 0. Die frühere Rechnung aus 50-g-Schritten zeigte etwa das Doppelte. `active` wählt der Nutzer mit `gas_select` (`slot` 0 Vorne, 1 Hinten; im NVS, `gas`-Topic kommt sofort), ohne Auswahl gilt Vorne bzw. die vorhandene. Automatische Erkennung (`sw`) und Leckverdacht (`leak`) wurden entfernt: Die unbenutzte Flasche schwankt um bis zu 0,6 kg, und im Sommer ist der Verbrauch zu klein. Zunahmen ab 1 kg und Abnahmen ab 1 kg mit über 1 kg/h gelten als Flaschentausch (Verlauf neu). `net`, `pct` und `rest_h` rechnen nur mit dem Gas, `net_a`/`net_b` sind brutto. Kein Ersatz für einen Gaswarner.

**Verbrauch über Ausschalt-Lücken:** Verlauf und gewählte Flasche stehen mit Uhrzeit im NVS (`gas_state`/`gas2`, stündlich und bei Ereignis). Nach dem Start läuft die Rechnung weiter, Lücken bleiben leer; was älter als 12 h ist, fällt heraus.

**TankBee (Füllstand, bis zu 3×: Frisch, Grau, Fäkal):** Format in `firmware/tankbee_nrf/README.md`, Empfang im selben Scanner wie die GasBee (gleicher Takt, gleiche Veraltung). Zuordnung per `cmd:"tankbee_config"` (`fresh_mac`, `grey_mac`, `black_mac`, leer = nicht zugeordnet), Suche per `cmd:"tankbee_scan_request"` (optional `cfg_only`). Der Füllstand gilt nur kalibriert und mit Sensor-Flag. Rang bei Frisch und Grau: Votronic, TankBee, Stufensonde (`tank_read()` in `espnow_modem.c`); fällt die TankBee aus, übernimmt die Stufensonde. Fäkal kommt nur von der TankBee und steht nur im Topic `tankbee`. Die Verbrauchsrate rechnet bei `"B"` nur mit neuen Messungen (alle 5 min). Die Tankart im Advertising wird nicht ausgewertet, es zählt die MAC. Kalibrierung vorerst per nRF Connect.

**GasBee-MAC-Konfiguration:** Display → Sensorboard `cmd:"gasbee_config"` (`bottle_a_mac`, `bottle_b_mac`), NVS `gasbee_cfg`; leer = Slot deaktiviert. `cmd:"gasbee_scan_request"` → Antwort-Topic `gasbee_scan`.

**Abgleich der Zuordnung (seit 2026-11-30):** Das Display ist Quelle der Wahrheit für GasBee-, TankBee- und Ruuvi-Zuordnung. Das Sensorboard meldet im Topic `cfg` eine CRC-32 über die aktiven MAC-Filter (`firmware/shared/womo_cfg_sync.h`); weicht sie von der des Displays ab, sendet das Display `gasbee_config`, `ruuvi_config` und `tankbee_config` erneut. Ein neues oder neu geflashtes Sensorboard bekommt seine Zuordnung so automatisch.

**Einrichten und Kalibrieren (Display-Assistent):** Der Nutzer tippt bei Flasche A/B auf „Einrichten“ und steckt die GasBee an USB. Das Display fragt alle 2 s `gasbee_scan_request` mit `cfg_only` ab; nur GasBees mit Bit 3 (an USB) werden gemeldet, fremde GasBees in Reichweite bleiben außen vor. Genau eine gefunden → Zuordnung per `gasbee_config`. Kalibrierung: `gasbee_cal_start` (Flasche `nc`, kein Alarm durch leere Waage), `gasbee_cal` `zero` (0x2B11 = 01), `gasbee_cal` `ref` mit `g` (0x2B12 = uint32 LE Gramm), `gasbee_cal_end`. `gasbee_gatt_cal.c` verbindet gezielt per MAC (Adresstyp aus der Scan-Liste), sucht Service `4a5b6c7d-8e9f-0a1b-2c3d-4e5f60718293` und die Characteristic per UUID, schreibt und trennt sofort. Timeout `SENSOR_GASBEE_CAL_TIMEOUT_MS`. Der Write bestätigt nur das Format; das Display prüft den Erfolg am Advertising (Bit 2 = 1, mindestens 2 Messzyklen nach dem Write, Gewicht ±1 % bzw. ±50 g zur Eingabe).

**`press_trend_state`-Werte:** `fall_fast` / `fall_slow` / `steady` / `rise_slow` / `rise_fast`
(bevorzugt 3h-Fenster, Fallback 1h; ab 4 bzw. 12 Samples à 15 min verfügbar)

**BME680 IAQ / `iaq_acc`:** BSEC braucht einen Burn-in – `iaq`/`eco2_ppm`/`bvoc_ppm` werden erst
gesendet, wenn ein IAQ-Wert vorliegt (ca. 5 min, fabrikneuer Sensor 20–30 min). `iaq_acc` läuft
0 → 3 (0 = nicht stabilisiert, 1 = unsicher, 2 = mittel, 3 = kalibriert); Stufe 3 typ. nach
einigen Stunden, das Auto-Kalibriermodell ist nach ~4 Tagen Dauerbetrieb voll eingeschwungen
(4d-Config). Der BSEC-State wird bei jeder Verbesserung der Accuracy und alle 10 min im NVS
gesichert, sodass ein Neustart nahe der zuletzt erreichten Genauigkeit beginnt. Voraussetzung ist
der exakte 3-s-Takt (siehe `CLAUDE.md`, BSEC-Takt); ohne ihn bleibt `iaq_acc` auf 0. Das Display nutzt IAQ erst ab `iaq_acc >= 2` für Alarme.

**12V-Bordnetz (bistabiles LBE-Relais):** `cmd:"pwr_12v_on"` / `pwr_12v_off` löst je einen
Relais-Puls von `SENSOR_PWR_12V_PULSE_MS` (500 ms) aus – dieselbe Konstante für Boot-EIN-Puls,
Laufzeit-Puls und Deep-Sleep-AUS-Puls. Das ctrl-Feld `pwr_on` meldet bei aktivem
`SENSOR_PWR_12V_SENSE_ENABLE` den an GPIO14 **gemessenen** Zustand statt nur des kommandierten;
`SENSOR_PWR_12V_SENSE_GRACE_MS` (2500 ms) nach jedem Puls wird noch der kommandierte Zustand
gemeldet, bis die 12V-Schiene eingeschwungen ist. Polarität: `SENSOR_PWR_12V_SENSE_ACTIVE_HIGH`
(TODO: per Messung verifizieren).

**Platinenrevision:** `SENSOR_BOARD_REV` in `sensor_config.h` (5 = Rev 0.5, 6 = Rev 0.6/0.6a, verbaut: 6). Ab Rev 0.6 sind 12V EIN/AUS getauscht (GPIO12 = EIN, GPIO11 = AUS); der Wert steuert das automatisch. Beim Einbau von Rev 0.6 auf 6 stellen, sonst schaltet das Relais verkehrt herum. Beim Start loggt die Firmware `Platine Rev N (12V EIN=GPIOx, AUS=GPIOy)`.

⚠️ **Bekannter Hardware-Bug (2026-09, Rev 0.5):** Die Treiber Q1/Q2 für J7 „12V EIN"/„12V AUS" sind mit
IRLML2244 (P-Kanal, High-Side, schaltet +12V) bestückt. Der EBL erwartet an diesen Pins aber
Pull-to-GND (Low-Side). Das Relais schaltet dadurch nicht – unabhängig von Pulslänge oder Sense.
Fix: Q1/Q2 → IRLML6244 (N-Kanal, gleiches SOT-23-Pinout), sofern Source bereits an GND liegt.
In Rev 0.6 behoben: Q6/Q7 = IRLML6244 (N-Kanal, Source an GND) an J5.1/J5.2 – auf Hardware noch nicht getestet.

⚠️ **INA226 auf Rev 0.6:** Sense-Eingänge durch Schaltplanfehler kurzgeschlossen, Messwerte erst nach Umbau sinnvoll (behoben in Rev 0.6a). Details: `hardware/schematics/Sensorboard/memory-bank/`.

**WiFi-Passwort-Anfrage:** Bei fehlenden WLAN-Zugangsdaten sendet das Sensorboard `type:"wifi_pass_request"` per ESP-NOW.

**WLAN-Wechsel (`wifi_config`):** `sensor_wifi_set_credentials()` verbindet sofort mit den neuen Daten, speichert sie aber erst nach `IP_EVENT_STA_GOT_IP` im NVS. Nach `SENSOR_WIFI_RETRY_MAX` Fehlversuchen geht es zurück auf die gespeicherten Daten (kein `wifi_pass_request`, keine Pause). Gleiche Daten wie im laufenden Test oder wie bereits verbunden lösen nichts aus (Display wiederholt das Kommando bis zum ACK).

## Web-Dashboard (HTTP, Port 80)

Erreichbar unter `http://Womo-Sensor.local/` nach WiFi-Verbindung mit RUTX11.

| Endpunkt | Methode | Beschreibung |
|---|---|---|
| `/` | GET | Weiterleitung auf `/dashboard.html` |
| `/dashboard.html` | GET | Vollständiges Steuer- und Sensor-Dashboard |
| `/horizon.html` | GET | Horizont-/Parkhilfe-Anzeige (Hoch- und Querformat, Antippen = Vollbild) |
| `/api/status` | GET | Systemstatus (JSON) |
| `/api/data` | GET | Aktueller Sensor-Snapshot (JSON) |
| `/api/imu` | GET | IMU-Snapshot (JSON) |
| `/api/cmd` | POST | Steuerkommandos (JSON, gleiche `cmd`-Syntax wie über ESP-NOW). **Ohne Anmeldung, daher nur Freigabeliste:** `radio_on/off`, `gas_bottle_replace`, `gas_select`, `imu_zero`, alles andere (u. a. `pwr_12v_*`, `wifi_config`, Sensor-Konfiguration) → HTTP 403. Das Dashboard zeigt 12V nur noch an und hat kein WLAN-Formular mehr. |

Statische Dateien (HTML, PNG, favicon) liegen in `web/` und sind per `EMBED_FILES` in die App eingebettet (`s_web_files` in `sensor_http.c`, neue Datei dort und in `main/CMakeLists.txt` eintragen). Seit dem OTA-Umbau gibt es keine SPIFFS-Partition mehr: ein Update bringt Firmware und Webseiten immer gemeinsam. `/api/status` liefert zusätzlich `fw` (Firmware-Version, Tooltip am WLAN-Symbol).

## Firmware-Update (OTA)

Das Display stößt das Update an (`cmd:"ota_start"` mit `version`), das Sensorboard lädt `sensorboard.bin` des GitHub-Releases selbst über sein WLAN (`network/ota_update.c`, `esp_https_ota`) und meldet den Fortschritt im Topic `ota`. Das Image muss mit dem Projektschlüssel signiert sein. Der Neustart (`ota_restart()`) hält die Display-5V (GPIO7) per `gpio_hold_en()` fest, `app_main()` erkennt den Software-Neustart (`ESP_RST_SW`) und bleibt wach statt in den Kaltstart-Schlaf zu gehen. Nach dem Neustart gilt es erst als gültig, wenn das Display wieder Frames schickt (`ota_update_confirm()` in `modem_handle_display_ready()`); sonst nach `SENSOR_OTA_CONFIRM_TIMEOUT_MS` (5 min) Neustart → Rollback auf die alte Version. Partitionen, Schlüssel, Release: `firmware/shared/OTA.md`.

## Core Dump bei Absturz

Seit 1.1.6 schreibt das Sensorboard bei einem Absturz einen Core Dump (ELF) in die Partition `coredump` (128 KB). Beim nächsten Start steht eine Kurzfassung im Log (`Core Dump vom letzten Absturz: Task … PC … Backtrace: …`), der Startgrund `panic`/`wdt` erscheint im Display (Einstellungen > Software). Vollständig auslesen, solange kein neuer Absturz ihn überschrieben hat:

```bash
cd firmware/sensorboard
idf.py -p /dev/ttyESP_SENSOR coredump-info                              # mit build/womo_sensorboard.elf
idf.py -p /dev/ttyESP_SENSOR coredump-info --prog dist-ELF-Pfad.elf     # per OTA installierte Version
```

Die ELF-Datei muss exakt zur laufenden Version passen: per USB geflasht → `build/`, per OTA installiert → `dist/release-<version>/sensorboard.elf` (legt `tools/release.sh` ab).

## NVS-Namespaces

| Namespace | Key(s) | Inhalt |
|---|---|---|
| `bno055` | `calib`, `pr_zero` | Kalibrierungsoffsets, Pressure-Zero |
| `bme680` | `press_hist` | Luftdruck-Historie (96 Samples / 24h) |
| `bsec` | `state_in_<addr>_v<n>` | BSEC IAQ State (sensorspezifisch, z.B. `state_in_77_v4`) |
| `gas_state` | `gas2` | Voll-Referenzen, Bezugsgewichte, Raten, letzte Flaschenwechsel mit Uhrzeit. Alter Schlüssel `gas` wird nur für die Voll-Referenzen gelesen |
| `tank_state` | `tank1`, `tank2` | Tank-Verbrauchsraten |
| `wifi_cfg` | `ssid`, `pass` | WLAN-Zugangsdaten (RUTX11) |
| `ruuvi_cfg` | `indoor_mac`, `outdoor_mac` | MAC-Filter Ruuvi-BLE-Scanner (vom Display konfiguriert) |
| `gasbee_cfg` | `bottle_a_mac`, `bottle_b_mac` | Zuordnung GasBee → Flasche A/B (vom Display konfiguriert) |
| `tankbee_cfg` | `fresh_mac`, `grey_mac`, `black_mac` | Zuordnung TankBee → Frisch/Grau/Fäkal (vom Display konfiguriert) |

> **INA226 Kalibrierung:** `SENSOR_INA226_SHUNT_MOHM` in `sensor_config.h` auf den verbauten Shunt-Widerstand (mΩ) setzen. `SENSOR_INA226_MAX_CURRENT_A` bestimmt die Auflösung (Current_LSB = MAX_CURRENT / 32768 A). Maximale Shuntspannung: ±81,92 mV → I_max = 81,92 mV / R_shunt. Die Library `k0i05/esp_ina226` liest Shunt- und Stromregister ohne Vorzeichen; `ina226_fix_sign()` in `ina226_sensor.c` korrigiert das.

> **BSEC State Version:** Bei Tausch des Indoor-BME680 `SENSOR_BME680_BSEC_STATE_VERSION` in `sensor_config.h` hochzählen, damit kein alter Baseline-State auf den neuen Sensor angewandt wird.

## Projektstruktur

```
main/
├── app_main.c              Startup, Task-Orchestrierung
├── sensor_config.h         Pin-Belegung, Kalibrierung, Konstanten
├── hal/
│   ├── sensor_i2c_bus      I2C-Bus Init
│   ├── deep_sleep          Touch-Wakeup, Deep-Sleep
│   └── power_mode          Taktanpassung, Eco-Modus (Display-Licht aus, kein Landstrom)
├── sensors/
│   ├── analog_sensor       ADC (Batterien, Tanks), Median-of-3-Mittelung
│   ├── bme680_sensor       BME680/BME280/BME260 + BSEC + Drucktrend
│   ├── bno055_sensor       IMU + Kalibrierung
│   ├── hx711_sensor        Wägezellen (Gas, Kabel)
│   ├── gas_source          Quellenwahl Gasgewicht: HX711 (Vorrang) oder GasBee
│   ├── gas_usage           Gasentnahme je Flasche, Auswahl der benutzten Flasche
│   └── ina226_sensor       INA226 Strom-/Leistungsmessung Eigenverbrauch
├── network/
│   ├── espnow_modem        JSON-Serialisierung aller Topics, Kommandos, ACK, Steuerlogik
│   ├── espnow_transport    ESP-NOW-Transport, Kopplung + Verschlüsselung
│   ├── ble_manager         NimBLE-Stack, passiver Scan, Advertising-Dispatch
│   ├── ruuvi_ble_scanner   Ruuvi DF5 (Innen/Außen)
│   ├── bee_ble_scanner     GasBee + TankBee Advertising v1
│   ├── gasbee_gatt_cal     GATT-Client nur für die GasBee-Kalibrierung (USB-Modus)
│   ├── ota_update          Firmware-Update per HTTPS (GitHub Release), Rollback-Schutz
│   └── wifi/
│       ├── sensor_wifi     STA-Verbindung (RUTX11), NVS-Credentials
│       └── sensor_http     HTTP-Server (Dashboard, Parkhilfe, API)
└── time/
    ├── rtc_pcf8523         RTC-Treiber (PCF8523)
    └── time_sync           NTP + RTC-Sync
```

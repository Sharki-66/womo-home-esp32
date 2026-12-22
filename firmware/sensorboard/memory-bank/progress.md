# Progress – WoMoHome Sensorboard

*Stand: 2026-12-22, Firmware 1.1.7 (per OTA), Platine Rev 0.6, im Ducato verbaut*

## Fertig (produktiv)

| Feature | Anmerkung |
|---|---|
| ESP-NOW-Protokoll (Topic-basiert, ersetzt RS485 2026-06) | Round-Robin, ACK, Kopplung + Verschlüsselung (CCMP) |
| OTA-Update (`ota_start`, GitHub Releases) | Seit 1.1.x produktiv, 1.1.7 per OTA (2026-12-18); Core Dump bei Absturz |
| GasBee nRF per BLE-Advertising v1 | Flasche A/B, Einrichten + Kalibrieren am Display (GATT nur zur Kalibrierung) |
| Eco-Modus | Läuft, spart nur ~0,1 W (siehe unten) |
| BME680 (innen, 0x76) + BSEC | IAQ, CO2eq, VOCeq, Drucktrend |
| BME280/BME260 (außen, 0x77) | Drucktrend (1h/3h), 96-Sample-History |
| BNO055 IMU | Euler, Heading, Kalibrierungsstatus, NVS |
| HX711 Wägezellen (Gas A+B) | 3-Sample-Mittel, EMA-Rate, NVS-Persistenz |
| INA226 Strom/Leistung | `elec`-Topic, Eigenverbrauch Sensorboard/Display |
| Analog ADC (Bat + Tank) | Median-of-3, Kalibrierung, NC-Erkennung |
| 12V Bordnetz Steuerung | Bistabiles Relais, Puls `SENSOR_PWR_12V_PULSE_MS` (500 ms), `ctrl.pwr_on` = GPIO14-Sense (echter Ist-Zustand). Rev 0.6: N-Kanal Q6/Q7, EIN/AUS-Pins getauscht (`SENSOR_BOARD_REV`). Im Ducato am EBL getestet 2026-12-22: Ein/Aus schaltet, Blitz-Button zeigt den Zustand richtig (Sense-Polarität bestätigt) |
| Multimedia-Steuerung | N-MOSFET GPIO13, im Ducato getestet 2026-12-22 |
| Landstrom-Erkennung (`ctrl.ac_present`) | Im Ducato getestet 2026-12-22, Anzeige am Display korrekt |
| Display 5V (GPIO7 → Q5 → Q4) | HIGH = EIN, LOW = AUS (neue Platine mit Q5-Treiber) |
| Deep-Sleep + Touch-Wakeup | GPIO6 kapazitiv, RTC-fähig |
| PCF8523 RTC | I2C 0x68, NTP-Sync nach WiFi-Connect |
| WiFi STA | NVS-Credentials, mDNS; folgt dem Netz und Kanal des Displays (2026-12-18) |
| HTTP Web-Dashboard | `/api/*`, Webdateien eingebettet (`web/`, `EMBED_FILES`), mDNS `Womo-Sensor.local`, `/api/cmd` mit Freigabeliste |
| WiFi-Credential-Request via ESP-NOW | `wifi_pass_request` → Display antwortet automatisch mit `wifi_config` aus seiner Known-List |
| Ruuvi BLE Scanner (Innen/Außen) | DF5-Decoding, Fallback für BME280/680, Batteriespannung |
| Ruuvi-MAC-Konfiguration via Display | `cmd:"ruuvi_config"` + `ruuvi_scan_request`/`ruuvi_scan`, NVS statt Compile-Time-Default |

## In Arbeit / Offen

| Feature | Status | Nächste Schritte |
|---|---|---|
| WLAN folgt dem Display: Kanalsuche, Zugangsdaten-Anfrage, ein WLAN-Task (2026-12-18), ersetzt Kanal-/Suchlogik vom 2026-12-08/17 | In 1.1.7, auf Hardware getestet (Mehrfach-AP, Neustart, Anfrage) | Tests mit UI und ohne Router: `firmware/display/memory-bank/progress.md` |
| Eco-Modus / Stromsparen (2026-10-25) | Läuft auf Hardware, Ersparnis nur ~0,1 W (Sensorboard 0,7 W, Display ~1,1 W bei Licht aus) | Display-Seite angehen (A/B/C offen). Je Stufe `elec.p_w` messen (Basis 1,8 W bei Licht aus), Ruuvi-Fensterlänge `SENSOR_ECO_RUUVI_WINDOW_S` aus Messung festlegen (TODO in `sensor_config.h`). Danach entscheiden: Phase 2 ESP-NOW-Wake-Window (`esp_now_set_wake_window`, braucht Wiederholung bis ACK am Display), Phase 3 Display-ESP sparen, BME680 ULP. |
| Gasverbrauch über Ausschalt-Lücke (≤ 1 Tag) | Seit 2026-10-18 in der Firmware | Über Nacht testen, Log `Gas-Lücke …` prüfen |
| GasBee BLE (Advertising v1, Flasche A/B) | Läuft auf Hardware (2026-10-17, Flasche A) | Empfangsquote pro seq beobachten, Quellenwechsel HX711 ↔ GasBee testen, Flasche B, LiPo-Kennlinie verifizieren, GasBee kalibrieren. Alter GATT-Client entfernt (lieferte Werte nur ins Log). |
| INA226 auf Rev 0.6 | Sense-Eingänge kurzgeschlossen (Schaltplanfehler), Umbau beschrieben in `hardware/schematics/Sensorboard/memory-bank/`; `SENSOR_INA226_SHUNT_MOHM` = 10, Vorzeichen-Korrektur (2026-12-01) | Umbau, dann gegen Netzteil prüfen |
| Original-Tanksonden LT 45x (Edelstahl-Elektroden, J2/J3) | Firmware gebaut 2026-12-04, **Hardware-Test offen** | `SENSOR_TANKx_SRC` = AUTO für beide (Votronic ab 50 mV, sonst Sonde), Quelle als `s1`/`s2` im Topic und am Display „Frisch [V]“/„Grau [S]“, Schwellen `SENSOR_TANKx_STAGE_*_MV` gerechnet (Pin 1–4 = Voll/3/4/1/2/1/4 laut Datenblatt LT 45x). Test: Brücken J2/J3 Pin 4..1 → Pin 5 (erwartet ~1650/800/380/180 mV), dann im Fahrzeug je Stufe mV aus Log `TANK-STUFE` notieren und Schwellen anpassen (Wasserwiderstand in Reihe). Rate/Restzeit bei Stufen = 0. Offen: ADC-Wert bei abgezogenem Votronic (Log `TANK-QUELLE`). Sensorboard + Display zusammen flashen. |
| GasBee-nRF-Platine Rev 0.1 | **Bestellt 2026-12-13** (JLCPCB, Nutzen `hardware/schematics/Nutzen/WoMo-Bees/`), Firmware `firmware/gasbee_nrf` unverändert | Nach Lieferung: Inbetriebnahme laut `hardware/schematics/GasBee/GasBee-nRF/memory-bank/`, Empfang am Sensorboard wie bisher (Advertising v1) |
| TankBee (Funk-Füllstand Frischwasser, FDC1004) | Platine Rev 0.1 **bestellt 2026-12-13** (zusammen mit GasBee), FDC1004-Treiber in `firmware/tankbee_nrf/` (gebaut, ungetestet), **Sensorboard-Seite nicht begonnen** | Tank-Advertising-Format v1 (Entwurf `docs/tankbee/recherche.md` Abschnitt e) festlegen, Empfang im Sensorboard (analog `gasbee_ble_scanner`), Quellenvorrang **Votronic vor TankBee vor Stufensonde** (Recherche Abschnitt h, Punkt 10), Kalibrierung leer/voll per GATT im Konfigurationsmodus (Punkt 8) |
| Licht (GPIO18) + Pumpe (GPIO17) | Zukünftiges Feature — Pins reserviert & sicher initialisiert | Auf Hardware bereits verdrahtet (`SENSOR_LIGHT_GPIO`/`SENSOR_PUMP_GPIO` in `sensor_config.h`). Boot und beide Deep-Sleep-Pfade (`app_main.c`, `deep_sleep.c`) setzen sie bereits sauber auf OUTPUT LOW (analog Multimedia, kein Hold nötig). Noch offen: Kommando-Anbindung (`cmd` z. B. `light_on`/`pump_on`), ESP-NOW-Topic-Integration, Display-UI. |
| WLAN-Wechsel als Probeverbindung + `ctrl.ssid/rssi/wifi_trial` + `wifi_config` nur mit Passwort ≥ 8 (2026-10-25) | In 1.1.7, **Hardware-Test offen** | Testliste in `firmware/display/memory-bank/progress.md` („Offene Hardware-Tests“). |
| `/api/cmd`-Freigabeliste (H1) + ESP-NOW Kopplung/Verschlüsselung (E0/E1, K1) (2026-10-25) | Läuft (Kopplung seit 2026-10-25 im Einsatz), **Einzeltests offen** | Testliste in `firmware/display/memory-bank/progress.md`. Offen: Zustellung unverschlüsselter Unicasts mit gefälschter MAC, Wiederholungsschutz (`seq`). |
| Gaswaage-Stecker ↔ J8 | Pinfolge Stecker (E+/E−/A−/A+, `hardware/Gaswaage/Gaswaage_Verdrahtung.pdf`) nicht gegen J8 geprüft | Belegung J8 im Schaltplan `hardware/schematics/Sensorboard/` nachsehen und mit dem Plan abgleichen; A+/A− vertauscht kehrt nur das Vorzeichen um |
| Platine Rev 0.6 (2026-11-22) | Verbaut, `SENSOR_BOARD_REV` = 6 (2026-12-01). Hardware-Stand: `hardware/schematics/Sensorboard/memory-bank/` | 12V EIN/AUS am EBL testen, Tank-Eingänge neu (J9/J10) prüfen |
| Display nachts 0–6 Uhr stromlos (GPIO7) | Idee, zurückgestellt (2026-10-26) | Details und offene Punkte (Alarme nachts, Aufwecken, Eco ohne `hb`) in `firmware/display/memory-bank/progress.md`, Backlog. |
| Kalibrierungs-Web-UI | Konzept | NVS-Layer + Web-Formular für HX711/Bat/Tank |
| Unterspannungsschutz 12V Bordnetz | Nicht implementiert | Bisher kein Software-Schutz: Sensorboard schaltet HS-Relais nur per Display-Kommando (`pwr_12v_on/off`), keine automatische Abschaltung bei Unterspannung der Wohnraumbatterie. Referenz: Schaudt-EBL-Elektroblöcke haben dafür einen "Batteriewächter mit Abschaltautomatik" (bei neueren Modellen z. B. 10,6V für >60s, beim EBL 262-3 nicht verifiziert). Schwelle/Zeitfenster für dieses Projekt noch festzulegen — vermutlich über die vorhandene Batteriespannungsmessung (`analog_sensor.c`, `bat`-Topic) realisierbar. |
| Echtes Aus per Touch (statt Deep-Sleep) | Idee, Entscheidung offen (2026-10-23) | Ziel: Sensorboard (und damit Display, das schon über GPIO7 geschaltet wird) stromlos. Prinzip: µA-Touch-IC (z. B. TTP223/AT42QT1010) an µA-LDO schaltet den High-Side-Schalter vor den TSR2-Wandlern ein, ESP hält sich per HOLD-GPIO selbst an und gibt ihn nach sauberem Herunterfahren (NVS/BSEC/Gas-Rate) wieder frei. Optionen: (1) diskreter Soft-Latch, (2) Controller-IC z. B. LTC2955, (3) fertiges Modul z. B. Pololu Pushbutton Power Switch HP zum Testen, (4) mechanischer Schalter. Vorab: Deep-Sleep-Strom am 12V-Eingang messen (lohnt es sich?), Rückspeisung über GPIO14/21/Tank-Eingänge prüfen, klären ob „Aus“ das LBE-Relais mit abschaltet und ob „Aus“ auch per Display-Kommando geht. Datenblattwerte (LTC2955, Pololu, TTP223, TSR2-Leerlauf) noch verifizieren. Ggf. in die nächste Platinenrevision (Q1/Q2-Fix) aufnehmen. |

## Bekannte Probleme / Einschränkungen

| Problem | Beschreibung | Workaround |
|---|---|---|
| Tanksonden: Gleichspannung an Elektroden (2026-12-04) | Rev 0.6 legt dauerhaft 3,3 V über 10k an die Edelstahl-Elektroden (LT 45x misst nur auf Tastendruck) → mögliche Elektrolyse/Belagbildung. Leer und „nicht gesteckt“ sind nicht unterscheidbar. | Beobachten; nächste Platinenrevision: Pull-up per GPIO schaltbar, nur kurz zum Messen einschalten. |
| GPIO35-37 gesperrt | Octal-PSRAM intern (N16R8) | Pins nicht verwenden |
| BSEC State nach Sensortausch | Alter State macht IAQ-Kalibrierung kaputt | `SENSOR_BME680_BSEC_STATE_VERSION` hochzählen |

## Versionsverlauf (Highlights)

| Datum | Änderung |
|---|---|
| 2026-12 | OTA-Update (1.1.x), Platine Rev 0.6 (12V-Treiber N-Kanal), Original-Tanksonden, WLAN folgt dem Display (1.1.7) |
| 2026-09 | EBL-Relais: Ursache P-Kanal-Treiber gefunden (Rev 0.5), GPIO-Hold-Fix nach Deep Sleep, Platinenschaden durch Verpolung an J7 → neue Platine |
| 2026-10 | GasBee nRF (Advertising v1, Kalibrierung per Display), Gas-Lücke, RS485-Altnamen im Code entfernt |
| 2026-06 | RS485 durch ESP-NOW ersetzt (Commit `e1eae83`), Transceiver aus Schaltplan entfernt |
| 2026-05-16 | INA226 integriert, Web-Dashboard, Memory-Bank angelegt |
| 2026-05-03 | Batterie-ADC Neukalibrierung nach Q3-Platinentausch |
| 2026-02-13 | HX711 Kalibrierung (18kg Referenz) |
| 2026-02 | RS485-Protokoll v2 (Topic-basiert), Deep-Sleep, Touch-Wakeup |

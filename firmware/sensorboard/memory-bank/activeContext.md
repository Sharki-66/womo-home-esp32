# Active Context – WoMoHome Sensorboard

*Stand: 2026-12-18*

## WLAN folgt dem Display (2026-12-18, Branch `feature/wlan-folgt-display`, auf Hardware getestet)

`sensor_wifi.c` neu: ein Steuer-Task `wifi_ctl_task` für alle Treiberaufrufe, Display meldet im `hb` Kanal + Netz, Sensorboard verbindet nur auf dem Display-Kanal, sucht das Display nach 30 s Stille auf allen Kanälen, holt Zugangsdaten per `wifi_pass_request`, ACK zu `wifi_config` vor dem Wechsel. Anlass und Tests: `firmware/display/memory-bank/`. Ersetzt den Abschnitt „ESP-NOW-Kanal ohne Router (2026-12-17)“ darunter. **Mit Display zusammen flashen.**

## ESP-NOW-Kanal ohne Router (2026-12-17, nicht gebaut)

Anlass: Display meldete beim WLAN-Wechsel ohne RUTX11 „Sensorboard nicht erreicht“, danach getrennt. Sensorboard-Teil: `wifi_park_channel()` setzt ohne bekannten Kanal jetzt wirklich `WOMO_ESPNOW_CHANNEL_FALLBACK` (vorher nur geloggt), Kanal der letzten Verbindung im NVS (`wifi_cfg`/`home_ch`), `espnow_transport_init()` parkt über `sensor_wifi_park_channel()`. Display-Teil und Tests: `firmware/display/memory-bank/`. Offen (zurückgestellt): Sensorboard sucht das Display auf allen Kanälen, wenn beide auf verschiedenen gespeicherten Kanälen sitzen. **Mit Display zusammen flashen.**


## Hardware-Stand 2026-12-13 (keine Firmware-Änderung)

- GasBee-nRF Rev 0.1 und TankBee-nRF Rev 0.1 sind als gemeinsamer Nutzen bei JLCPCB bestellt (`hardware/schematics/Nutzen/WoMo-Bees/`).
- Website: BME680-Halter (Kammer mit Raster) mit neuem Kartenbild und 3D-Ansicht (Modul und Splint halbtransparent); Gaswaagen-Karte ohne HX711 (gehört zur Elektronik, nicht zur Waage).
- Gaswaage-Verdrahtung (2026-12-16): Excel ersetzt durch schematischen Plan `hardware/Gaswaage/Gaswaage_Verdrahtung.svg/.pdf` (4 Wägezellen, je 3 Adern, Stecker JST XH Pin 1–4 = E+/E−/A−/A+), auf der Website als „Verdrahtung (PDF)“. Belegung von J8 dazu weiterhin ungeprüft.
- TankBee wird eine neue Quelle für den Frischwassertank: Vorrang Votronic vor TankBee vor Stufensonde, Funkformat wie GasBee (Entwurf `docs/tankbee/recherche.md` Abschnitt e). Empfang im Sensorboard ist noch nicht begonnen (siehe `progress.md`).

## Aktueller Branch
`feature/ota-update` (OTA-Update, PR nach `main` folgt)

## Laufende Arbeiten

### WLAN-Suche ohne Router schont ESP-NOW (2026-12-08, nicht gebaut)

Anlass: Bei ausgeschaltetem RUTX11 ständig „Gas/Tank/Bat: keine Daten“. Ursache (aus Code, nicht gemessen): Beide Boards versuchten dauernd zu verbinden (Sensorboard 5 × + 30 s Pause, Display Watchdog 15 s + Autoretry 30 s), jeder Versuch sucht alle Kanäle ab → ESP-NOW-Frames verloren, `ctrl` (2 s) hält die Verbindung, die 10-s-Topics fallen 3 × aus. Mit Router an keine Meldungen. Entscheidung Nutzer: Option A (Suche nur auf dem Router-Kanal) + B (Suche über alle Kanäle selten); verworfen: Grenze für „keine Daten“ anheben. Details `CLAUDE.md` (WLAN-Wiederverbindung), Konstanten `WOMO_WIFI_*` in `firmware/shared/womo_config.h`. **Sensorboard + Display zusammen flashen.**
**Test:** Router aus → über 10 min keine „keine Daten“-Meldung; Log `Router nicht gefunden`, alle 2–5 min `Suche Router auf allen Kanälen`. Router wieder an (gleicher Kanal) → beide verbinden sich innerhalb ~15 s (`Router auf Kanal N gefunden`). Neustart mit Router aus, dann Router an → Verbindung spätestens nach 2 min.

Sensorboard zusätzlich: `vTaskDelay(30 s)` im WLAN-Event-Handler (blockierte die Default-Event-Loop) ersetzt durch `wifi_reconnect_task`; Passwort-Anfrage ans Display nur noch, wenn der Router gefunden wurde.

### OTA-Update per GitHub Release (2026-12-06, laut Nutzer fertig, per PR nach main 2026-12-17)
Nutzerwunsch: Updates im eingebauten Zustand per PULL, Display prüft und installiert, jeder darf installieren. Entscheidungen: GitHub Releases als Quelle, gemeinsame Version (`firmware/VERSION`), Webdateien per `EMBED_FILES` statt SPIFFS (`spiffs/` → `web/`, keine `storage`-Partition mehr), signierte Images ohne Secure Boot (RSA-3072, keine eFuses), Rollback. Kommando `ota_start` trägt nur `version` (250-Byte-Grenze), URL aus `WOMO_OTA_IMAGE_URL_FMT`. Code: `network/ota_update.c`, Topic `ota`, `fw` im `cfg`-Topic und `/api/status`. Bestätigung in `modem_handle_display_ready()`, sonst nach 5 min Neustart → Rollback. Offen: TLS-Speicher ohne PSRAM (freier Heap beim Download im Log prüfen). Gesamtablauf: `firmware/shared/OTA.md`. **Einmal per USB flashen** (neue Partitionstabelle).
Nachträge 2026-12-07: OTA-Neustart bleibt wach + hält Display-5V (`ota_restart()`); Kaltstart-Schlaf nur nach Einschalten/Unterspannung/Deep-Sleep ohne Touch (`deep_sleep_is_cold_boot()`, Option 1 freigegeben), Startgrund im Log + `cfg.rst`; `espnow_modem`-Log auf WARN (Nutzerwunsch, `LOG_LEVEL_SENSORBOARD`, damit auch die `Heap:`-Zeile aus `ctrl` weg).
2026-12-08: Absturz kurz nach dem Update-Neustart auf 1.1.5 (Ursache offen, Details `firmware/display/memory-bank/activeContext.md`) → Core Dump in Partition `coredump` (128 KB), Kurzfassung beim Start (`coredump_report()`), Auslesen siehe README. Neue Partitionstabelle: einmal per USB flashen.
Core Dump 1.1.6 → Ursache: Start-Wettlauf (Initial-Burst vor `ruuvi_ble_scanner_init()`), Fix `espnow_modem_set_sensors_ready()` + `mutex_take()`.

### Original-Tanksonden J2/J3 (2026-12-04, gebaut, Hardware-Test offen)
Sonden = Edelstahl-Elektroden (Nutzer). Pinbelegung aus Datenblatt LT 45x Anhang A: 1 Voll, 2 3/4, 3 1/2, 4 1/4, 5 Basis (passt zu 1k/2k2/4k7/10k). Entscheidungen: `SENSOR_TANKx_SRC` = AUTO (Nutzer: Votronic hat Vorrang, Fallback auf alte Sonde). Votronic gilt ab 50 mV (Messung Nutzer: leerer 10-l-Kanister 7 mV); „nicht gesteckt“ vs. „leer“ nicht unterscheidbar, für den Fallback egal. Quellwechsel setzt Rate-Basis zurück, Rate/Restzeit bei Sonde = 0. Topic `tank` + `s1`/`s2` ("V"/"S", Frame max. ~225 Byte), Display zeigt „Frisch [V]“ / „Grau [S]“ (Nutzerwunsch). Code: `tank_read_percent()`/`tank_read_stage()` in `espnow_modem.c`, `tank_captions_update()` in `display/main/main.c`. **Sensorboard + Display zusammen flashen.**
**Teststand 2026-12-04 (Grau, Brücken J3, Basis = innerster Pin):** 0/25/50/75 % ok, 100 % zeigt 75 %. Vermutung: nur Brücke Pin 1 gesteckt (1k allein ≈ 300 mV > Schwelle 280) statt aller vier (≈ 177 mV). Offen: mit allen Brücken prüfen + mV aus `TANK-STUFE` notieren; bei Bestätigung Schwellen auf 2400/1200/700/340 mV (deckt Einzel- und Kumulativ-Brücken ab, noch nicht freigegeben).
**Test:** Frisch (Votronic dran) → `[V]`, Votronic abziehen → `[S]` + Log `Quelle V -> S`, ADC-mV ohne Votronic notieren. Grau (kein Votronic) → `[S]`, Brücken J2/J3 Pin 4..1 → Pin 5, Log `TANK-STUFE … mV -> … %` (erwartet ~1650/800/380/180 mV). Im Fahrzeug je Stufe mV notieren, Schwellen in `sensor_config.h` nachziehen.


### Abgleich Gerätezuordnung, Topic `cfg` (2026-11-30, nicht gebaut)
Anlass: neues Sensorboard hatte keine GasBee-MACs – Display-Assistent kalibriert bei schon zugeordneter MAC nur und sendet kein `gasbee_config`, einen Abgleich gab es nicht. Lösung (Option C, Nutzerentscheidung): Display = Quelle der Wahrheit, Sensorboard meldet alle 10 s (Eco 60 s) `{type:"cfg",crc}` über die aktiven Filter (`gasbee_ble_scanner_get_filter`, `ruuvi_ble_scanner_get_filter`, `firmware/shared/womo_cfg_sync.h`), Display sendet bei Abweichung `gasbee_config` + `ruuvi_config` (max. alle 30 s). Nicht in `ctrl`, weil `ctrl` mit 32-Zeichen-SSID schon ~256 Byte erreicht. **Mit Display zusammen flashen.**
**Test:** Im Display-Log keine Meldung `Zuordnung Sensorboard weicht ab`, solange beide übereinstimmen. Zuordnung im Sensorboard-NVS löschen (`idf.py erase-flash` oder anderes Board) → innerhalb ~10 s Log `GasBee-Config aktualisiert` + `Ruuvi-Config aktualisiert` am Sensorboard.

### Platine Rev 0.6 (2026-11-22, verbaut)
Neu platziert, mit Freerouting (DSN-Modus, Verjüngung aus) geroutet, alle Bahnen 0,2 mm, GND-Flächen beidseitig + 155 Stitching-Vias, DRC 0 Fehler (Ausschlüsse: starved_thermal J7.2/J3.5, Bibliothek U4/U6, Bestückungsdruck DevKit). Fertigungsdaten `hardware/schematics/Sensorboard/production/SensorBoard_Rev_0.6.zip`. Commits `3eb646a`, `be2d6e6`.
Firmware: `SENSOR_BOARD_REV` steht seit 2026-12-01 auf 6 (Rev 0.6 verbaut). Bei 6 werden 12V EIN/AUS getauscht (GPIO12 = EIN, GPIO11 = AUS, Schaltplan seit `25c2ed2` so, vom Nutzer bestätigt). Bootlog `Platine Rev N (…)`.
J5-Abgleich mit Datenblatt LT 45x (2026-11-27): Pins 1–7/10 stimmen, Licht/Pumpe im Schaltplan vertauscht (Pin 8 = Pumpe, Pin 9 = Licht) → nur Firmware korrigiert: Licht = GPIO18, Pumpe = GPIO17 (beim Nutzer unbenutzt). Schaltplan-Netze ab Rev 0.6a umbenannt (2026-12-05). Offen: J5.5 („− Fühler WB“) liegt auf GND – im Fahrzeug gegen Masse messen.
**Nach Einbau Rev 0.6 (offen):** EBL-Relais EIN/AUS testen (Q6/Q7 jetzt N-Kanal), Votronic-Tanks an J9/J10 gegen Multimeter prüfen (4k7 + Z-Diode neu), Tanksonden J2/J3 (GPIO10/9): Schwellen einmessen (s. o.).

INA226 auf Rev 0.6 misst nicht (Sense-Eingänge kurzgeschlossen, Hardwarefehler) – Details und Umbau in `hardware/schematics/Sensorboard/memory-bank/`.
Firmware: Vorzeichen-Korrektur für Shunt/Strom in `ina226_sensor.c` (`ina226_fix_sign`), weil die Library die Register als `uint16_t` liest.

### Eco-Modus / Stromsparen (2026-10-25, auf Hardware getestet)
Messung Nutzer: Gesamtsystem 3,4 W, Display-Licht aus 1,8 W. Ziel: nachts/ohne Hinschauen weniger, mit Landstrom keine Einsparung.
Neu `hal/power_mode.c`: Display meldet `hb.eco` (Licht aus, egal ob Ruhezeit 22–8 Uhr, Taste oder Automatik), Sensorboard spart nur ohne `ac_present`. Stufen (`SENSOR_ECO_*`, einzeln abschaltbar): BLE-Scan in Fenstern (GasBee-Burst-Takt gelernt in `gasbee_ble_scanner.c`, Ruuvi alle 60 s), WLAN getrennt, BNO055 Suspend, Topics langsamer (`WOMO_TOPIC_*_ECO_INTERVAL_MS`). Immer: Takt 80–240 MHz (`CONFIG_PM_ENABLE`, kein Light Sleep). `ctrl.eco` meldet den Modus. **Mit Display zusammen flashen.**
Entscheidungen: Auslöser = Hintergrundlicht aus (Option A); WLAN darf nachts aus; `hb`-Feld statt eigenem Kommando (übersteht Neustarts). Zurückgestellt: ESP-NOW-Wake-Window (Phase 2), Display-ESP sparen (Phase 3), BME680 ULP.
**Ergebnis 2026-10-25:** `hb.eco` kommt an, Topics langsamer, WLAN getrennt (ctrl ohne ssid) – Ersparnis aber nur ~0,1 W: Funk bleibt für ESP-NOW dauernd im Empfang. Aufteilung bei Licht aus: Sensorboard 0,7 W (~50 mA), Display-Board ~1,1 W → nächster Hebel Display (Optionen A stromlos via GPIO7 / B Software: Pixeltakt, DFS, Polls pausieren / C beides, Entscheidung offen). Logs `power_mode`/`sensor_wifi` unsichtbar (Default WARN, Tags fehlen in `sensor_log_init`).
**Test:** Licht aus → Log `power_mode: Modus: Eco`, `WLAN pausiert`, `BNO055 Suspend`; `elec.p_w` je Stufe vergleichen (Stufe in `sensor_config.h` auf 0). GasBee-Log `[Flasche A] seq N` muss weiter alle 5 min kommen (Takt nach 2 Bursts gelernt). Licht an → `Modus: Normal`, WLAN verbindet, Display sofort aktuell. Landstrom an → nie Eco.

### ESP-NOW Kopplung + Verschlüsselung, `/api/cmd`-Freigabeliste (2026-10-25, nicht gebaut)
`espnow_transport.c` neu: Display-MAC im NVS, nur verschlüsselter Unicast, Beacon-Kopplung, `peer_known()` = Frame vom Display seit Boot. `sensor_http.c`: Freigabeliste, sonst 403. `dashboard.html`: 12V nur Anzeige, WLAN-Formular entfernt (SPIFFS-Image geht mit dem normalen Flash mit, `FLASH_IN_PROJECT`). Details/Tests: `firmware/display/memory-bank/activeContext.md` + `progress.md`.

### wifi_config ohne Passwort abgelehnt (2026-10-25, nicht gebaut)
Passwort < `WOMO_WIFI_PASS_MIN_LEN` (8) → `ESP_ERR_INVALID_ARG`, offene Netze nicht zulässig. Als Nächstes: `/api/cmd` absichern (führt bisher jedes Kommando ohne Anmeldung aus), ESP-NOW verschlüsseln.

### WLAN-Wechsel als Probeverbindung (2026-10-25)
`sensor_wifi_set_credentials()` speichert neue Daten erst nach GOT_IP. Nach `SENSOR_WIFI_RETRY_MAX` Fehlversuchen geht es zurück auf die NVS-Daten. Doppelte Kommandos (das Display wiederholt bis zum ACK) werden ignoriert. `ctrl` meldet zusätzlich `ssid`, `rssi`, `wifi_trial`. Gegenstück im Display: Einstellungen > AP. **Mit Display zusammen flashen.**
**Test:** falsches Passwort im AP-Tab → Log `nicht erreichbar – zurück auf`; richtiges → `Neue Zugangsdaten bestätigt`.

### Gasverbrauch über Ausschalt-Lücke (2026-10-18, gebaut, nicht auf Hardware getestet)
`espnow_modem.c`: `gas_state_t` um `last_epoch_s`/`last_src` erweitert (Migration altes Layout), `gas_bridge_gap()` beim ersten Messwert nach Boot. Behebt nebenbei: `last_ts_us` (Laufzeit) aus NVS war nach Neustart unbrauchbar → Rate fror ein. Entscheidungen: Lücken-Rate direkt übernehmen, >1 Tag/ungültige Uhrzeit → Raten 0, gilt für HX711 + GasBee.
**Test:** Board über Nacht aus → Log `Gas-Lücke … überbrückt` bzw. `nicht überbrückt (Grund)`.
Risiko: RTC-Batterie leer + kein NTP → falsche, aber „gültige“ Uhrzeit.
Gleicher Fehler bei den Tanks (Rate nach Neustart eingefroren, im Log 2026-10-18 gesehen) → `tank_state_load_from_nvs()` setzt `last_ts_us = 0`, erster Messwert = neue Basis, Raten bleiben.

### GasBee einrichten + kalibrieren am Display (2026-10-18, auf Hardware getestet)
Vorgabe aus `firmware/gasbee_nrf` (Bit 3 Konfigurationsmodus per USB, GATT 0x2B11/0x2B12). Neu: `network/gasbee_gatt_cal.c` (GATT-Client nur für Kalibrierung), Kommandos `gasbee_cal_start/_end/gasbee_cal`, Frame `gasbee_cal_result`, `cfg` in `gasbee_scan`, `cfg_a/_b` in `hx`, `gasbee_scan_request` mit `cfg_only`. `ble_manager_connect()` liefert jetzt rc + Timeout-Parameter. Nebenbei: Rate-Basis nach Reset (`last_ts_us = 0`) wurde mit Uptime als dt und alter Basis gerechnet → jetzt sauber neue Basis. Entscheidungen: MAC-Liste für GasBee entfällt, Alarm/Rate nur während der Sitzung unterdrückt (nicht pauschal bei Bit 3, da GasBee dauerhaft an USB hängen kann). **Test 2026-10-18:** Assistent (Einrichten + Kalibrieren) und Ruuvi-Scan laufen. „Scan geht nicht“ war Port-Problem (Display lief noch mit alter Firmware, Flash ins Leere – VS Code hielt den Port vermutlich per Monitor fest).

### Scan-Listen: ein Frame pro Gerät (2026-10-18, auf Hardware getestet)
`gasbee_scan` mit 2 GasBees war 301 Byte > 250 → Frame verworfen, Display bekam keine Liste. Jetzt ein Frame pro Gerät (`sid`/`idx`/`cnt`) für `ruuvi_scan` und `gasbee_scan`, Display setzt zusammen. GasBee-Feld `seq` → `bee_seq` (Kollision mit Frame-`seq`). **Sensorboard und Display gemeinsam flashen.**

### GasBee: nc vs. leer (2026-10-18, gebaut, nicht getestet)
GasBee < 1 kg → leer (0 %, Alarm) statt nc; nc nur ohne Werte oder unkalibriert (`gas_source.c`). HX711 am Kabel unverändert (< 1 kg = nc). Achtung: aktuelle XIAO-GasBee meldet „unkalibriert“ → Display zeigt jetzt nc, bis sie kalibriert ist.


### GasBee per BLE-Advertising (2026-10-17, auf Hardware getestet)
Zwei GasBees (Flasche A/B, `firmware/gasbee_nrf`) liefern per Advertising-Format v1
(passiv, kein Connect; Spezifikation in `README.md`). Neu: `network/gasbee_ble_scanner.c`
(ersetzt den alten GATT-Client `gasbee_ble_client`, dessen Werte nie verwendet wurden),
`sensors/gas_source.c` (HX711-Modul vorhanden → Vorrang, sonst GasBee, sonst nc).
Kommandos `gasbee_config`/`gasbee_scan_request`, Topic `gasbee_scan`, Felder `src` +
Akku/Flags in `hx`/`gas`. BLE-Scan jetzt passiv (`SENSOR_BLE_SCAN_ITVL/WINDOW`, jetzt 50/50 ms).
Display: Tab „RTC / Temp / Gas“ mit GasBee-Zuordnung.
**Test 2026-10-17:** XIAO-GasBee (MAC lokal) als Flasche A, ohne HX711-Modul
→ Quelle `ble`, Gewicht/Akku/Flags kommen im Display an. Fix dabei: Veraltungsprüfung
in `gas_source.c` verglich µs mit ms (Wert galt nach 0,61 s als veraltet).
**Scan-Fenster (2026-10-17):** Bei 30/50 ms kamen konstant nur 2/10 Pakete pro seq an
→ `SENSOR_BLE_SCAN_WINDOW` = Intervall (50/50 ms). Ergebnis noch prüfen.
HX711 ohne Modul warnt jetzt nur einmal (Rest DEBUG).
**Offen:** Pakete pro seq im Log (`[Flasche X] seq N: k/10 Pakete`) – fällt k dauerhaft
unter 2–3, Scan-Window auf Intervall anheben. LiPo-Kennlinie am echten Akku prüfen.
`LOG_LEVEL_GASBEE_BLE` temporär INFO – nach Test zurück auf WARN.

### EBL-12V-Relais schaltet nicht – Root Cause gefunden (2026-09-13)
Firmware-seitig erledigt: `SENSOR_PWR_12V_PULSE_MS = 500` (eine Konstante für Boot-/
Laufzeit-/Sleep-Puls), `ctrl.pwr_on` liest wieder GPIO14-Sense (`SENSOR_PWR_12V_SENSE_*`
in `sensor_config.h`, Grace 2500 ms nach Puls). Build ok, noch nicht auf Hardware verifiziert.

**Eigentliche Ursache war nie die Pulslänge:** Schaltplan-Analyse (J7 „LT452 Malibu")
zeigt Q1/Q2 (Treiber für „12V EIN"/„12V AUS") als **IRLML2244 (P-Kanal)** in
High-Side-Beschaltung – legt bei aktiv +12V auf den Pin. Der EBL erwartet dort aber
**Pull-to-GND** (Relaisspule EBL-intern auf +12V, Original-Taster zieht auf Masse).
Ergebnis: keine Spannung über der Spule, Relais schaltet nie – unabhängig von
Pulslänge/Sense. Details + Fix-Vorschlag (Q1/Q2 → IRLML6244 N-Kanal, gleiches Pinout):
`progress.md` („Bekannte Probleme") und `techContext.md` (Abschnitt 12V Bordnetz).
**Update (2026-09-13):** Bauteiltausch durchgeführt – Q1/Q2 (12V EIN/AUS) von
IRLML2244 auf **IRLML6244** (N-Kanal) umbestückt. Die übrigen IRLML2244
(Licht/Pumpe/Multimedia) wurden **entfernt, nicht ersetzt** – diese Kanäle sind
damit hardwareseitig stillgelegt, bis neu bestückt wird (`modem_set_radio()`
schaltet GPIO13 weiterhin, es hängt aber nichts mehr dran).
**Noch offen:** Testergebnis, ob das EBL-Relais jetzt tatsächlich schaltet, steht
noch aus (nicht zurückgemeldet).

### Display-„Abstürze" erklärt: Portverwechslung, kein Hardware-/Brownout-Defekt (2026-09-13)
Über mehrere Sessions wiederholt aufgetretenes Bild: Display bootet nicht mehr,
Backlight/Buzzer tot, USB-Port „verschwindet". Ursache **gefunden und vom Nutzer
bestätigt**: `/dev/ttyACMx`-Nummern verschieben sich bei jedem Reconnect
(Linux-Standardverhalten) – dadurch wurde wiederholt **die Sensorboard-Firmware
versehentlich auf das Display-Board geflasht**, wenn der Sensorboard-Port gerade
nicht verfügbar war und die Portzuordnung nicht neu geprüft wurde. Erklärt das
scheinbar zufällige, mit Sensorboard-Flashes korrelierte "Zerschießen" des
Displays vollständig. **Eine zuvor diskutierte Brownout-Theorie (Spannungseinbruch
über die gemeinsame Stromversorgung beim Relais-Puls) ist damit hinfällig** –
wurde nirgends persistiert, nur zur Doku hier korrigiert.

**Fix (umgesetzt 2026-10-17, nach erneuter Verwechslung):** lokale udev-Regel
`99-esp32-womo.rules` (in `/etc/udev/rules.d/`, seit 2026-12-13 nicht mehr im Repo, lokale Kopie `tools/udev/` per `.gitignore` ausgeschlossen) legt per
USB-Seriennummer feste Symlinks an: `/dev/ttyESP_SENSOR`, `/dev/ttyESP_DISPLAY`
(GasBee C3 / XIAO nRF: Platzhalter, Seriennummern noch auslesen). Ursache war
`idf.port` = `/dev/ttyACM0` in **beiden** `firmware/{display,sensorboard}/.vscode/settings.json`
(ESP-IDF-Extension-Buttons). Jetzt `idf.port` + Tasks je Board auf den festen
Symlink; Root-`.vscode/tasks.json` (Windows-Altlast COM5/6) gelöscht. Fehlt das
Board, fehlt der Symlink → Flash schlägt fehl statt falsches Board zu treffen.
Sensorboard-Seriennummer in der Regel war noch die der alten Platine
→ korrigiert auf die der neuen Platine (per
`udevadm` ausgelesen). Bei Platinentausch Regel nachziehen.
**2026-11-30 erneut verwechselt:** `idf.port` stand in beiden `.vscode/settings.json`
(nicht in Git) wieder auf `/dev/ttyACM0`, vermutlich durch Portauswahl in der
Statusleiste der ESP-IDF-Erweiterung, die den Wert in die Ordner-Settings schreibt
und so die Workspace-Einstellung überschreibt → dort keinen Port auswählen. Neues
Sensorboard eingetragen (MAC, Werte nur in der lokalen udev-Regel), zusätzlich die UART-Ports (CH343
1a86:55d3, je Board per Seriennummer) auf denselben Symlink; pro
Board nur einen Anschluss stecken. Board am Port bestimmen: `esptool.py -p … read_mac`.
GasBee nRF (XIAO, beliebig viele): allgemeine Regel `ttyGASBEE_<Seriennummer>`
(VID/PID 2fe3:0004), Monitor mit Auswahl `tools/gasbee-monitor.sh`.

### Ruuvi-Außensensor-Debug (offen, 2026-08-25)
Außensensor wird nicht erkannt ("Keine Ruuvi-Tags gefunden!"). Bereits geklärt:
unkommitierter NVS-Config-Umbau (`ruuvi_ble_scanner.c/.h`) ist laut Nutzer
**nicht** die Ursache. Diagnose-Log eingebaut: `ruuvi_on_adv()` loggt jetzt
**jeden** erkannten Ruuvi-DF5-Tag unabhängig vom MAC-Filter (MAC, Temp, RSSI)
– markiert mit `TODO(debug, ...)`, nach Abschluss der Fehlersuche entfernen.
`LOG_LEVEL_RUUVI_BLE` in `sensor_config.h` temporär auf `ESP_LOG_INFO`
(vorher `ESP_LOG_WARN`) – nach Abschluss zurücksetzen.
Nächster Schritt: Nutzer flasht/beobachtet Monitor, prüft ob Außensensor-MAC
überhaupt in `[Scan ]`-Zeilen auftaucht.

**Ergänzender Befund (2026-08-25):** Erster Live-Test zeigte, dass gar kein
Ruuvi-Tag im Log auftaucht UND `ruuvi_scan_request` vom Display keine ACK
bekommt ("waiting for ACK for 3596 ms"), obwohl periodische Topics (bat/tank/
hb) normal ankommen. Nutzer widerspricht der zunächst vermuteten Ursache
"ESP-NOW-Kanal driftet während WiFi-Scans" (Router ist aus) – zu Recht, da
Topics nur einseitig (Sensor→Display, kein ACK nötig) funktionieren, während
`ruuvi_scan_request` einen vollen Umlauf (Display→Sensor Kommando + Sensor→
Display ACK) braucht. Fund: `LOG_LEVEL_SENSORBOARD` (steuert Tags
`espnow_modem` UND `womo_rs485_legacy`) stand auf `ESP_LOG_WARN` → die
Erfolgs-Logs für RX-Empfang (`RX: ...`) und ACK-Versand (`TX ack seq=...`)
waren unsichtbar, wir haben teilweise blind debuggt. Jetzt temporär auf
`ESP_LOG_INFO` gesetzt (sensor_config.h) – nach Abschluss zurücksetzen.
Nächster Schritt: Live-Test zeigt ob `ruuvi_scan_request` beim Sensorboard
ankommt (`RX: ...`) und ob der ACK abgeschickt wird (`TX ack seq=...`) –
daraus folgt ob reiner Funk-Paketverlust (kein Code-Bug) oder ein Empfangs-/
Sendefehler im Code vorliegt.

**Durchbruch (2026-08-25, zweiter Test):** ACK + `ruuvi_scan`-Antwort kamen
diesmal komplett + schnell an (Display-Log: `Sensor ACK für ruuvi_scan_request
(seq=12) status=ok`, 60ms später `Frame: ruuvi_scan`) — ESP-NOW-Transport
funktioniert also grundsätzlich, das war keine Transportstörung. Aber:
`segment_len=42` der Antwort entspricht einer **leeren** `tags:[]`-Liste.
Sensorboard-Bootlog bestätigt: `Ruuvi Scanner aktiv  Innen: deaktiviert
(nicht konfiguriert)  Außen: deaktiviert (nicht konfiguriert)` – NVS-Config
ist nach diesem Reboot komplett leer (beide Slots), nicht nur Außen. Wichtiger:
über das gesamte ~552s-Log seit Boot erscheint **keine einzige** `[Scan ]`-
Debug-Zeile – es wurde seit Boot kein einziges gültiges Ruuvi-DF5-Paket
empfangen, auch nicht vom früher zuverlässigen Innensensor. Verdacht: BLE-Scan
läuft evtl. gar nicht oder empfängt nichts – nicht (mehr) ein reines
Konfigurations-/Filterproblem, da die Scan-Liste unabhängig vom MAC-Filter
jeden Tag erfassen soll. `LOG_LEVEL_BLE_MANAGER` war noch auf `WARN` →
"Scan gestartet"/"Scan-Start fehlgeschlagen"-Logs aus `ble_manager.c` fehlten.
Jetzt ebenfalls auf `ESP_LOG_INFO` gesetzt.
Nächster Schritt: Live-Test zeigt ob "Scan gestartet" beim Boot erscheint und
ob danach irgendwann `[Scan ]`-Zeilen auftauchen (auch ohne Tastendruck,
periodisch bei jedem empfangenen Advertisement).

**Weiterer Fund (2026-08-25, dritter Test, Sensorboard-Bootlog):** Über 139s
seit Boot erscheint weder `ble_manager: BLE Manager initialisiert` noch
`Scan gestartet` noch `Scan-Start fehlgeschlagen` noch `[Scan ]`. Die
Fehler-Warnung `sensor_main: BLE Manager nicht gestartet (err=...)` (würde bei
`ble_manager_init() != ESP_OK` erscheinen) fehlt ebenfalls → `ble_manager_init()`
lief scheinbar durch (ESP_OK), aber sein eigenes Erfolgs-Log fehlt trotzdem.
Verdacht: `on_sync()` (NimBLE-Host-Sync-Callback, startet den eigentlichen Scan)
wird nie aufgerufen → Host kommt nie in synchronisierten Zustand. `on_sync()`
hatte bisher kein Log. Jetzt ergänzt: `ESP_LOGI(TAG, "NimBLE Host sync
abgeschlossen → starte Scan")` ganz am Anfang von `on_sync()`
(`ble_manager.c:150`, TODO-markiert). Test zeigt ob dieser Log jemals erscheint
– falls nicht, ist der NimBLE-Host-Sync selbst die Blockade (z. B. WiFi/BT-
Koexistenz beim gleichzeitigen Boot beider Radios, nicht Kanal-Hopping).

**ROOT CAUSE GEFUNDEN (2026-08-25, vierter Test):** `NimBLE Host sync
abgeschlossen → starte Scan` erscheint (t=2728ms), direkt gefolgt von
`BLE Manager initialisiert` — aber weder `Scan gestartet` noch
`Scan-Start fehlgeschlagen` je danach. Ursache: Race Condition in
`ble_manager_init()` (`ble_manager.c:171-184`) — `nimble_port_freertos_init()`
startet den NimBLE-Host-Task, der bei schnellem Sync sofort `on_sync()` →
`ble_manager_start_scan()` aufruft, **bevor** `s_ready = true` (stand danach)
gesetzt war. Der Not-Ready-Guard in `ble_manager_start_scan()` bricht dann
lautlos ab (kein Log) — der einzige Scan-Start-Versuch seit Boot verpuffte
dadurch immer, da `on_sync()` nur einmal feuert und sonst nichts (keine BLE-
Connects/Disconnects) `ble_manager_start_scan()` erneut aufruft.
**Fix:** `s_ready = true` jetzt VOR `nimble_port_freertos_init()` gesetzt.
Das erklärt vermutlich das komplette Ausbleiben von Ruuvi-Empfang seit der
ESP-NOW-Migration (Timing durch Refactor verändert, Race vorher evtl. nicht
oder seltener getroffen). Alle temporären Debug-Logs (`LOG_LEVEL_RUUVI_BLE`,
`LOG_LEVEL_BLE_MANAGER`, `LOG_LEVEL_SENSORBOARD` auf beiden Boards, `[Scan ]`-
Zeile in `ruuvi_on_adv()`, `on_sync()`-Log) nach erfolgreichem Test wieder
zurücksetzen/entfernen (alle mit `TODO(debug, ...)` markiert).
Nächster Schritt: Neu flashen, prüfen ob jetzt `Scan gestartet` erscheint und
ob danach `[Scan ]`-Zeilen für den Innensensor auftauchen.

**Race Condition bestätigt behoben (2026-08-25):** Scan läuft seitdem
zuverlässig, `[Scan ]`-Zeilen für beide Tags (Innen-Tag und
weiterer Tag) erscheinen durchgehend. Zwei Anschluss-
Befunde beim Testen:
1. Vereinzelte `ruuvi_scan_request`/`ruuvi_config`-Kommandos gehen auf der
   Funkstrecke Display→Sensor verloren (per Log-Abgleich bestätigt: Anfrage
   erscheint nie als `RX:` auf dem Sensorboard) — echter, nicht deterministischer
   Paketverlust, kein Logikfehler. Dafür Retry im Display (`RUUVI_SCAN_MAX_RETRY`)
   ergänzt, siehe `display/memory-bank/activeContext.md`.
2. Nutzer berichtet: nach langem Testen findet der Scan irgendwann GAR KEINE
   Ruuvi-Tags mehr (dauerhafte Verschlechterung, nicht nur einzelne Anfragen).
   Verdacht: Speicherleck (BLE-Events bei `filter_duplicates=0` sehr häufig,
   auch von Fremdgeräten). Diagnose ergänzt: `modem_publish_ctrl()` loggt jetzt
   bei jedem `ctrl`-Topic `esp_get_free_heap_size()` und
   `esp_get_minimum_free_heap_size()` (TODO-markiert, nach Abschluss entfernen).
   Nächster Schritt: Bei langem Testlauf beobachten ob `min_je_frei` kontinuierlich
   fällt (Leck) oder stabil bleibt (Ursache liegt dann woanders, z. B. NimBLE-
   interner Zustand/Scan-Liste).

### Web-Dashboard (in Review)
- SPIFFS-Dashboard (`spiffs/dashboard.html`) mit vollständiger Sensoranzeige und Steuerung
- HTTP-Endpunkte: `/`, `/dashboard.html`, `/horizon.html`, `/api/status`, `/api/data`, `/api/imu`, `/api/cmd`
- mDNS: `Womo-Sensor.local`

### INA226 (kalibriert 2026-05-18)
- `main/sensors/ina226_sensor.c` und `.h`
- Library: `k0i05/esp_ina226` v1.2.7
- `elec`-Topic (5s Intervall) sendet `v_bus`, `i_a`, `p_w`, `v_shunt_mv`
- Shunt: 10 mΩ, MAX_CURRENT: 3 A (Display+Board inkl. Relais, LSB laut Library 100 µA)
- Vorzeichen: Library liest Shunt/Strom unsigned → Korrektur `ina226_fix_sign()`
- Rev 0.6: misst erst nach Hardware-Umbau (`hardware/schematics/Sensorboard/memory-bank/`)
- Misst NUR Display/Sensorboard-Stromkreis, nicht Fahrzeug-Hauptleitung

## Geänderte Dateien (nicht committed)

Keine (Stand 2026-11-22). Die frühere INA226-/Dashboard-Liste ist seit `edbbe7a` committet.

## HX711-Ausfall (2026-08-24) – Ursache: Kontaktproblem 3.3V-Stecker
HX711 (Gasfüllstand, DOUT=GPIO47/SCK=GPIO45) fiel mit
`gain switch fehlgeschlagen (ESP_ERR_TIMEOUT)` / `HX711 nicht gefunden` aus.
Zeitlich fiel das mit dem Ruuvi-BLE-Scanner-Commit (`cee65e9`, 2026-08-16)
zusammen, was zunächst auf Funk-/Scheduling-Konkurrenz zwischen NimBLE-Scan
und dem zeitkritischen HX711-Bit-Banging schließen ließ (Verdacht: Core-0-
Kontention mit NimBLE-Host, `sdkconfig: CONFIG_BT_NIMBLE_PINNED_TO_CORE_0`).

**Widerlegt durch Messung:** Der erste Ausfall trat bereits bei ~3 s Boot-Zeit
auf, vor `ble_manager_init()` – zu dem Zeitpunkt lief noch kein BLE-Scan.
Software-Gegenmaßnahmen (Core-1-Pinning für `hx711_task`, Scan-Pause um den
Lesezyklus) wurden getestet und zeigten keine Wirkung, wurden wieder
zurückgerollt. **Tatsächliche Ursache: Kontaktproblem am 3.3V-Stecker des
HX711-Moduls** (per Multimeter bestätigt) – reines Hardwareproblem, keine
Software-Ursache.

Bleibt erhalten: Ready-Guard (`s_ready`-Flag) in `ble_manager.c`, unabhängiger
Bugfix – verhindert NimBLE-Zugriffe vor `nimble_port_init()`, falls künftig
wieder ein Modul vor `ble_manager_init()` auf den Manager zugreift.

## Offene Entscheidungen / TODOs

1. **BNO055 (IMU):** Antwortet nicht im I2C-Scan (erwartet 0x28/0x29, gefunden: 0x40/0x68/0x76/0x77) → Hardwarefehler auf neuer Platine klären
2. **Original-Tanksonden:** Firmware fertig (2026-12-04), Schwellen im Fahrzeug einmessen; Elektrolyse durch Dauer-Gleichspannung beobachten
3. **Kalibrierungs-Web-UI:** HX711/Batterie/Tank-Kalibrierung aktuell hardcodiert in `sensor_config.h`, NVS-Layer + Web-UI fehlt noch
4. **Deep Sleep:** Noch nicht getestet auf neuer Platine

## Letzte Kalibrierungen
- **HX711:** 2026-02-13, Referenz 5×3,6 kg = 18,0 kg
  - Kanal A: OFFSET=-275500, SCALE=0.04004
  - Kanal B: OFFSET=77056, SCALE=-0.15674
- **Batterie ADC:** 2026-05-18 neue Platine
  - SCALE=1.012, OFFSET=0 (beide Kanäle)
  - Referenz: Multimeter 13,0V, Anzeige vorher 17,4V (alter SCALE=1.354 war Q3-Defekt-Ausreißer)
- **BME680 Temp-Offset:** 4,0°C (Board-Eigenerwärmung ESP32-S3)
- **BSEC State Version:** 3 (bei Sensortausch hochzählen!)

## Hardware-Status neue Platine (2026-05-18)
- INA226 ✓ (10 mΩ, 3 A)
- BME680/BME280 ✓
- HX711 ✓
- GPIO7-Logik: HIGH=EIN (Q5+Q4 Treiberkette), nicht mehr invertiert
- BNO055 ✗ — nicht im I2C-Scan, Hardwarefehler offen

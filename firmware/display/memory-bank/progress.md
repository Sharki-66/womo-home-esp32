# Progress — WoMoHome Display

## Fertig / funktioniert

### ESP-NOW-Protokoll (Display-Empfänger, seit 2026-06 statt RS485)
- Topic-Parser für alle Topics: `bat`, `tank`, `gas`, `imu`, `bme_in`, `bme_out`, `ctrl`, `elec`, `hx` (+ `ruuvi_scan`, `gasbee_scan`, `gasbee_cal_result` auf Anfrage)
- ACK-Mechanismus (Display quittiert Sensorboard-Pakete mit `need_ack=true`)
- Merge-Logik: jedes Topic aktualisiert nur seinen Teil in `s_latest_data`
- Peer-Discovery per `hb` alle 2 s (ersetzt `display_ready`)
- Abgleich Gerätezuordnung per Topic `cfg` (CRC, 2026-11-30, nicht auf Hardware getestet)

### GUI-Widgets (Hauptscreen)
- **Batterie**: 2 Widgets (Board/Kfz), Volt-Anzeige, farbkodiert per Schwellwert
- **Tanks**: Frischwasser + Grauwasser, Prozent-Balken, farbkodiert
- **Gas**: HX711-Gewicht + Gaslogik (Restlaufzeit, Verbrauchsrate), aktive Flasche
- **Strom (elec)**: INA226 — Spannung, Strom, Leistung zwischen Batterie-Widgets
- **IMU**: BNO055 Neigungswinkel (Pitch/Roll), Kalibrierungsanzeige
- **Wetter/Klima**: BME680 (innen, IAQ) + BME280 (außen, Drucktrend)
- **Online-Wetter**: Open-Meteo (aktuell, 5 Tage, 24 h Stundenwerte); Unwetter als eigene Auswertung nach DWD-Kriterien (`womo_weather_warn`), Meteoalarm entfernt (2026-10-20, auf Hardware getestet)
- **GPS**: Koordinaten + GNSS-Status vom RUTX11 (HTTP-Poll)
- **Systemstatus-Label**: 2-Stufen (MANUAL, SENSOR), Acknowledge per Touch
- **Uhrzeit**: Label mit fester Breite (breiteste Ziffer "dd:dd:dd"), linksbündig → HH:MM springt nicht mehr im Sekundentakt (2026-12-05, auf Hardware geprüft)

### Error-Stack
- 9 Fehlerquellen (Gas, Frisch, Grau, Batterie, Sensorboard-Link, IAQ, Tarif, Daten, GasBee-Akku) mit Latching, Debounce (ok_streak 6 = 3 s) und Acknowledge
- Buzzer-Triggerung bei neuen unacknowledged Alarmen
- Widget-Farben folgen `.current` (Echtzeit, unabhängig von Latch/Ack)

### Konnektivität
- **WiFi/LTE-Pill-Button** (oben links, 118×44 px): AP-Sektion (grün/grau), WiFi-Icon, LTE-Icon, zwei schwarze Divider
- **Konnektivitäts-Modal**: 3 Spalten — ESP32-WiFi (AP-Status), RUTX11-WLAN (mit Scan+Switch), LTE (mit Switch)
- `s_router_reachable` korrekt gesetzt (nur via WiFi-UCI/HTTP, nicht LTE/AP-Abfragen)
- Router-LED-Button: blau wenn RUTX11 erreichbar, rot + nicht klickbar wenn nicht
- WLAN/LTE-Switch deaktiviert + Badge wenn RUTX11 nicht erreichbar
- Known-Network-Pool: NVS `rtr_wifi` (max. 20 MRU), Passwort-Vorausfüllung
- Mobilfunk-Tarif: Warnung vor Ablauf + bei wenig Restvolumen (Fehler-Stack, Tab LTE, `womo_tariff`), automatisch über pass.telekom.de oder manueller Termin (2026-10-21, auf Hardware getestet)
- Router-WebUI (`tools/router-webui/`): Modem-Schutz gegen gestapelte `gsmctl`-Aufrufe, Log-Schnappschuss bei Modem-Ausfall (2026-10-20, auf Router geprüft)

### Settings-Modal (5 Tabs: AP | Sensoren | Grenzwerte | LTE | System)
- AP-Konfiguration: ESP32-eigene WiFi-Credentials (NVS `womo_ap_cfg`)
- Sensoren: Ruuvi-Tags, GasBee-Einrichten-Assistent
- Grenzwerte (Schwellwerte für Tanks/Gas, NVS `womo_thr`)
- LTE: Mobilfunk-Tarif (Vorlauf, Volumenschwelle, manueller Termin, Rhythmus; NVS `womo_tariff`)
- System: Töne, Sprache (DE/EN), Zeit / RTC

### Boot-Verhalten
- WiFi-Autoretry bevorzugt gespeicherte AP-Konfiguration aus NVS
- Fallback auf Kconfig-SSID wenn kein gespeicherter AP

### Steuerung
- **12V-Bordnetz**: Long-Press auf Blitz-Button (unten links), ESP-NOW-Kommando `pwr_12v_on/off`
- **Radio/Multimedia**: Click auf Noten-Button (oben links), ESP-NOW-Kommando `radio_on/off`
- **Einstellungen**: Click auf Zahnrad-Button

## Offene Hardware-Tests

**WLAN: Sensorboard folgt dem Display (2026-12-18).** Beide Boards per USB geflasht, Display-Log über `esp_idf_monitor` (pyserial zeigt nur die ersten Zeilen der zweiten Konsole).
- [x] Mehrfach-AP-Netz Solaris-Gast: Sensorboard startet am AP auf Kanal 11, Display auf 3 → nach 30 s Suche, Display auf Kanal 3 gefunden, dort verbunden, Daten fließen
- [x] Start mit gespeichertem Display-Kanal: Sensorboard verbindet direkt auf Kanal 3 (3,5 s), Display gehört nach 10 s
- [x] Neustart Display: erster Frame vom Sensorboard nach 6 s
- [x] Display meldet anderes Netz (Testschalter, wieder entfernt): Sensorboard fragt alle 30 s, Display antwortet mit Zugangsdaten, „unverändert“
- [ ] Am Gerät mit UI: AP-Tab Malibu ↔ Solaris-Gast ohne Neustart, beide wechseln
- [ ] Falsches Passwort im AP-Tab: Display „– zurück zu …“, Sensorboard folgt
- [ ] RUTX11 aus (Display ohne WLAN): Sensorboard findet das Display auf dessen Kanal, Daten fließen
- [ ] Eco (Display dunkel, kein Landstrom): keine Suche/Trennung, nach dem Aufwachen WLAN zurück
- [ ] OTA-Update des Sensorboards: keine Kanalsuche während des Downloads

**Tastatur + Passwort-Auge (2026-12-17, gebaut).** Nur Display flashen.
- [ ] Innenluft als Text (2026-12-18): langer Druck Voll → Text → Einfach; „Luft: …“ in Stufenfarbe, grau „kalibriert ...“ kurz nach dem Start; Ansicht bleibt nach Neustart
- [ ] Display-Aus-Automatik EIN/AUS (2026-12-18): AUS → − / Wert / + ausgeblendet, Display bleibt tagsüber an; EIN → Start 3 min, −/+ 1–5; Neustart behält Schalter und Minuten; bisher eingestellte 1–5 min stehen nach dem Update auf EIN
- [ ] Einmal-Shift: „ABC“, ein Buchstabe groß, danach wieder klein (Wunsch Nutzer 2026-12-18)
- [ ] Tastatur (AP-Tab, Konnektivität, Ortssuche): „y“ nicht grau, nur eine Leertaste, Buchstaben in Reihe 4 etwa so breit wie in Reihe 2; `_ - . , :` grau; Log ohne `Tastatur … verschoben`
- [ ] Auge im AP-Passwort: Tippen zeigt Klartext, Tastatur bleibt offen; neues Netz gewählt → wieder verborgen
- [ ] Sicherheitsabfrage mit Passwort: Auge da; Service-PIN: kein Auge
- [ ] Konnektivitäts-Modal WLAN-Passwort: Auge da, langer Text läuft nicht unter das Auge

**Kanal ohne Router + Rückfrage beim WLAN-Wechsel (2026-12-17, nicht gebaut, Syntaxprüfung ok).** Sensorboard + Display zusammen flashen.
- [ ] Beide Logs nach Neustart mit RUTX11 aus: `Kanal der letzten Verbindung aus NVS: N` (bzw. ohne NVS Kanal 6) und `ESP-NOW Init (Kanal N)` auf beiden gleich; Messwerte kommen
- [ ] RUTX11 aus, AP-Tab „Netze suchen“ → danach weiter Messwerte (kein „keine Daten“)
- [ ] Sensorboard aus, im AP-Tab speichern → nach ~9 s Rückfrage; „Abbrechen“ → „Abgebrochen …“, gespeichertes Netz unverändert; „Trotzdem wechseln“ → Display wechselt
- [ ] Rückfrage offen, Modal schließen → gilt als Abbruch, kein Absturz; Log `ap_cfg_conn: Stack-Reserve` > 1 KB (Popup wird im Task gebaut)
- [ ] Wechsel ins Handy-Hotspot mit laufendem Sensorboard: beide im neuen Netz, Messwerte laufen

**Router-Typ + Standort von Hand (2026-12-17, nicht gebaut, Syntaxprüfung ok).** Nur Display flashen.
- [ ] Einstellungen > AP > Router „Kein Router“: Log `Kein Router eingestellt – Router-Abfragen ausgesetzt`, keine UCI-Logs mehr; LTE-Symbol aus, WLAN-Symbol = eigenes WLAN; Konnektivitäts-Modal zeigt Hinweis statt WLAN/LTE, kein Router-LEDs-Knopf; LTE-Tab abgedeckt; keine „Tarif“/„Daten“-Meldung
- [ ] Mit Handy-Hotspot (Display + Sensorboard im selben Netz): Messwerte laufen weiter
- [ ] Wetter-Modal: Ortsname/Stift → Dialog; „Munchen“ suchen → München in der Liste; antippen → Wetter lädt sofort (Log `weather_http`), Ortsname unten links + im Modal, Sonnenzeiten passend
- [ ] Ohne WLAN suchen → „Kein WLAN verbunden“; Unsinn suchen → „Kein Ort gefunden“
- [ ] Löschen → Ortsname leer, Wetter nutzt wieder letzte GPS-Position (NVS)
- [ ] Neustart: Router-Typ und Standort bleiben
- [ ] Zurück auf RUTX11: Router-Daten nach ≤ 15 s wieder da; mit GPS-Fix gewinnt GPS (Ortsname aus Reverse-Geocoding)
- [ ] Tastaturen im Konnektivitäts-Modal und AP-Tab unverändert QWERTZ (gemeinsames `womo_keyboard`)
- [ ] Handbuch-Screenshots neu: `einst-ap.png` (Router-Zeile), Dialog „Standort“, Konnektivität ohne Router

**WLAN-Suche ohne Router (2026-12-08, nicht gebaut).** Sensorboard + Display gemeinsam flashen.
- [ ] Router aus: über 10 min keine „keine Daten“-Meldung für Gas/Tank/Bat
- [ ] Router wieder an: beide Boards verbinden sich innerhalb ~15 s
- [ ] Neustart beider Boards mit Router aus, dann Router an: Verbindung spätestens nach ~2 min

**WLAN-Wechsel Einstellungen > AP (2026-10-25, gebaut, nicht getestet).** Display und Sensorboard gemeinsam flashen (`womo_config.h` geändert).
- [ ] AP-Tab rechts oben: „Sensorboard: <SSID> (… dBm)“ grün; Sensorboard aus → nach 10 s „keine Daten“
- [ ] Richtiges Passwort, neues Netz: Sensorboard-Log `Neue Zugangsdaten bestätigt`, Label zeigt das neue Netz; wenn möglich Netz auf **anderem Kanal**
- [ ] Falsches Passwort: Sensorboard-Log `… nicht erreichbar – zurück auf …`, wieder im alten Netz; Display fällt per Autoretry zurück
- [ ] Sensorboard aus beim Speichern: Statuszeile „– Sensorboard nicht erreicht“ nach ca. 9 s, Display wechselt trotzdem
- [ ] Display-Log `ap_cfg_conn: Stack-Reserve … Byte` – unter ca. 1 KB `AP_TASK_STACK` (4096) erhöhen
- [ ] Offenes Netz in der Scan-Liste grau mit „(offen – nicht zulässig)“, nicht wählbar; Speichern ohne Passwort bzw. mit < 8 Zeichen abgelehnt
- [ ] Sicherheitsabfrage: anderes Netz speichern → Popup „Passwort von <alt> eingeben“; 3× falsch → „gesperrt, noch N s“; nach 60 s richtiges Passwort → Wechsel läuft
- [ ] Gleiches Netz mit gleichem Passwort erneut speichern → keine Abfrage
- [ ] Tastatur verdeckt das Popup nicht; Texte DE/EN mit Umlauten korrekt

**ESP-NOW Kopplung + Verschlüsselung, `/api/cmd`-Freigabeliste (2026-10-25, nicht gebaut).** Beide Boards gemeinsam flashen. In `womo_credentials.h` müssen `WOMO_ESPNOW_PMK`/`LMK` stehen (auf diesem Rechner erzeugt, siehe `.example`).
- [ ] Erststart (NVS ohne `espnow_peer`): beide Logs `… gekoppelt: <MAC>`, danach Daten wie gewohnt; Service-Tab zeigt „Gekoppelt: <MAC>“ (2026-10-25: Boards laufen nach Flash → Kopplung und Verschlüsselung funktionieren grundsätzlich)

**Servicebereich (2026-10-25, auf Hardware teilweise getestet).**
- [x] Tabs in der Reihenfolge Grenzwerte | Sensoren | LTE | AP | System, Grenzwerte beim Öffnen aktiv (2026-10-25)
- [x] Titel „Einstellungen“ 5 s drücken → Dialog „Service-PIN“ mit Ziffernfeld (2026-10-25; Geste gilt für den Schriftzug im Modal-Kopf, nicht das Zahnrad)
- [x] Richtige Service-PIN → Tab „Service“ erscheint und ist aktiv; Modal schließen und wieder öffnen → Tab weg (2026-10-25)
- [x] 3× falsche PIN → „gesperrt, noch N s“ (2026-10-25)
- [ ] Countdown: Restzeit zählt im Popup sekündlich herunter, „Bestätigen“ grau; danach grün „Wieder möglich …“, Tastatur erscheint
- [ ] AP-Abfrage ist von der PIN-Sperre nicht betroffen (eigene Sperre)
- [ ] AP-Wechsel: im Dialog „Passwort von <alt>“ wird statt des alten Passworts auch die Service-PIN akzeptiert (Log `mit Service-PIN freigegeben`)
- [x] Nach der PIN-Abfrage hat die AP-Passworteingabe wieder die normale Buchstaben-Tastatur (2026-10-25)
- [x] Sprachwechsel Deutsch/Englisch (2026-10-25)
- [x] Neustart Display: Kopplung aus NVS, Verbindung ohne neue Kopplung (2026-10-25, nach Bugfix Boot-Schleife)
- [ ] Neustart Sensorboard: Log `Display-Peer aus NVS`, Verbindung ohne neue Kopplung
- [ ] Display aus: Sensorboard beginnt nach 10 s mit Beacons (Log ggf. auf DEBUG), Display wieder an → Verbindung kommt zurück
- [ ] „Neu koppeln“ bei laufender Verbindung: Restzeit erscheint und verschwindet nach ≤ 2 s (erster verschlüsselter Frame)
- [ ] Tausch simulieren: Sensorboard-NVS-Eintrag `espnow_peer` löschen oder zweites Board → am Display „Neu koppeln“ → neue MAC
- [ ] **Offene Frage klären:** Wird ein *unverschlüsselter* Unicast mit gefälschter Absender-MAC der Gegenstelle zugestellt? Test mit drittem ESP32 (MAC per `esp_wifi_set_mac` setzen, Frame `{"cmd":"radio_on","seq":1}` ohne LMK senden) – wenn Sensorboard schaltet: zusätzliche Prüfung nötig
- [ ] Web-Dashboard: 12V-Button nur Anzeige, kein WLAN-Formular in den Einstellungen; Radio/Gas/IMU funktionieren weiter
- [ ] `curl -X POST http://womo-sensor.local/api/cmd -d '{"cmd":"pwr_12v_off"}'` → HTTP 403, Log `über HTTP gesperrt`

**OTA-Update (2026-12-06, Branch `feature/ota-update`, gebaut).** Erst beide Boards einmal per USB flashen (neue Partitionstabelle, Version 1.1.0).
- [x] Nach USB-Flash: Kopplung erhalten, Boards laufen (2026-12-06); Web-Dashboard (eingebettete Dateien) noch nicht ausdrücklich geprüft
- [x] Tab Software: Versionen, Suche, oranger Hinweis (2026-12-06)
- [x] Komplettes Update 1.1.3 → 1.1.4 Sensorboard + Display über GitHub-Release (2026-12-07)
- [ ] Freier Heap Sensorboard während des Downloads (TLS ohne PSRAM) – lief durch, Wert nicht gemessen
- [x] Bildstörungen beim Display-Download: stark → Licht aus während des Downloads (2026-12-08, `19aaff1`)
- [ ] Display-Download dunkel: Hinweis 4 s, dann Licht aus, nach Neustart an; Download-Dauer wie vorher (CPU-Sperre); bei Fehler Licht wieder an
- [ ] Rollback: Image ohne Bestätigung (z. B. Display während der ersten 30 s neu starten) → alte Version
- [ ] Unsigniertes/fremd signiertes Image wird abgelehnt („Update ungültig (Signatur)“)

**Nachtruhe abschaltbar (2026-12-06, gebaut).** Anlass: „deaktiviert“ ließ das Display trotzdem ab 22 Uhr nach 5 min ausgehen (Ruhezeit war fest).
- [ ] System-Tab: drei Zeilen im Abschnitt Display passen, nichts abgeschnitten (DE/EN)
- [ ] Nachtruhe AUS + Automatik „deaktiviert“ → nach 22 Uhr bleibt das Display an
- [ ] Nachtruhe nachts wieder EIN → nach 5 min dunkel; Einstellung bleibt nach Neustart

**Display-Aus-Automatik + Einschalten bei Meldung (2026-10-25, Layout auf Hardware geprüft).**
- [x] System-Tab: Töne | Sprache | Zeit / RTC nebeneinander, „Display“ darunter auf einer Seite (2026-10-25)
- [ ] Werte der Display-Einstellungen bleiben nach Neustart; Zeit-/RTC-Text auch auf Englisch ohne Überlappung
- [ ] „nach 1 min“: ohne Berührung nach 1 min dunkel; erste Berührung weckt nur, löst nichts aus
- [ ] Berührungen in einem offenen Modal halten das Display an
- [ ] „deaktiviert“: tagsüber bleibt es an (bisheriges Verhalten)
- [ ] Backlight-Taste aus → bleibt aus; an → Timer läuft
- [ ] Neue Warnung bei „Warnung + Alarm“ tagsüber → Display geht an; bei „Nur Alarm“ nicht; „Nie“ → bleibt dunkel
- [ ] Ruhezeit: Warnung weckt nicht, Alarm schon; Timeout 5 min bzw. kürzere Einstellung

**Eco bei dunklem Hintergrundlicht: Pixeltakt + DFS (2026-10-26, auf Hardware getestet).** Messen mit INA226, je ca. 5 min mitteln, Licht aus. Vorher: 1,8 W gesamt (Sensorboard 0,7 W).
- [ ] Monitor: `womo_power: DFS 80–240 MHz …` beim Start, `Eco an …` / `Eco aus …` beim Aus-/Einschalten
- [ ] Messung A: `WOMO_PM_DFS_ENABLE 0` (nur Pixeltakt 8 MHz) → __ W
- [x] Messung B: `WOMO_PM_DFS_ENABLE 1` (Pixeltakt 8 MHz + DFS) → **1,5 W** gesamt (vorher 1,8 W; Display dunkel ≈ 0,8 W statt 1,1 W) (2026-10-26)
- [ ] Optional: `WOMO_ECO_PCLK_HZ` 4 MHz → __ W
- [x] Bild nach dem Aufwachen sofort sauber (2026-10-26)
- [ ] Bild auch nach langer Dunkelphase (Nacht) sauber
- [ ] Aufwachen per Berührung reagiert ohne spürbare Verzögerung
- [x] Im Dunkeln kommen alle Daten weiter an (2026-10-26)
- [ ] Bei Licht kein Unterschied zu vorher (Animationen, Touch)

**Wetter-Position im NVS wieder aktiv (2026-10-26, nicht gebaut).** Seit Commit `6e45262` (2026-04) wurde sie nicht mehr gespeichert (Compiler-Warnung `weather_nvs_save` unbenutzt).
- [ ] Build ohne Warnung `weather_nvs_save defined but not used`
- [ ] Nach GPS-Fix und Neustart: Wetter kommt sofort für den letzten Standort (nicht den Stand von April), kein Absturz

**Screenshot-Hotspot oben rechts (2026-11-07, gebaut mit 0 und 1, nicht getestet).** Ersetzt den globalen Indev-Long-Press, der alle Widget-Long-Presses und den Service-Zugang blockiert hat. Nur Entwicklung: `WOMO_ENABLE_SCREENSHOT 1` in `display_config.h`.
- [ ] Long-Press oben rechts (60×60 px) → `/sdcard/screenshots/screen_JJJJMMTT_HHMMSS.bmp`, Hotspot nicht im Bild
- [ ] Auch bei offenem Modal (Einstellungen, Forecast, Konnektivität) und Popups oben im Einstellungen-Modal
- [ ] Ton (2026-11-30): Erfolgston nach dem Speichern, Fehlerton ohne SD-Karte bzw. bei zweitem Druck während der Aufnahme (nur mit Systemtönen EIN)
- [ ] Zwei Screenshots in derselben Sekunde → zweite Datei `_1`, nichts überschrieben
- [ ] Mit eingeschaltetem Screenshot: Service-PIN (5 s auf „Einstellungen“), elec-Panel, IMU-Nullung funktionieren weiter

## Backlog / noch nicht implementiert

- **Idee: Display nachts (0:00–6:00) ganz stromlos (2026-10-26, zurückgestellt, nicht anfassen)**
  - Weg: Sensorboard schaltet Display-5V über GPIO7 → Q5 → Q4 (`SENSOR_DISPLAY_PWR_GPIO`, HIGH = ein) um 0:00 aus, um 6:00 ein (Uhrzeit Sensorboard RTC/NTP).
  - Erwartung (nicht gemessen): nachts nur Sensorboard ≈ 0,7 W statt 1,5 W gesamt. Vorab messen: Display-5V einmal abschalten, INA226 ablesen.
  - Durchschnitte: nichts zu tun – Gas-Raten, Tank-Raten, Drucktrend rechnet bereits das Sensorboard (Gas mit `gas_bridge_gap`).
  - Offen/Knackpunkte: (1) Alarme: Grenzwerte, Fehler-Stapel und Buzzer liegen nur im Display, Sensorboard hat keinen Buzzer → nachts stumm. Lösungsidee: Display schickt Alarm-Grenzwerte ans Sensorboard (NVS), Sensorboard schaltet das Display bei Alarm sofort ein (Startzeit bis Buzzer messen, bisher ≈ 3 s bis ESP-NOW). (2) Aufwecken von Hand: stromloses Display reagiert nicht auf Touch → Touch-Pad/Taster am Sensorboard? (3) Sensorboard-Eco läuft ohne `hb` nach `SENSOR_ECO_REQUEST_TIMEOUT_MS` ab → Nachtabschaltung muss als Eco zählen. (4) Zeiten fest oder im System-Tab einstellbar.
  - Verworfen am 2026-10-26: ESP-NOW-Empfangsfenster bzw. WLAN-Eingriffe am Display (Datenverlust, laut Sensorboard-Messung nur ≈ 0,1 W durch WLAN-Trennung, Funk empfängt für ESP-NOW dauernd). WLAN wird nicht angefasst.
- **ESP-NOW Wiederholungsschutz:** Ob CCMP bei ESP-NOW aufgezeichnete Frames abweist, ist nicht dokumentiert. Option: Sensorboard nimmt Kommandos nur mit steigender `seq` an (Display-`seq` müsste dafür einen Neustart überdauern). Noch nicht entschieden.

- **TankBee am Display (2026-12-13 geplant)**: Kalibrier-Assistent leer/voll analog GasBee (`gbw_*`), Quelle „Funk“ am Frischwasser-Widget. Voraussetzung: Sensorboard-Empfang und Tank-Format v1 (`docs/tankbee/recherche.md` Abschnitte e und h). Platine bestellt 2026-12-13.
- **Montage flach**: Klemmrahmen Rev B drucken (PETG) und einbauen, Touchfläche am schwarzen Rand prüfen (`hardware/3D-Druck/Display-Halter-flach/`). Nach Änderungen am Modell: Zeichnungs-PDF, Kartenbilder und GLB der Website neu erzeugen (`website/README.md`).
- **Kalibrierungs-UI**: NVS-Layer + Web-UI für HX711/Batterie/Tank-Kalibrierung (heute alles hardcodiert in `sensor_config.h`)
- **GasBee-Status im Hauptbildschirm**: Akku/Quelle bisher nur im Einstellungs-Tab „Sensoren“ sichtbar (2026-10-17), nicht am Gas-Widget
- **Drucktrend-Anzeige**: BME280 Drucktrend visuell (aktuell nur Text)
- **OTA-Update**: Firmware-Update über WLAN
- **LTE-Modemstatus im Display**: `lte.modem` (up/down aus `status.json`) wird noch nicht ausgewertet, z. B. „Modem nicht erreichbar“ im Konnektivitäts-Modal

## Bekannte Probleme / Einschränkungen

- LVGL Font `lv_font_montserrat_8` nicht aktiviert (kleinste verfügbare Schrift: 12 px)
- Icons/Hintergründe werden als PNG von der SD-Karte geladen (`/sdcard/images/...`) → Ladezeit beim Boot, Fehler bei fehlender/defekter Karte (siehe `NOTES.md`)
- RUTX11: pausierter congstar-Tarif kann Modem-Neustarts auslösen; Ursache landet künftig in `/etc/womo/log/modem_down_*.log`
- RUTX11: `simslot` in `status.json` leer (`AT+QUIMSLOT?` ohne Ziffer)

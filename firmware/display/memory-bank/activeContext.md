# Active Context — WoMoHome Display

*Stand: 2026-12-22. Firmware 1.1.7 läuft auf Display und Sensorboard (per OTA, 2026-12-18), beide seit 2026-12-22 im Ducato verbaut. Dort getestet: 12V-Relais, Radio, Landstrom-Anzeige, WLAN-Wechsel Router → Handy-Hotspot über den AP-Tab. Gearbeitet wird direkt auf `main`.*

Erledigte Themen stehen nicht mehr hier, sondern im Git-Verlauf. Bleibende Entscheidungen: `systemPatterns.md` (Abschnitt „Entscheidungen“). Offene Tests: `progress.md`.

## Aktuell

### Gas-Fehlalarme: Gewichtsprotokoll (2026-12-29, vorübergehend)
Im Fahrbetrieb kommen Meldungen aus `gas_usage.c`, vermutlich Fehlalarme: `SENSOR_GAS_ACTIVE_EPS_KG` (50 g) ist nicht gemessen, die Anzeige schwankt ähnlich stark (vorne +40 g in 20 min im Stand), und ein Auf und Ab zählt als Verbrauch. `storage/womo_gas_log.c` schreibt `/sdcard/logs/gas.csv` (bei Änderung, sonst alle 5 min). Danach: Leckalarm nur bei dauerhafter Abnahme beider Flaschen, Schwelle aus den Daten, neue Logik am PC mit der Datei prüfen. **Nach der Auswertung entfernen** (Schritte in `womo_gas_log.h`); bewusst nicht im Handbuch.

### Fenster „Meldungen“ hängt bei vielen Einträgen (2026-12-29, ungetestet)
`womo_event_log_modal.c` baute beim Öffnen alle bis zu 200 Zeilen (je 4 LVGL-Objekte) auf einmal auf. Jetzt 20er-Blöcke beim Scrollen. Test in `progress.md`.

### Ruuvi-Werte laufen ab (2026-12-29, ungebaut, ungetestet)
Bisher blieb der letzte Ruuvi-Wert unbegrenzt stehen: Das Sensorboard sendete ihn weiter, das Display ignorierte Frames ohne `chip`. Jetzt nach 5 min ohne Empfang „--“. Anlass: 15 °C / 50 % außen bei 6–8 °C, Ursache dort noch offen (Tag erwärmt, alter Wert oder falscher Tag). Test in `progress.md`.

### IAQ-Meldung nur bei sichtbarer Luftgüte (2026-12-29, auf Hardware getestet)
Wunsch Nutzer: Zeigt der Innenluft-Block nur Feuchte und Temperatur (`WOMO_AIR_VIEW_SIMPLE`), gibt es keine IAQ-Warnung und keinen Alarm. Beim Wechsel dorthin wird eine offene Meldung entfernt, beim Zurückschalten kommt sie bei schlechter Luft neu. Test in `progress.md`.

### Gasentnahme und Leckverdacht (2026-12-26, ungebaut, ungetestet)
Vorher galt immer die vordere Flasche als aktiv, Verbrauch hinten ging verloren. Jetzt je Flasche im Sensorboard (`sensors/gas_usage.c`, am PC simuliert), Anzeige V / H / V+H, Warnung bei Wechsel, Alarm bei beiden. Test in `progress.md`.

### Statuszeile: Zähler und Wert (2026-12-26, ungebaut, ungetestet)
„+N“ steht hinter der Klammer (`sensor_detail_more`), der Grund zeigt den aktuellen Wert statt des Auslösewerts, die Stufe bleibt gelatcht. Test in `progress.md`.

### TankBee zuordnen (2026-12-25, gebaut, ungetestet)
Einstellungen > Sensoren: Abschnitt TankBee mit Frisch/Grau/Fäkal, Einrichten per USB, Status und Akku. Quelle am Tank `[B]`. Akkuwarnung als eigene Fehlerquelle. Test in `progress.md`.

### RTC-Batterie: Anzeige und Bit-Fehler (2026-12-23, ungetestet)
System-Tab zeigt „OK (> 2,5 V)“ statt nur „OK“ (`STR_TIME_BATT_OK`). Der PCF8523 im Sensorboard misst keine Spannung, er meldet nur BLF (typ. 2,5 V, NXP-Datenblatt Rev. 7, 8.5.3; die alten Kommentare mit ~1,2 V waren falsch). Im Sensorboard lagen BSF/BLF auf Bit 4/3 statt 3/2 (Datenblatt Tabelle 9) → „schwach“ meldete die Umschaltung, „war ohne Strom“ kam nie. Behoben in `rtc_pcf8523.c`, BSF wird beim Start gemerkt. Test in `progress.md`.

### Tag/Nacht-Theme nach Kaltstart (2026-12-22, ungetestet)
Abends blieb das Display minutenlang hellblau: ohne Uhrzeit in den ersten 5 s galten bis zum GPS-Fix des Routers die Ersatz-Sonnenzeiten (Untergang 20:00). Jetzt Nachholen in `time_update_timer_cb` mit der Wetter-Position. Restliche 8 s hell nach Neustart: Farb-Cache in `womo_theme.c` wurde bei neuen Sonnenzeiten nicht verworfen, Bildspeicher mit Ersatzzeiten vorgefüllt – beides behoben. Test in `progress.md`.

### WLAN: Sensorboard folgt dem Display (2026-12-18, in 1.1.7)
Nach einem WLAN-Wechsel waren die Boards stundenlang getrennt. Ursachen: `womo_wifi_connect` rief bei laufendem WLAN nie `esp_wifi_connect` auf; das Sensorboard wechselte vor dem `cmd_ack`; Netze aus mehreren APs gleichen Namens auf verschiedenen Kanälen. Lösung: Das Display bestimmt Netz und Kanal (`hb` mit `ch`, `ssid`), das Sensorboard folgt (Kanalsuche, `wifi_pass_request`). Display: zentraler `wifi_begin_connect`, Rückkehr ins alte Netz bei gescheitertem Wechsel, `WIFI_STORAGE_RAM`, Zugangsdaten bei `GOT_IP` merken. Details: `CLAUDE.md` beider Boards. Mehrfach-AP-Netz, Neustart und Zugangsdaten-Anfrage sind getestet, die Tests mit UI und ohne Router stehen aus.

### Betrieb ohne RUTX11 (2026-12-17, in 1.1.7)
- Router-Typ RUTX11 / „Kein Router“ im AP-Tab (verworfen: Service-Tab, „Automatisch“, weil ein ausgeschalteter RUTX11 wie „kein Router“ aussähe).
- Standort von Hand: Ortssuche im Wetter-Modal über Open-Meteo Geocoding (verworfen: Nominatim-Suche). Umlaute dürfen fehlen, deutsche PLZ werden nicht gefunden.
- Kanal der letzten Verbindung im NVS, Ersatzkanal 6 wird wirklich gesetzt, nach „Netze suchen“ zurück auf den ESP-NOW-Kanal, Rückfrage „Sensorboard nicht erreicht – trotzdem wechseln?“.
- Hardware-Test offen (Liste in `progress.md`).

### Bedienung (2026-12-17/18, in 1.1.7, weitgehend getestet)
Gemeinsame QWERTZ-Tastatur `gui/womo_keyboard.c` mit Einmal-Shift, Passwort-Auge, Innenluft als dritte Ansicht (Text), Display-Aus-Automatik mit EIN/AUS-Schalter. Restliche Tests in `progress.md`.

### Klemmrahmen für flache Montage (Mechanik)
Rev B (3,6 mm, 8 Schrauben, PETG) ist konstruiert, Druck und Einbau stehen aus. Danach die Touchfläche am schwarzen Rand prüfen. Details: `hardware/3D-Druck/README.md`.

## Als Nächstes geplant
- TankBee: Kalibrier-Assistent (leer + Referenz) über Sensorboard/GATT, nach dem Elektroden-Test. Fäkal auf der Hauptseite erst, wenn dort ein Sensor sitzt.
- Weitere Punkte: Backlog in `progress.md`.

## Hinweise für die Arbeit
- `LOG_LEVEL_MAIN`/`SETTINGS_MODAL`/`SENSORBOARD` stehen auf WARN, INFO-Logs aus `main.c`, `womo_settings_modal.c` und `womo_sensorboard.c` sind im Monitor unsichtbar.
- Display-Log beim gleichzeitigen Monitor beider Boards über `esp_idf_monitor` lesen (pyserial zeigt nur die ersten Zeilen der zweiten Konsole).
- Änderungen an `firmware/shared/womo_config.h` oder am Protokoll: Display und Sensorboard zusammen flashen bzw. gemeinsam releasen.

# Active Context – WoMoHome Sensorboard

*Stand: 2026-12-22. Firmware 1.1.7 läuft auf Sensorboard und Display (per OTA, 2026-12-18). Platine Rev 0.6 (`SENSOR_BOARD_REV` 6), seit 2026-12-22 im Ducato verbaut; 12V-Relais am EBL, Radio, Landstrom und WLAN-Wechsel dort getestet. Gearbeitet wird direkt auf `main`.*

Erledigte Themen stehen im Git-Verlauf. Feste Abläufe und Entscheidungen: `systemPatterns.md` / `techContext.md`. Offene Punkte als Tabelle: `progress.md`.

## Aktuell

### PCF8523: Bits BSF/BLF falsch (2026-12-23, behoben, ungetestet)
`rtc_pcf8523.c` las BSF auf Bit 4 (unbenutzt) und BLF auf Bit 3 (= BSF), laut NXP-Datenblatt Rev. 7, Tabelle 9 BSF = Bit 3, BLF = Bit 2. Jetzt richtig; BSF wird beim Start gemerkt (`s_bsf_at_boot`) und dann gelöscht, BLF ist nur lesbar und wird nicht mehr „quittiert“. Schwelle BLF typ. 2,5 V (nicht ~1,2 V). Test: `firmware/display/memory-bank/progress.md`.

### IAQ-Genauigkeit blieb 0 (2026-12-19, auf Hardware getestet)
Display zeigte nach 24 h Dauerbetrieb „Luft: kalibriert ...“, Anhauchen änderte nichts. Befund (Log mit INFO): `run_in=0`, Takt nach einer einzelnen Verspätung dauerhaft 5,3 s statt 3 s (`bsec_sensor_control` mit altem Soll-Zeitpunkt + volle 5-s-Pause bei überfälligem `next_call`), gespeicherter BSEC-Zustand dadurch unbrauchbar (IAQ stieg, während der Gaswiderstand stieg). Korrektur in `bme680_sensor.c`, Zustand v4. Test: nach 5 min `acc=1`, Anhauchen IAQ 63 → 472 mit `acc=2`, Takt durchgehend 3,0 s. Ursache der ersten Verspätung unbekannt – WARN „BSEC-Messung … zu spät“ beobachten.

### HX711 aus bei zwei GasBees (2026-12-19, auf Hardware getestet)
Beide Flaschen per GasBee zugeordnet → HX711 aus (`gas_source_update_hx711`), keine Fehlerzeilen mehr (vorher zweimal alle 10 s ERROR „HX711 nicht gestartet“). Wunsch Nutzer: nur wenn beide GasBees hinterlegt sind.

### WLAN folgt dem Display (2026-12-18, in 1.1.7)
`sensor_wifi.c`: ein Steuer-Task `wifi_ctl_task` für alle Treiberaufrufe. Das Display meldet im `hb` Kanal und Netz, das Sensorboard verbindet nur auf dem Display-Kanal, sucht das Display nach 30 s Stille auf allen Kanälen, holt Zugangsdaten per `wifi_pass_request` und schickt das ACK zu `wifi_config` vor dem Wechsel. Kanal der letzten Verbindung im NVS (`wifi_cfg`/`home_ch`). Tests: `firmware/display/memory-bank/progress.md`.

### Original-Tanksonden J2/J3 (2026-12-04, Hardware-Test offen)
`SENSOR_TANKx_SRC` = AUTO (Votronic ab 50 mV, sonst Stufensonde), Quelle als `s1`/`s2` im `tank`-Topic, Anzeige „Frisch [V]“ / „Grau [S]“. Pinbelegung LT 45x: 1 Voll, 2 3/4, 3 1/2, 4 1/4, 5 Basis.
- Teststand 2026-12-04 (Grau, Brücken J3): 0/25/50/75 % ok, 100 % zeigt 75 %. Vermutung: Nur die Brücke Pin 1 war gesteckt (1k allein ≈ 300 mV > Schwelle 280) statt aller vier (≈ 177 mV).
- Offen: Mit allen Brücken prüfen, mV aus Log `TANK-STUFE` notieren. Bei Bestätigung Schwellen auf 2400/1200/700/340 mV (noch nicht freigegeben). Danach im Fahrzeug je Stufe einmessen; ADC-Wert bei abgezogenem Votronic notieren (Log `TANK-QUELLE`).

### Platine Rev 0.6 – offene Prüfungen
- 12V EIN/AUS am EBL testen (Q6/Q7 = IRLML6244 N-Kanal; EIN = GPIO12, AUS = GPIO11).
- INA226: Sense-Eingänge auf Rev 0.6 kurzgeschlossen, Umbau beschrieben in `hardware/schematics/Sensorboard/memory-bank/`. Danach `elec.i_a` gegen Netzteil prüfen.
- Votronic-Tanks an J9/J10 gegen Multimeter prüfen (4k7 + Z-Diode neu).
- J5.5 („− Fühler WB“) liegt auf GND, im Fahrzeug gegen Masse messen.
- Gaswaage-Stecker (JST XH, Pin 1–4 = E+/E−/A−/A+, `hardware/Gaswaage/Gaswaage_Verdrahtung.pdf`) gegen J8 im Schaltplan prüfen.
- BNO055: Auf der Platine vom 2026-05 fehlte er im I2C-Scan. Ob er auf Rev 0.6 antwortet, ist hier nicht festgehalten.

### TankBee-Empfang (2026-12-25, gebaut, Hardware-Test offen)
Gemeinsamer Scanner `bee_ble_scanner.c` für GasBee und TankBee (ersetzt `gasbee_ble_scanner.c`), bis zu 3 TankBees (Frisch/Grau/Fäkal). Rang laut Nutzer: Votronic, TankBee, Stufensonde (Stabsonden sind immer angeschlossen). Neues Topic `tankbee`, Zuordnung am Display. `/api/data` nutzt jetzt dieselbe Quellenwahl wie das `tank`-Topic. Decoder, Takt und CRC am PC geprüft. Offen: Test mit echter TankBee, GasBee nach dem Umbau gegenprüfen, Kalibrierung per GATT vom Display (nach dem Elektroden-Test).

## Aufräumen (offen)
Reste der Ruuvi-Fehlersuche von 2026-08: `TODO(debug, …)` in `network/ruuvi_ble_scanner.c`, `network/espnow_modem.c` und `network/ble_manager.c`. Prüfen und entfernen (Code-Änderung, Build nötig).

## Letzte Kalibrierungen
- **HX711:** 2026-02-13, Referenz 5 × 3,6 kg = 18,0 kg. Werte in `sensor_config.h` (`SENSOR_HX711_OFFSET_*`/`SCALE_*`).
- **Batterie-ADC:** 2026-05-18, SCALE 1,012, OFFSET 0 (beide Kanäle), Referenz Multimeter 13,0 V.
- **BME680 Temp-Offset:** 4,0 °C (Eigenerwärmung ESP32-S3).
- **BSEC-State-Version:** bei Sensortausch hochzählen (`SENSOR_BME680_BSEC_STATE_VERSION`).

## Hinweise für die Arbeit
- Serielle Ports: feste Symlinks `/dev/ttyESP_SENSOR`, `/dev/ttyESP_DISPLAY` (lokale udev-Regel, nicht im Repo). In der Statusleiste der ESP-IDF-Erweiterung keinen Port auswählen, sonst steht `idf.port` wieder auf `/dev/ttyACM0` (mehrfach Ursache für Flashen aufs falsche Board). Board am Port bestimmen: `esptool.py -p … read_mac`.
- `espnow_modem`-Logs auf WARN (`LOG_LEVEL_SENSORBOARD`), für Fehlersuche vorübergehend INFO.
- Änderungen an `firmware/shared/womo_config.h` oder am Protokoll: mit dem Display zusammen flashen bzw. gemeinsam releasen.

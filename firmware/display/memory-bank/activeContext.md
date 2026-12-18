# Active Context — WoMoHome Display

## WLAN: Sensorboard folgt dem Display (2026-12-18, Branch `feature/wlan-folgt-display`, auf Hardware getestet)

Auslöser: Nach einem WLAN-Wechsel waren Display und Sensorboard stundenlang getrennt. Ursachen (Befund + Prüf-Agent): (1) `womo_wifi_connect` rief bei laufendem WLAN nie `esp_wifi_connect` auf → Display blieb im alten Netz, Autoretry verpuffte; (2) Sensorboard wechselte vor dem Senden des `cmd_ack` → Quittung verloren; (3) „Solaris-Gast“ besteht aus zwei APs (TP-Link, Slate) auf verschiedenen Kanälen → Boards an verschiedenen APs, ESP-NOW tot; (4) Probebetrieb/Event-Wettläufe am Sensorboard. Nutzer gab die Lösung frei („finde eine ordentliche Lösung“, Build/Flash/Monitor erlaubt solange abwesend). Lösung: Display bestimmt Netz und Kanal (`hb` mit `ch`, `ssid`), Sensorboard folgt (Kanalsuche, `wifi_pass_request`, WLAN nur auf dem Display-Kanal, ein WLAN-Task). Display: zentraler `wifi_begin_connect`, Rückkehr ins alte Netz bei gescheitertem Wechsel, `WIFI_STORAGE_RAM`, Zugangsdaten bei `GOT_IP` merken. Details `CLAUDE.md` beider Boards. Tests: `progress.md`.

## Fix: „Sensorboard nicht erreicht“ beim WLAN-Wechsel ohne RUTX11 (2026-12-17, nicht gebaut)

Nutzer meldete nach Wechsel auf „Kein Router“ + neues WLAN: `ESP_ERR_TIMEOUT`, Sensorboard nicht erreicht, danach keine Verbindung mehr. Befund aus Code (Log fehlt, Ursache vermutet): Nutzer-Scan „Netze suchen“ ließ das Funkteil ohne Verbindung auf dem zuletzt gesuchten Kanal; Ersatzkanal 6 wurde auf beiden Boards nie gesetzt; Kanal der letzten Verbindung nur im RAM. Entscheidung Nutzer: A (nach Scan zurück auf ESP-NOW-Kanal) + B (Ersatzkanal setzen, Kanal im NVS, beide Boards) + D (Rückfrage statt Wechsel ohne `cmd_ack`). Zurückgestellt: C (Sensorboard sucht das Display auf allen Kanälen, wenn getrennt) – nötig, wenn beide schon auf verschiedenen gespeicherten Kanälen sitzen. **Sensorboard + Display zusammen flashen.**

## Betrieb ohne RUTX11: Router-Typ + Standort von Hand (2026-12-17, nicht gebaut)

Frage des Nutzers: Geht das System auch mit fremdem Router / nur WLAN? Antwort: ESP-NOW, NTP und Wetter laufen mit jedem WLAN; vom RUTX11 hängen nur WLAN-/LTE-Steuerung, GPS (Standort, Sonnenzeiten) und Tarif ab. Entscheidungen: Router-Typ einstellbar im **AP-Tab** (verworfen: Service-Tab, „Automatisch“ – ein ausgeschalteter RUTX11 sähe aus wie „kein Router“); Ortssuche mit **Open-Meteo Geocoding** (verworfen: Nominatim-Suche, 1 Abfrage/s, größere Antworten); Eingabe im **Wetter-Modal**. API-Test 2026-12-17: Umlaute dürfen fehlen, deutsche PLZ werden nicht gefunden, gleiche Zertifikatskette wie `api.open-meteo.com`. Nebenbei: QWERTZ-Belegung aus beiden Modals nach `gui/womo_keyboard.c` gezogen. Details `CLAUDE.md` (Konnektivitäts-Modal, Wetter), Tests `progress.md`. Nur Display flashen.


## Displaymontage flach: Klemmrahmen Rev B (2026-12-13, Mechanik)

Erster Druck (Rev A) war zu weich, Bohrungen saßen außermittig. Rev B: 218,96 × 136,76 × 3,6 mm, Band 13 mm, 8 Senkschrauben Spax 3,0 × 12, PETG. Druck und Einbau stehen aus. Details `hardware/3D-Druck/README.md`, Skript `hardware/3D-Druck/Display-Halter-flach/Klemmrahmen_build.py`. Keine Firmware-Änderung.

Website (2026-12-13): Klemmrahmen ersetzt auf der Website den alten Halter aus Wandrahmen und Träger (Entscheidung Nutzer, obwohl Rev B noch nicht gedruckt ist). Kartenbild nur der Rahmen in Anthrazit, zweites Bild Rückansicht mit Modul und Sensorboard. Neu: 3D-Ansicht je Mechanik-Karte (`@google/model-viewer`, GLB aus `hardware/3D-Druck/export_glb.py`, Druckteile anthrazit, Nachbarteile halbtransparent). Ablauf für Bilder/GLB: `website/README.md`.

## WLAN-Suche ohne Router schont ESP-NOW (2026-12-08, nicht gebaut)

Anlass: Bei ausgeschaltetem RUTX11 ständig „Gas/Tank/Bat: keine Daten“. Ursache (aus Code, nicht gemessen): Beide Boards versuchten dauernd zu verbinden (Sensorboard 5 × + 30 s Pause, Display Watchdog 15 s + Autoretry 30 s), jeder Versuch sucht alle Kanäle ab → ESP-NOW-Frames verloren, `ctrl` (2 s) hält die Verbindung, die 10-s-Topics fallen 3 × aus. Mit Router an keine Meldungen. Entscheidung Nutzer: Option A (Suche nur auf dem Router-Kanal) + B (Suche über alle Kanäle selten); verworfen: Grenze für „keine Daten“ anheben. Details `CLAUDE.md` (WLAN-Wiederverbindung), Konstanten `WOMO_WIFI_*` in `firmware/shared/womo_config.h`. **Sensorboard + Display zusammen flashen.**
**Test:** Router aus → über 10 min keine „keine Daten“-Meldung; Log `Router nicht gefunden`, alle 2–5 min `Suche Router auf allen Kanälen`. Router wieder an (gleicher Kanal) → beide verbinden sich innerhalb ~15 s (`Router auf Kanal N gefunden`). Neustart mit Router aus, dann Router an → Verbindung spätestens nach 2 min.

## OTA-Update per GitHub Release (2026-12-06, laut Nutzer fertig, per PR nach main 2026-12-17)

Nutzerwunsch: Updates im eingebauten Zustand per PULL, Display prüft und zeigt einen Hinweis, jeder darf installieren. Entscheidungen (Empfehlungen freigegeben): GitHub Releases, Webdateien des Sensorboards eingebettet, gemeinsame Version, Flackern beim Flashen vorerst hinnehmen (kein `SPIRAM_XIP_FROM_PSRAM`). Signierte Images ohne Secure Boot: Die OTA-Prüfung vertraut dem Schlüssel der **laufenden** App (`get_secure_boot_key_digests()` in ESP-IDF), daher signiert jeder Build, privater Schlüssel in `firmware/shared/keys/` (ignoriert). Tab „Software“ statt System-Tab (dort seit Nachtruhe kein Platz). TLS über PEM-Liste `womo_ota_ca_pem.h` (Bundle-Pfad scheitert hier bei knappem SRAM). Code: `network/womo_ota.c`, `sw_*` in `womo_settings_modal.c`, `settings_update_dot` in `main.c`. Release: `tools/release.sh`. Tests: `progress.md`.

**Testverlauf 2026-12-06/07:** 1.1.1 – Sensorboard schlief nach dem Update-Neustart ein (Kaltstart-Regel) und rollte beim Wecken zurück → Fix `ad6497a`, 1.1.1 als Pre-Release markiert. 1.1.2 – Sensorboard-Update ok, Display-Suche nur jedes 3. Mal, Display-Download immer „abgebrochen“: `-0x7100` = TLS-Record > `MBEDTLS_SSL_IN_CONTENT_LEN` 8192 → 16384. Außerdem schlief das Sensorboard während des Display-Downloads ein (Ursache offen: Unterspannung oder Absturz) → Entscheidung Option 1: Kaltstart-Schlaf nur nach Einschalten/Unterspannung, Startgrund `rst` im `cfg`-Topic und im Tab Software. Fehlertexte mit technischem Grund. 1.1.3 – Suche wieder `-0x7100`: eigentliche Ursache `MBEDTLS_SSL_VARIABLE_BUFFER_LENGTH` (Empfangspuffer nach Handshake = min(IN, OUT) = 4096), IN 16384 allein half nicht → Option A: Variable Buffer aus. 1.1.3 → 1.1.4: **komplettes OTA für Sensorboard und Display erfolgreich** (2026-12-07, Wetter/Geocode ok).

**Flackern beim Display-Download (2026-12-07/08):** Bild zitterte/verrutschte über den ganzen eigenen Download (Cache-Sperre beim Flash-Schreiben, RGB-Bounce-ISR erreicht PSRAM nicht), nach Neustart ok. Entscheidung Option 1 (2026-12-08, umgesetzt `19aaff1`): Phase `WOMO_OTA_DISPLAY_PREP` mit Hinweis 4 s, danach Licht aus bis zum Neustart (`ui_update_timer_cb`), bei Fehler wieder an; eigene CPU-Takt-Sperre im Download. Verworfen: 2 = `SPIRAM_XIP_FROM_PSRAM` + `LCD_RGB_ISR_IRAM_SAFE` (~2 MB PSRAM, Bandbreite), 3 = nur Hinweistext. **Testen geht erst mit diesem Code auf dem Display:** Display per USB flashen (zeigt 1.1.4), dann Release 1.1.5. Danach PR `feature/ota-update` → `main`. Release 1.1.1 ist Pre-Release (defekt).

**Test 1.1.5 (2026-12-08):** Erster Durchlauf: Sensorboard aktualisiert (1.1.5), danach **Absturz** (Startgrund `panic`), Display blieb 1.1.4. Licht aus allein (Taste) → kein Absturz. Zweiter Durchlauf (nur Display) ok, Bildschirm dunkel, beide 1.1.5. Verdacht: Eco-Trennung des WLANs kurz nach dem Update-Neustart des Sensorboards (WLAN-Neuaufbau, neuer `wifi_reconnect_task` aus `ca9746b`). Entscheidung A+B: (A) `womo_sensorboard_block_eco()` während der ganzen Installation, (B) Core Dump auf dem Sensorboard (Partition `coredump`, neue Partitionstabelle → **Sensorboard einmal per USB flashen**), ELF-Dateien in `dist/`. Danach Release 1.1.6, Komplett-Test, PR.

**Ursache gefunden (Core Dump 1.1.6, 2026-12-08):** Assert `xQueueSemaphoreTake` in `ruuvi_ble_scanner_get_outdoor()` ← `modem_publish_all()` ← `modem_handle_display_ready()`, während `app_main` noch in `hx711_app_start()` stand. ESP-NOW startet vor den Sensoren; nach dem OTA-Neustart kommt der hb des laufenden Displays sofort → Ruuvi-Mutex noch NULL. Der Absturz-Neustart schaltet die Display-5V ab → Display-Update bricht ab (so auch bei 1.1.2/1.1.5). Eco war nicht die Ursache (Sperre A bleibt, schadet nicht). Fix (Sensorboard): Topics erst nach `espnow_modem_set_sensors_ready()`, NULL-sichere `mutex_take()`. Nächster Schritt: Sensorboard per USB flashen, Release 1.1.7, Komplett-Test, PR.

## Nachtruhe abschaltbar (2026-12-06, gebaut, Hardware-Test offen)

Nutzer meldete: Display-Aus-Automatik „deaktiviert“, trotzdem ab 22 Uhr nach 5 min dunkel. War so gebaut (Ruhezeit fest), aber nicht sichtbar. Entscheidung Option 1: eigener Schalter „Nachtruhe 22-8 Uhr“ (EIN/AUS, Standard EIN, `womo_disp_cfg_t.quiet`) im System-Tab; verworfen: Uhrzeiten einstellbar (später möglich), „deaktiviert“ = nie, nur Text. `SYS_DISP_Y` 172 → 164, damit drei Zeilen passen. Tests: `progress.md`. Danach geplant: OTA-Update per PULL (GitHub Releases, signierte Images ohne Secure Boot) im Branch `feature/ota-update`.

## Alarme Gas/Wasser nachvollziehbar (2026-12-04, gebaut, Hardware-Test offen)

Anlass: Nutzer sah Gas-/Wasser-Alarme ohne erkennbaren Auslöser. Befunde in `main.c`: (1) „keine Daten“-Grenze fest 60 s = Eco-Intervall von `tank`/`gas` → Fehlalarme bei dunklem Display; (2) Füllstand setzte `current` nur im Tick der Wertänderung → nach Quittierung bei jeder Schwankung neuer Alarm; (3) kein Grund sichtbar. Umsetzung (Option A1): Grenze 3 × Intervall (min. 30 s), im Eco-Modus Eco-Intervalle; Status je Flasche/Tank jeden Tick; Grund in der Statuszeile + Log `Alarm <Quelle>: WARNUNG (Gas Vorne 8%)`. Details `systemPatterns.md` (Error-Stack). Nur Display flashen.
**Test:** Display dunkel lassen (ohne Landstrom) → keine „keine Daten“-Meldung mehr. Statuszeile zeigt Grund. Gas unter Grenzwert → einmal quittieren → bleibt ruhig, solange Wert unter Grenze.

## Tank-Quelle in der Beschriftung (2026-12-04, gebaut, Hardware-Test offen)

`tank`-Topic hat neu `s1`/`s2` (`"V"` Votronic, `"S"` Original-Stufensonde). `womo_sensorboard.c` übernimmt sie nach `tank.tank1_src/tank2_src`, `main.c` (`tank_captions_update()`) zeigt „Frisch [V]“ / „Grau [S]“ unter den Tanks und zentriert neu; ohne Feld (alte Sensorboard-Firmware) bzw. ohne Tankdaten nur der Name. Hintergrund (AUTO-Fallback): `firmware/sensorboard/memory-bank/activeContext.md`. **Mit Sensorboard zusammen flashen.**

## Screenshots fürs Handbuch (2026-11-30)

`WOMO_ENABLE_SCREENSHOT` vorübergehend auf 1 für neue Handbuch-Bilder (`docs/handbuch/`, Liste im Chat), danach wieder auf 0. Neu: Erfolgs-/Fehlerton über `screenshot_finish()` in `main.c` (`display_buzzer_success/error`, nur mit Systemtönen EIN).

## Abgleich Gerätezuordnung mit dem Sensorboard (2026-11-30, nicht gebaut)

`womo_sensorboard.c` wertet das neue Topic `cfg` (`crc`) aus: liest die Zuordnung aus NVS (`WOMO_NVS_GASBEE_NS`/`WOMO_NVS_RUUVI_NS`, zwischengespeichert, neu nach `womo_sensorboard_cfg_sync_reload()`), vergleicht die CRC (`firmware/shared/womo_cfg_sync.h`) und sendet bei Abweichung `gasbee_config` + `ruuvi_config` (max. alle `WOMO_CFG_SYNC_RETRY_MS` = 30 s). Anlass und Test: `firmware/sensorboard/memory-bank/activeContext.md`. **Mit Sensorboard zusammen flashen.**

## Strom sparen bei dunklem Hintergrundlicht (2026-10-26, auf Hardware getestet: 1,8 W → 1,5 W)

Messung des Nutzers (INA226): normal 3,3 W, Licht aus 1,8 W, davon Sensorboard 0,7 W → Display dunkel ≈ 1,1 W. Geprüfte Optionen: (1) Pixeltakt senken, (2) DFS 80–240 MHz, (3) UI/Abrufe drosseln, (4) WLAN-Stromsparen/ESP-NOW-Fenster. Entscheidung: erst 1 + 2 umsetzen und messen (`hardware/womo_power.c`, Ergebnis 1,8 → 1,5 W). Option 4 (WLAN/ESP-NOW-Fenster) am 2026-10-26 verworfen, WLAN wird nicht angefasst. Nächste Idee „Display nachts ganz stromlos“ zurückgestellt, siehe `progress.md` Backlog. 4 berührt den Eco-Modus am Sensorboard (dort parallel vom Nutzer begonnen, nicht committet: `sensor_wifi_set_paused`, `WOMO_TOPIC_*_ECO_INTERVAL_MS`) – gemeinsam planen. Hinweis: `LOG_LEVEL_MAIN`/`SETTINGS_MODAL` stehen auf WARN, INFO-Logs aus `main.c` und `womo_settings_modal.c` sind im Monitor unsichtbar.

## Eco-Wunsch ans Sensorboard (2026-10-25, auf Hardware getestet)

`backlight_set()` ruft `womo_sensorboard_set_eco(!on)`: jedes `hb` trägt `eco`, bei Änderung wird sofort ein `hb` gesendet. Gilt für alle Wege, wie das Licht ausgeht (Ruhezeit, Taste, Display-Aus-Automatik). Das Sensorboard spart nur ohne Landstrom und meldet `ctrl.eco` → `power.sb_eco` (noch ohne Anzeige). Der Display-ESP selbst spart noch nicht (Phase 3). **Mit Sensorboard zusammen flashen.** Details: `firmware/sensorboard/memory-bank/activeContext.md`.

## Display-Aus-Automatik (2026-10-25, gebaut, Layout geprüft, Funktionstest offen)

Einstellungen > System > Display: Display-Aus-Automatik (deaktiviert, 1–5 min) und „Bei Meldung einschalten“ (Nie | Nur Alarm | Warnung + Alarm). Bezeichnungen bewusst ohne „Aus: Aus“ gewählt. Entscheidungen: Ruhezeit 5 min oder die kürzere Einstellung; nachts weckt nur ein Alarm; Standard deaktiviert bzw. Warnung + Alarm. Der bisherige Ruhezeit-Timer ist jetzt der allgemeine `backlight_idle_timer`. „Abdunkeln“ heißt Ausschalten, Dimmen kann der Code nicht (CH422G nur Ein/Aus, Hardware nicht geprüft). Tests: `progress.md`.

## Bugfix: Boot-Schleife durch NVS im PSRAM-Task (2026-10-25, auf Hardware getestet)

Nach dem ESP-NOW-Umbau startete das Display ab dem zweiten Boot immer wieder neu (Assert `esp_task_stack_is_sane_cache_disabled` in `peer_load` → `womo_espnow_init` → `sensorboard_init_task`, dessen Stack im PSRAM liegt). Erster Boot lief, weil der NVS-Namespace noch fehlte. Fix: Kopplung wird am Anfang von `espnow_rx_task` (interner Stack) geladen, erst als Peer eingetragen und dann freigegeben. Sensorboard nicht betroffen (`app_main`, keine PSRAM-Stacks).

## Servicebereich in den Einstellungen (2026-10-25, auf Hardware getestet: Geste, PIN, Tab-Reihenfolge)

Entscheidung: Die Kopplung ist eine Servicefunktion und braucht Geste + PIN (S1/P1, `WOMO_SERVICE_PIN` nur in der lokalen `womo_credentials.h`). Der AP-Tab bleibt eine Kundenfunktion (V1): Der Kunde muss das WLAN bei eigenem Router oder geändertem Router-Passwort selbst setzen, Schutz ist die Abfrage des alten Passworts, die Service-PIN gilt als Ausweg. Neue Tab-Reihenfolge Grenzwerte | Sensoren | LTE | AP | System. Service-Tab nur nach PIN (`svc_open`). Tests: `progress.md`.

## Sicherheit: ESP-NOW koppeln + verschlüsseln, `/api/cmd` beschränkt (2026-10-25, nicht gebaut)

Entscheidungen: H1 (HTTP nur `radio_*`, `gas_bottle_replace`, `imu_zero`; auch kein `pwr_12v_*`), E0 (Gegenstelle fest im NVS `espnow_peer`, fremde MACs verworfen), E1 (CCMP mit PMK/LMK aus `womo_credentials.h`), K1 (Kopplung beim ersten Kontakt, am Display „Neu koppeln“ 60 s, Sensorboard koppelt neu, wenn das Display 10 s schweigt). Broadcast trägt nur den Beacon `{"type":"pair"}`. Verworfen: HMAC (keine Vertraulichkeit, Frame-Größe), HTTPS (Aufwand/RAM), PIN (vorerst). Bekannte Lücke: Koppelt sich während eines offenen Sensorboard-Fensters ein Fremdgerät, bleibt das Sensorboard bei ihm, bis am Display „Neu koppeln“ gedrückt wird (Fremdgerät kann ohne Schlüssel nichts lesen/senden). Tests: `progress.md`.

## AP-Wechsel: Sicherheitsabfrage + keine offenen Netze (2026-10-25, Hardware-Test offen, Liste in progress.md)

Vor dem Wechsel weg von einem gespeicherten Netz mit Passwort fragt `ap_pwchk_*` (`womo_settings_modal.c`) das bisherige Passwort ab: Vergleich mit `womo_ap_cfg`, 3 Fehlversuche → 60 s Sperre (nur im RAM). Offene Netze sind in der Scan-Liste gesperrt, Speichern verlangt ≥ `WOMO_WIFI_PASS_MIN_LEN` (8, `womo_config.h`). Das Sensorboard lehnt `wifi_config` mit kürzerem Passwort ab. Offen und als Nächstes geplant: `/api/cmd` des Sensorboards ohne Anmeldung, ESP-NOW unverschlüsselt.

## WLAN-Wechsel für beide Boards (2026-10-25, gebaut)

Einstellungen > AP: `ap_connect_task_fn` sendet `wifi_config` jetzt vor dem eigenen Wechsel und wartet auf das `cmd_ack` (`womo_sensorboard_send_wifi_credentials_wait`, 3 × 3 s), erst dann `womo_wifi_connect`. Vorher wurde einmal gesendet, ohne Wiederholung. Ging der Frame verloren und lag das neue Netz auf einem anderen Kanal, war die ESP-NOW-Verbindung dauerhaft weg. Das Sensorboard testet die Daten selbst (NVS erst nach GOT_IP, sonst zurück auf die alten). Ein falsches Passwort bleibt so nicht hängen. Rückmeldung: `ctrl` liefert `ssid`/`rssi`/`wifi_trial` → `sb_wifi`, Label rechts oben im AP-Tab (`ap_update_sb_label`, alle 2 s). Neue Texte `STR_AP_*`. Verworfene Variante: Display verbindet sich zuerst und gibt die Daten erst danach weiter – scheitert bei Kanalwechsel. **Beide Firmwares zusammen flashen.** Test offen: Wechsel auf ein Netz mit anderem Kanal, falsches Passwort, Stack-Reserve `ap_cfg_conn` im Log.

## GasBee-Akku-Warnung (2026-10-24)

Neue Fehlerquelle `SENSOR_ERR_SRC_GASBEE` (WARNING): Akku < 10 % ohne Laden bzw. Laden bei Außentemperatur < 0 °C (`bme_out`), Konstanten `THRESH_GASBEE_*` in `womo_thresholds.h`. Rot im Tab Sensoren jetzt < 10 % statt 20 %. Hinweis im Einrichten-Assistenten (Schritt USB). Quellennamen des Fehler-Stapels und GasBee-Akkutexte im Tab Sensoren über `womo_locale` (`STR_ERR_SRC_*`, `STR_SENS_BATT_*`). Danach der ganze Tab Sensoren auf `womo_locale` umgestellt (Ruuvi-Status/-Popup, GasBee-Zeilen, Einrichten-Assistent `gbw_*`, `STR_SENS_*`/`STR_GASBEE_*`/`STR_GBW_*`) und dessen Textfelder auf die `*_german`-Fonts (vorher fehlten Umlaute, z. B. „Scan läuft bereits“ in der Statuszeile). Noch fest im Code: Zeitquellen-Namen im Tab System (`NTP (Internet)` …) und weitere Einzeltexte außerhalb des Tabs Sensoren.

Option B (Chiptemperatur nRF52840 als Umgebungstemperatur) geprüft: TEMP-Peripheral laut Product Specification Bereich −40…85 °C, Genauigkeit ±5 °C (Offset bei 25 °C ±2,5 °C), Auflösung 0,25 °C, nur mit HFXO als HFCLK. Misst die Die-Temperatur; beim Laden erwärmen BQ25101/Board den Chip → Wert zu hoch, genau wenn die Warnung greifen soll. Nicht umgesetzt; brauchbar höchstens mit Einmal-Offset-Abgleich gegen den Außensensor und Sicherheitsabstand (z. B. Warnung schon unter +5 °C). Quelle: docs.nordicsemi.com/r/bundle/ps_nrf52840/page/temp.html.

## Doku-Abgleich Display/Sensorboard/GasBee nRF (2026-10-23)

Doku gegen Code/sdkconfig/Lockfile geprüft und korrigiert: GPIO7 (Display-5V) seit Q5-Treiber HIGH = EIN (alte Doku: „HIGH verboten“), LVGL-Task-Stack intern statt PSRAM, LVGL 9.5.0, Fontliste, `womo_buzzer_http`, 8 Fehlerquellen, Icons von SD statt SPIFFS, GasBee passiv + GATT nur zur Kalibrierung, Web-Dashboard gemergt, INA226 Shunt 10 mΩ (Messung offen). ToolBox-Bericht gelöscht, LVGL-Migrationsabschnitt aus `copilot-instructions.md` entfernt. Offen: `main/ui/` (EEZ-Prototyp) wird nicht kompiliert – toter Code.

## Doku: RS485 → ESP-NOW nachgezogen (2026-10-23)

Code nutzt seit Commit `e1eae83` (2026-06) ESP-NOW, die Doku beschrieb noch RS485 (57600 Baud, `hello`/`display_ready`, falsche Intervalle). Korrigiert: CLAUDE.md (Root, Display, Sensorboard), READMEs, `docs/README.md`, `.github/copilot-instructions.md`, beide Memory Banks. Danach Code aufgeräumt: `rs485_*` → `modem_*` (Sensorboard) bzw. `sensor_link_*`/`SENSOR_ERR_SRC_LINK` (Display), tote Pfade entfernt (`hello`/`hb` vom Sensorboard, `display_ready`, `level_start/stop`, Events `HELLO`/`HEARTBEAT`), Kommentare korrigiert. Beide Firmwares gebaut, geflasht und auf Hardware getestet (2026-10-23).

## Git-Stand (2026-10-21)

Branch `openwiki-test` aufgelöst: Inhalt über PR #18 (Tarif, Unwetter, Fixes, Router-Modem-Schutz) und PR #19 (LTE-Tasten) in `main` gemergt, Branch lokal + remote gelöscht. Weiterarbeit direkt auf `main`; eigener Branch + PR nur bei grundlegenden Design-/Systementscheidungen.

## Mobilfunk-Tarif: Ablauf- und Volumenwarnung (2026-10-21, auf Hardware getestet)

Neues Modul `gui/womo_tariff.c/h` (NVS `womo_tariff`), neuer Einstellungs-Tab LTE (zwischen Grenzwerte und System), zwei Fehlerquellen `SENSOR_ERR_SRC_TARIFF`/`SENSOR_ERR_SRC_DATA` (nur WARNING, Text dynamisch über `sensor_err_src_label()`). Termin automatisch aus `valid_until_iso` (neu in `datapass.sh`, Router muss neu deployt werden) oder manuell mit Rhythmus 4 Wochen / 30 Tage / 1 Monat – gedacht auch für andere Tarife. Datumslogik mit Stub-Headern auf dem PC getestet (Monatsende, Schaltjahr, Rollen, Vorlauf aus, Volumen). Nachtrag: −/+/✕-Tasten im LTE-Tab auf Grenzwert-Stil umgestellt (26×26, Symbol in Standardschrift; `lte_make_sym_btn`). Erster Flash: Boot-Schleife (NVS-Schreiben aus `router_poll_task` mit PSRAM-Stack) → behoben, NVS nur noch über `womo_tariff_flush()` im LVGL-Tick. Router: `valid_until` beginnt mit geschütztem Leerzeichen (C2 A0) → awk filtert Ziffern. Offen: Tab-Layout auf dem Display prüfen, Statuszeilen-Länge prüfen.

## Bugfix: Tag-Hintergrund bei Nacht-Schrift (2026-10-21, gebaut ungetestet)

Symptom: nachts helle Schrift, aber Tag-Hintergrund; nach Neustart weg, Ursache nicht per Log belegt. Härtung: `time_update_timer_cb` (`main.c`) merkt `last_applied_mode` erst nach erfolgreichem `load_background_image()` (sonst Retry jede Sekunde) und zieht Hintergrundbild + Bildschirmfarbe einmal pro Minute nach. `womo_theme_get_twilight_color()` prüft Jahr ≥ 2024 und liefert bei ungültiger Zeit die Farbe des aktuellen Modus statt pauschal Tag (ohne Cache). Außerdem: WLAN-Treiber-Tag `wifi` auf `LOG_LEVEL_WIFI` (DELBA-Infos weg).

## RUTX11-Modem-Ausfall + Router-WebUI-Härtung (2026-10-20, deployt, auf Router geprüft)

Symptom: Display/WebUI ohne LTE, `gsmctl` „Couldn't retrieve data“. Befund: Modem in GPIO-Neustartschleife (`modem_trackd`), Ports als `ttyUSB37–39` statt `ttyUSB1–3` → `gsmd` scheiterte; dazu ~90 Zombie-`gsmctl` und gestapelte `poll.sh` (keine Sperre). Wahrscheinlicher Auslöser: congstar-Tarif war pausiert (keine Datenverbindung → RutOS startet Modem neu), unser Polling verhinderte die Erholung. Nicht belegbar, RAM-Log durch Reboot verloren. Reboot + Aufladung behoben.

Fix in `tools/router-webui/deploy.sh` (Commit 857ae71, über PR #18 in `main`): Sperre `/tmp/womo_poll.lock`, `gsmctl` mit `timeout 8`, kein Modemzugriff ohne ubus `gsm.modem0` (`lte.modem` = up/down in `status.json`), `cgi-bin/lte` liest nur Cache, Log-Schnappschuss bei Modem-Ausfall nach `/etc/womo/log/` (max. 5). Geprüft: Sperre greift, `gsm.modem0` existiert im Normalbetrieb. Verbliebene 5 Zombie-`gsmctl` stammen von `rpcd` (RutOS), stabil.

Offen: `simslot` leer (`AT+QUIMSLOT?` liefert keine Ziffer). Display wertet `lte.modem` noch nicht aus (Option: „Modem nicht erreichbar“ im Konnektivitäts-Modal).

## Bugfix: Stack-Overflow om_task + lwIP-Assert (2026-10-20, auf Hardware getestet)

Log: `stack overflow in task om_task`, im nächsten Boot `assert tcp_slowtmr ... persist ticking with empty send buffer`. `om_task` (Open-Meteo, `womo_weather_http.c`) hatte nur 4096 Byte Stack für HTTPS/TLS; andere HTTPS-Tasks 6–8 KB. Auf 8192 (PSRAM) erhöht, Stack-Reserve wird nach jeder Abfrage gemessen (`ESP_LOGW` < 1 KB, sonst `ESP_LOGD`). Vermutung: lwIP-Assert ist Folgeschaden (unerkannter Überlauf, Canary-Check nur beim Taskwechsel, lwIP-Strukturen ebenfalls im PSRAM). Falls der Assert wiederkommt: `CONFIG_FREERTOS_WATCHPOINT_END_OF_STACK` temporär aktivieren und weitersuchen.

Health-Log reaktiviert: `log_runtime_heap_stats()` (`main.c`, aus `router_poll_task`, alle `HEAP_LOG_POLL_CYCLES` ≈ 10 min) loggt per `ESP_LOGW` Uptime, internen/DMA-Heap (frei, größter Block, Minimum) und Stack-Reserve von `router_poll`/`wifi_autoretry`. Kein PSRAM-Abfragen (Flackern). `geocode` misst seine Stack-Reserve nach jeder HTTPS-Abfrage wie `om_task`. Erster Langzeitlauf (~4,2 h, 2026-10-20): interner Heap stabil bei ~71,5 KB frei / 31,7 KB größter Block. `gsmctl -o`-Fehler „Couldn't retrieve data“ geklärt, siehe RUTX11-Modem-Abschnitt.

## Unwetter: Meteoalarm ersetzt durch eigene Auswertung (2026-10-20, auf Hardware getestet)

Meteoalarm lieferte HTTP 404 (Endpunkt `for-coordinates` existiert nicht). MeteoGate-EDR (`api.meteogate.eu/warnings`) geprüft: nur Länder-IDs, Antworten bis ~850 KB (IT) → verworfen. Neu: `womo_weather_warn.c/.h` wertet 24 Open-Meteo-Stundenwerte (`hourly`, in `womo_weather_http.c` mit abgefragt) nach DWD-Warnkriterien aus (Wind, Starkregen, Dauerregen, Schnee nach Höhe, Gewitter, gefrierender Regen, Frost, Hitze). Ergebnis über `womo_weather_http_set_warn_callback()` → `weather_warn_update_cb` in `main.c`: Stufe 1 nur im Forecast-Modal, ab Stufe 2 Badge + Auto-Popup. Texte über `STR_WARN_*`. Regeln auf dem PC mit echten Open-Meteo-Daten und Testfällen geprüft. `womo_meteoalarm.*` und `harica_root_pem.h` gelöscht.

## Einstellungs-Modal umgebaut (2026-10-19, gebaut, noch nicht auf Hardware getestet)

Tabs jetzt AP | Sensoren | Grenzwerte | System (AP = Starttab, `enum TAB_*`). Sprache und RTC-Info sind in den System-Tab gewandert (zwei Spalten: Töne + Sprache | Zeit / RTC, `system_time_info_refresh()`). „RTC / Temp / Gas“ heißt jetzt „Sensoren“ (`build_tab_sensoren`, Ruuvi + GasBee nach oben gerückt, Platz für weitere Sensoren). Alle Texte der umgebauten Tabs über `womo_locale` (neue `STR_SET_TAB_*`, `STR_TIME_*`, `STR_SENS_*`, `STR_ON/OFF`), Live-Update in `settings_locale_cb()`. Die Ton-Buttons lesen ihren Zustand jetzt aus dem Buzzer-Modul statt aus dem Button-Text. Noch hart codiert: Statustexte Ruuvi/GasBee/Assistent, AP-Tab, Popups.

## GasBee-Einrichten-Assistent (2026-10-18, auf Hardware getestet, Ruuvi-Scan läuft ebenfalls)

Scan-Popup für GasBee ersetzt durch Assistenten `gbw_*` (`womo_settings_modal.c`): USB anstecken → gefunden → übernehmen → kalibrieren (Nullpunkt, Referenzgewicht in g, Prüfung ±1 %/±50 g nach ≥ 2 Messzyklen) → USB abziehen. Ruuvi- und GasBee-Ergebnisse gehen jetzt über ein Abholfach + `rtc_poll_timer_cb` (vorher `lvgl_port_lock(-1)` im RX-/esp_timer-Task). `make_cfg_row()` mit Button-Text/-Breite. Neue API in `womo_sensorboard.h`: `send_gasbee_setup_scan`, `send_gasbee_cal_session`, `send_gasbee_cal`, `set_gasbee_cal_result_callback`; `cfg`/`seq` in `womo_gasbee_scan_entry_t`, `config_mode` in `hx711.bee[]`.

## Scan-Listen ein Frame pro Gerät (2026-10-18, auf Hardware getestet)

`ruuvi_scan`/`gasbee_scan` kommen jetzt als ein Frame pro Gerät (`sid`, `idx`, `cnt`). `womo_sensorboard.c` setzt zusammen (`scan_asm_*`, esp_timer 1 s Timeout), GUI-Callbacks unverändert. Nur zusammen mit passender Sensorboard-Firmware lauffähig.

## GasBee-Zuordnung im Einstellungs-Tab (2026-10-17, auf Hardware getestet)

Tab „RTC / Ruuvi“ → „RTC / Temp / Gas“. Neuer Abschnitt „Gaswaage (GasBee)“
(Flasche A/B, Scan-Popup, NVS `womo_gasbee_cfg`, `cmd:"gasbee_config"`), Layout
des Tabs verdichtet (gemeinsame Zeilenfunktion `make_cfg_row()`, gemeinsame
Statuszeile `rtc_tab_set_status()`). `womo_sensorboard.c/h`: Parser für `hx.src`
+ Akku/Flags je Flasche, Topic `gasbee_scan`, Kommandos `gasbee_config`/
`gasbee_scan_request`. Gegenstück im Sensorboard: `gasbee_ble_scanner.c`,
`gas_source.c`. Scan + Zuordnung Flasche A funktioniert.

## Datenvolumen-Anzeige im LTE-Panel (2026-10-04)

Neue Funktion `womo_router_get_data_pass()` in `womo_router_uci.c/h`: liest
`http://<ROUTER_IP>:8080/datapass.json` (statische Datei der dedizierten
Router-WebUI-uhttpd-Instanz, kein ubus/Login nötig — siehe
`tools/router-webui/deploy.sh`, dort per Cron alle 30 min + einmalig nach
Boot aktualisiert). Liefert Restvolumen/Gesamtvolumen/Einheit/Gültigkeit
des aktuellen Congstar-Datenpasses (Quelle: pass.telekom.de).

Wichtig: Die Telekom-Seite nennt das Feld irreführend
"remaining-volume-value", zeigt aber tatsächlich das **Restvolumen**
(verifiziert gegen die Congstar-App) — NICHT den Verbrauch. In `main.c`
und `womo_connectivity_modal.c` entsprechend als "remaining" (nicht
"used") benannt.

Poll-Rhythmus in `router_poll_task` (main.c): eigener, viel selteneren
Zähler (`ROUTER_DATAPASS_POLL_CYCLES` = 30 min) statt der normalen 15s,
da sich der Wert serverseitig eh nur alle 30 min ändert — plus einmal
sofort nach Verbindungsaufbau (`poll_count == 1`).

Anzeige: zweite Zeile im LTE-Status-Label des Connectivity-Modals
(`update_lte_status_label()`), Format `"<Betreiber> (<Signal>%)\n<Rest>/<Gesamt>
<Einheit> - bis <Datum>"`. Noch nicht auf echtem Display geprüft, ob
zwei Zeilen im `LV_LABEL_LONG_DOT`-Modus sauber dargestellt werden.

**Voraussetzung:** Setzt voraus, dass `tools/router-webui/deploy.sh`
auf dem RUTX11 ausgeführt wurde (Port-8080-Instanz + `/etc/womo/`).
Ohne das liefert `womo_router_get_data_pass()` einfach ESP_FAIL,
Datenvolumen-Zeile bleibt im Display unsichtbar (kein harter Fehler).

## RUTX11 Dual-Radio-WLAN-Uplink: 2,4GHz + 5GHz (2026-09-17)

Ausgangsproblem: WLAN-STA-Uplink (Ziel: Gastnetz zu Hause, 5 GHz) konnte am
RUTX11 nicht verbinden ("Verbindung wird gesucht"), obwohl der Router über
den AP erreichbar war. Root Cause: `default_radio1` (STA-Sektion) war auf
`device: radio0` konfiguriert — dieselbe physische 2,4-GHz-Funkeinheit wie
der AP „Malibu-622" (`default_radio0`). `iwinfo devices` zeigte deshalb nur
ein aktives Interface (den AP); für die STA-Sektion wurde nie ein eigenes
Interface hochgefahren.

Hardware-Fakt (per `iw phy phy0 info` verifiziert): radio0 (2,4 GHz)
unterstützt AP+STA gleichzeitig auf einem Chip, aber nur auf **demselben
Kanal** (`#channels <= 1`). radio1 (5 GHz, Kanal 36+, VHT80) ist komplett
eigenständig.

Architekturentscheidung (Option A, siehe Konversation): Zwei feste
STA-UCI-Sektionen für Dual-Radio-Uplink, beide auf `network: wan1` (mwan3
unverändert, kennt nur die logische Schnittstelle):
- `default_radio1` → `device: radio1` (5 GHz, eigenständig)
- `sta_radio0` (neu angelegt) → `device: radio0` (2,4 GHz, Kombi-Betrieb
  mit dem AP, gleicher Kanal)

Nur eine der beiden ist je `disabled=0`; welche, entscheidet der Kanal des
vom Nutzer gewählten Scan-Ergebnisses (≥36 → 5GHz-Sektion, sonst 2,4GHz).

**Code-Änderungen:**
- `womo_router_uci.h`: `womo_router_channel_is_5ghz()` (Band aus Kanal),
  `womo_router_wifi_set_sta()` um `channel`-Parameter erweitert.
- `womo_router_uci.c`: `find_sta_interface()` komplett umgebaut (prüft nur
  noch die zwei festen Sektionen, kein UCI-Full-Dump-Scan mehr, kein
  Caching mehr — Zustand kann sich durch Connect/Disconnect jederzeit
  ändern). `womo_router_wifi_set_sta()` wählt Ziel-Sektion nach Band,
  deaktiviert die jeweils andere. `womo_router_wifi_scan()` scannt jetzt
  **alle** vorhandenen Interfaces (beide Radios) statt nur eines;
  `device_is_sta()` → `device_scan_would_disrupt()` (schließt nur noch
  aktiv assoziierte STA-Interfaces aus, nicht mehr jedes im Client-Modus —
  ein noch unverbundenes STA-Interface darf gescannt werden).
- `womo_connectivity_modal.c`: Scan-Liste zeigt Band hinter der SSID
  („SSID (2,4 GHz) / (dBm / %)"). Ausgewählter Kanal wird durch den
  gesamten Connect-Flow gereicht (`selected_channel` im Modal-Context,
  `wifi_connect_params_t.channel`, Snapshot-Feld `wifi_channel` als
  Fallback beim Reconnect ohne neuen Scan).

**Router-seitig bereits live umgesetzt** (nicht im Git-Repo, reine
Config): `sta_radio0`-Sektion angelegt, `default_radio1.device` auf
`radio1` korrigiert, committed.

**Vorsicht bei künftigen `wifi reload`-Aufrufen an diesem Router:** Ein
`wifi reload` mit einer STA-Sektion mit leerer `ssid` hat den Router
einmal temporär komplett unresponsive gemacht (Reboot nötig). Sektionen
vor einem Reload immer mit gültiger SSID oder `disabled=1` belassen.

**Noch nicht getestet:** Echter Verbindungsaufbau zu einem 2,4-GHz-Netz
über die neue `sta_radio0`-Kombi-Sektion (AP+STA gleichzeitig auf
radio0) — nur die 5-GHz-Seite (Gastnetz zu Hause) ist live verifiziert.

## RUTX11-LAN-Subnetz geändert: 192.168.10.1 → 192.168.55.1 (2026-09-17)

Ursache: Subnetz-Kollision zwischen dem Wohnmobil-RUTX11-LAN (`192.168.10.0/24`)
und dem Heimnetz (nutzt dasselbe Subnetz). Sichtbar geworden, als über ein
VPN ins Heimnetz bei aktivem Tunnel der Wohnmobil-RUTX11 nicht mehr erreichbar
war — die vom VPN mitgebrachte Route für das Heimnetz-Subnetz gewann gegen die
lokale Route zum Wohnmobil-Router.

Fix: RUTX11-LAN-IP am Router selbst auf `192.168.55.1` umgestellt (unüblicher
Bereich, keine Kollisionsgefahr mit typischen Heim-/Campingplatz-Subnetzen).
Code angepasst an 4 Stellen:
- `firmware/shared/womo_config.h` (`WOMO_ROUTER_IP`)
- `firmware/display/main/Kconfig.projbuild` (Default `WOMO_ROUTER_IP`)
- `firmware/display/main/network/womo_router_uci.h` (Fallback `CONFIG_WOMO_ROUTER_IP`)
- `firmware/display/sdkconfig` (aktueller Build-Wert)

Separat (reine Router-Konfiguration, kein Code-Bezug): LTE-Interface
(`mob1s1a1`) am RUTX11 von `pdptype: ip` auf `pdptype: ipv4v6` umgestellt,
damit die Telekom-APN `internet.telekom` auch IPv6 per DHCPv6-PD liefert
(Voraussetzung für den IPv6-only-VPN-Zugang zum Heimnetz über LTE).

## Aktueller Fokus

Branch `feature/sensorboard-webdashboard`. Zuletzt abgeschlossen: Vollständige Überarbeitung des Konnektivitäts-Modals und des WiFi/LTE-Pill-Buttons. Commit `a321dc8`.

## Zuletzt abgeschlossen (diese Session)

- [x] AP-Code aus `womo_connectivity_modal.c` entfernt (RUTX11-AP-Felder)
- [x] `womo_connectivity_snapshot_t` umgebaut: ESP32-eigene WiFi-Felder statt RUTX11-AP
- [x] `s_router_reachable` Fix: nur via `womo_router_get_wifi_status()` (HTTP/UCI) gesetzt
- [x] Early-return Bug in `update_wifi_status_label()` / `update_lte_status_label()`: `!router_reachable`-Block jetzt zuerst
- [x] Settings-Modal: 5 Tabs (Sprache, RTC, Grenzwerte, System, AP-Konfiguration)
- [x] `womo_ap_cfg_load()` in `womo_settings_modal.h` exportiert
- [x] Boot-WiFi auf gespeicherte AP-Konfiguration aus NVS umgestellt
- [x] WiFi/LTE-Pill-Button: AP-Sektion (grüne Mitte, 16×36 px) mit „A/P"-Label, zwei schwarze Divider bei CENTER ±9, Pill 118 px breit

## Bugfix: bme_in/bme_out „valid"-Erkennung (2026-08-24)
`womo_sensorboard.c`: `valid` wurde bisher gesetzt sobald `temp_c`/`rh_pct`/`press_hpa`
im JSON-Frame vorhanden waren ([:966](../main/sensorboard/womo_sensorboard.c#L966),
[:1008](../main/sensorboard/womo_sensorboard.c#L1008)) — das Sensorboard sendet diese
Felder aber immer, auch als `0.0`-Platzhalter wenn gar kein Sensor (weder verkabelt
noch Ruuvi) verfügbar ist. Folge: Außen-Sensor wurde fälschlich als „Bus-Sensor aktiv"
gemeldet, obwohl nichts angeschlossen war → Ruuvi-Scan-Button in den Settings blieb
disabled (`ruuvi_wired_active()` in `womo_settings_modal.c:922-927`).

Fix: Bedingung auf `cJSON_IsString(chip)` umgestellt — das `chip`-Feld sendet das
Sensorboard nur, wenn tatsächlich Daten vorliegen (verkabelt oder Ruuvi-Fallback),
siehe `sensorboard/main/network/espnow_modem.c`.

## Ruuvi-Scan-Fehlersuche (offen, 2026-08-25)
`ruuvi_scan_request` (Settings-Button) bekommt keine ACK-Antwort vom Sensorboard
("waiting for ACK for ~4s"), Popup bleibt leer. Bug gefunden+gefixt: `ruuvi_scan_btn_cb()`
in `womo_settings_modal.c:1150` brach bei `s_ruuvi_scan_in_progress` (bis zu 4s nach jedem
Versuch) komplett stillschweigend ab → wiederholtes Drücken zeigte keinerlei Reaktion.
Jetzt Statusmeldung "Scan läuft bereits - bitte warten" ergänzt.

Kompletter Code-Audit (`ruuvi_ble_scanner.c/.h`, `ble_manager.c` Sensorboard-seitig,
Frame-Parsing/Pending-Tracking hier) zeigt keinen Logikfehler, der erklärt warum auch
ein einzelner isolierter Tastendruck keine Antwort bekommt. `LOG_LEVEL_SENSORBOARD` hier
war auf `ESP_LOG_WARN` (`display_config.h:28`) → RX/ACK-Verarbeitungslogs für Tag
`sensorboard` unsichtbar, während sensorboard-seitig `LOG_LEVEL_SENSORBOARD` bereits auf
INFO stand — asymmetrisch, daher blind auf dieser Seite. Jetzt ebenfalls temporär auf
`ESP_LOG_INFO` gesetzt. Nach Abschluss der Fehlersuche beide Seiten zurück auf `WARN`.
Nächster Schritt: einzelnen isolierten Scan-Tastendruck testen, Sensorboard- UND
Display-Monitor parallel beobachten (RX/TX auf Sensorboard, Frame-Verarbeitung hier).

**Root Cause gefunden (Sensorboard-seitig):** Race Condition in
`ble_manager_init()` (`sensorboard/main/network/ble_manager.c`) — `s_ready`
wurde nach `nimble_port_freertos_init()` gesetzt, wodurch der allererste
Scan-Start-Versuch beim Boot lautlos verworfen wurde. NimBLE-Scan lief seitdem
nie. Fix angewendet (`s_ready` jetzt davor gesetzt). Danach: erster Scan
funktioniert, aber wiederholte Scans laufen wieder in "Keine Antwort vom
Sensorboard" (altes Timeout-Symptom, jetzt seltener/intermittierend statt
permanent). GasBee als Ursache ausgeschlossen (Hardware existiert noch nicht).

**Robustheit ergänzt:** `ruuvi_scan_btn_cb`/`ruuvi_scan_timeout_cb` in
`womo_settings_modal.c` hatten keinen Retry für den `ruuvi_scan_request`-
Kommando-Umlauf (im Gegensatz zu periodischen Topics, die sich durch
Wiederholung selbst heilen). Jetzt bis zu `RUUVI_SCAN_MAX_RETRY=2` automatische
Wiederholungen bei Timeout, Statusanzeige "Keine Antwort - Versuch X/Y"
während Retry. Retry-Zähler wird bei neuem manuellem Scan-Start zurückgesetzt.

**Stuck-State-Bug gefunden+behoben (2026-08-25):** Nutzer berichtete: nach
längerem Testen findet der Scan-Button irgendwann gar nichts mehr, aber
Schließen+Neuöffnen des Settings-Modals behebt es sofort. Ursache: Cleanup-
Code beim Modal-Schließen setzt `s_ruuvi_scan_in_progress = false` explizit
zurück — das ist die einzige Stelle außer Erfolg/finalem Timeout, die das tut.
Wenn `lv_timer_create()` für den 4s-Timeout je fehlschlägt (NULL, z. B. bei
LVGL-Timer-Pool-Erschöpfung durch nicht sauber aufgeräumte Timer über viele
Scan-Versuche), blieb die Flag für immer `true` hängen → Button reagierte
dauerhaft nur noch mit "Scan läuft bereits", bis Modal neu geöffnet wurde.
Fix: NULL-Check nach `lv_timer_create()` an beiden Stellen (`ruuvi_scan_btn_cb`
und Retry-Pfad in `ruuvi_scan_timeout_cb`) — bei Fehlschlag wird die Flag
sofort zurückgesetzt statt dauerhaft hängen zu bleiben.

## Bugfix: WLAN-Scan hängte Router-Uplink ein (2026-08-30)

Symptom: Scan-Button in der WLAN-Spalte des Konnektivitäts-Modals zeigte
inkonsistent mal 1 Netz, mal alle ~9 Netze der Umgebung. Einmal
führte der Scan sogar dazu, dass die Router-WLAN-Verbindung komplett einfror
(LuCI-Weboberfläche nicht mehr erreichbar), bis der Nutzer manuell das
Uplink-Netz wechselte.

Root Cause: `womo_router_wifi_scan()` in `main/network/womo_router_uci.c`
nahm ungeprüft das erste von `iwinfo devices` gelieferte Interface für den
Scan — je nach Zustand/Timing konnte das auch das **aktive STA/Client-
Uplink-Interface** treffen. Ein `iwinfo scan` auf einem gerade verbundenen
Client-Radio zwingt es zum kanalübergreifenden Scannen und kann die
Verbindung einfrieren.

Verifiziert durch Nutzer direkt am Router: `radio0`/`wlan0` = AP,
`radio1`/`wlan1` = STA (Uplink zu Malibu-622).

Fix: Neue Hilfsfunktion `device_is_sta()` (analog zum bereits vorhandenen
Muster in `womo_router_get_wifi_status()`) prüft per `iwinfo info` den
`mode` jedes Kandidaten-Interfaces und schließt `mode=="Client"` sowohl bei
der `iwinfo devices`-Auswertung als auch in der Fallback-Liste aus. Damit
wird nie mehr auf dem aktiven Uplink-Interface gescannt — robust auch bei
Namensänderungen nach Router-Reset/Update, da kein Hardcoding auf
"wlan0"/"wlan1".

## Offene Fragen / nächste Schritte

- Kalibrierungs-Web-UI (HX711, Batterie, Tank) — größeres Feature, noch nicht begonnen
- GasBee BLE-Verbindungsstatus im Hauptscreen anzeigen

## Letzte Architekturentscheidungen

| Entscheidung | Begründung |
|---|---|
| `s_router_reachable` nur via WiFi-UCI | LTE/AP-Abfragen (gsmctl) geben `ESP_OK` mit leeren Daten auch ohne RUTX11 zurück |
| AP-Status als grüne Sektion im Pill-Button | Separater AP-Button visuell unpassend; Integration in bestehenden Button sauberer |
| `update_router_btn_overlay()` vereinfacht | Overlay-Approach (Linien, Labels über Icons) durch einfache Farbänderung ersetzt |
| Early-return Reihenfolge in Modal-Update | Task-/Cooldown-Returns dürfen `!router_reachable`-Block nicht überspringen |

# WoMoHome Display Firmware

ESP-IDF v5.5.2 · LVGL v9.5 · ESP32-S3 (Waveshare ESP32-S3-Touch-LCD-7)

## Hardware

| Komponente | Beschreibung |
|---|---|
| **Board** | Waveshare ESP32-S3-Touch-LCD-7 (800×480, RGB565) |
| **MCU** | ESP32-S3-WROOM-1, 16 MB Flash, 8 MB PSRAM (Octal) |
| **Display** | 7" IPS, ST7701 RGB-Interface, Double-Buffer + Direct-Mode |
| **Touch** | GT911 (I2C), CH422G GPIO-Expander für Backlight/Reset |
| **ESP-NOW** | Funkverbindung zum Sensorboard (JSON, max. 250 Byte pro Frame; RS485-Klemme des Boards ungenutzt) |
| **SD-Karte** | Hintergrundbilder, optional |

## Funktionen

- **Hauptscreen**: Temperatur (innen/außen), Luftdruck + Trend-Pfeil, Feuchte, Kompass, Neigung
- **Batterien**: 2× Balken mit Spannung, Warnung bei Unterspannung
- **Tanks**: Frischwasser + Grauwasser mit Füllstand, Verbrauchsrate, Restdauer
- **Gas**: 2× Flaschengewicht, aktiver Verbrauch, Restdauer
- **Wetter**: Aktuelles WMO-Symbol + Temperatur (Open-Meteo), Tipp auf Icon → 5-Tage-Vorhersage-Modal; eigene Unwetter-Auswertung aus den Open-Meteo-Stundenwerten (DWD-Warnkriterien, keine amtliche Warnung): Stufe 1 nur im Modal, ab Stufe 2 Badge am Wetter-Icon + Auto-Popup
- **Sonnenauf-/-untergang**: Berechnung aus GPS-Position (womo_sun_calc), Anzeige im Hauptscreen
- **Konnektivität**: Modal mit AP-Status, WLAN-Scan/Connect, LTE Ein/Aus (Router UCI)
- **Router-Typ** (Einstellungen > AP): RUTX11 oder „Kein Router“ (fremder Router, Hotspot, Campingplatz-WLAN) – ohne RUTX11 keine Router-Abfragen, WLAN-/LTE-Spalte, Router-LEDs und Tarif ausgeblendet, ESP-NOW unverändert
- **Standort von Hand**: Ortssuche im Wetter-Modal (Stift/Ortsname, Open-Meteo Geocoding) für Wetter, Ortsname und Sonnenzeiten ohne GPS; Rangfolge Live-GPS > Standort von Hand > letzte GPS-Position (NVS)
- **Router-LEDs**: Separate Statusanzeige für WLAN/LTE/GPS-Empfang des Routers
- **Steuerung**: 12V Bordnetz + Multimedia per ESP-NOW-Kommandos ans Sensorboard
- **Fehler-Management**: Fehler-Stack mit Latching, Quittierung per Touch, Buzzer-Alarm (Warn/Alarm-Ton bei neuen unquittier­ten Fehlern)
- **Einstellungs-Modal**: Tabs Grenzwerte | Sensoren | LTE | AP | System | Software – Ruuvi-Tags und GasBee-Waagen einrichten (inkl. Kalibrier-Assistent), Schwellwerte für Gas/Frisch-/Grauwasser (NVS), Töne, Sprache DE/EN, Zeit/RTC, Firmware-Update
- **Firmware-Update (OTA)**: Display prüft täglich das neueste GitHub-Release, oranger Punkt am Einstellungs-Button bei neuer Version, Installation im Tab Software (erst Sensorboard, dann Display, signierte Images, Rollback). Details: `firmware/shared/OTA.md`
- **Mobilfunk-Tarif**: Warnung vor Tarifablauf und bei wenig Restvolumen im Fehler-Stack; Termin automatisch aus pass.telekom.de (Router-WebUI-Tool) oder manuell mit Rhythmus (4 Wochen / 30 Tage / 1 Monat), Einstellungen im Tab LTE
- **Screenshot** (nur Entwicklung, `WOMO_ENABLE_SCREENSHOT` in `display_config.h`, Standard aus): Long-Press in die Ecke oben rechts (60×60 px, auch bei offenem Modal) → BMP auf SD-Karte (`/sdcard/screenshots/screen_JJJJMMTT_HHMMSS.bmp`, ~1,1 MB, wird nie überschrieben); Rückmeldung per Ton bei eingeschalteten Systemtönen: Erfolgston = gespeichert, Fehlerton = nicht gespeichert (keine SD-Karte, Schreibfehler, Aufnahme läuft noch)
- **Tag/Nacht**: Automatischer Themenwechsel (Sonnenauf-/-untergang), Backlight-Steuerung

## Externe Anbindungen

| Dienst | Zweck | TLS |
|---|---|---|
| Open-Meteo | Aktuelles Wetter, 5-Tage-Vorhersage, 24 Stundenwerte für die Unwetter-Auswertung | ISRG Root X1 (PEM, eingebettet) |
| Nominatim | Reverse Geocoding | ISRG Root X1 (PEM, eingebettet) |
| Open-Meteo Geocoding | Ortssuche für den Standort von Hand | ISRG Root X1 (PEM, eingebettet) |
| Teltonika RUTX11 | WLAN/LTE/GPS-Steuerung (nur mit Router-Typ RUTX11) | HTTP (LAN) |
| GitHub Releases | Firmware-Update (Manifest + Images) | PEM-Liste `womo_ota_ca_pem.h` (USERTrust/Sectigo, ISRG, DigiCert) |

## Projektstruktur

```
main/
├── main.c                      Startup, GUI-Update-Loop, Task-Orchestrierung
├── assets/
│   └── ducato_asset            Fahrzeuggrafik (eingebettet)
├── gui/
│   ├── womo_theme              Tag/Nacht-Umschaltung
│   ├── womo_locale             Texte DE/EN (alle UI-Strings, Datum, Wochentage)
│   ├── womo_fonts_german       5× Montserrat mit dt. Sonderzeichen + 2× Material-Icons
│   ├── womo_battery            Batterie-Widget
│   ├── womo_tank               Tank-Widget
│   ├── womo_gas_bottle         Gas-Flaschen-Widget
│   ├── womo_weather            Wetter-Icon-Mapping (WMO → LVGL)
│   ├── womo_forecast_modal     5-Tage-Vorhersage Modal (Open-Meteo daily)
│   ├── womo_place_dialog       Dialog „Standort“: Ortssuche + Trefferliste (aus dem Wetter-Modal)
│   ├── womo_keyboard           gemeinsame QWERTZ-Belegung für lv_keyboard
│   ├── womo_event_log          Meldungsprotokoll (RAM + SD logs/meldungen.csv)
│   ├── womo_event_log_modal    Fenster „Meldungen“ (langer Druck auf die Statuszeile)
│   ├── womo_connectivity_modal WLAN/LTE/AP-Steuerung
│   ├── womo_router_leds_modal  Router-LED-Statusanzeige
│   ├── womo_settings_modal     Einstellungs-Modal: Tabs Grenzwerte | Sensoren | LTE | AP | System | Software
│   ├── womo_tariff             Mobilfunk-Tarif: Ablauf-/Volumenwarnung (NVS-Persistenz)
│   ├── womo_display_cfg        Display-Aus-Automatik, Nachtruhe, Einschalten bei Meldung (NVS womo_disp)
│   └── womo_thresholds         Schwellwert-Verwaltung (NVS-Persistenz)
├── hardware/
│   ├── waveshare_rgb_lcd_port  LCD + Touch + CH422G Init
│   ├── lvgl_port               LVGL Flush, Buffer, Task, Indev
│   ├── buzzer                  Piezo-Buzzer (Warn/Alarm-Töne)
│   └── womo_power              Eco bei dunklem Licht (Pixeltakt, DFS)
├── network/
│   ├── womo_wifi               STA-Verbindung + NVS-Passwort-Speicher (RUTX11)
│   ├── womo_weather_http       Open-Meteo API (aktuell + 5-Tage daily + 24 h hourly)
│   ├── womo_weather_warn       Unwetter-Auswertung aus Stundenwerten (DWD-Kriterien)
│   ├── womo_ota                Firmware-Update Display + Sensorboard (GitHub Releases)
│   ├── womo_geocode            Nominatim Reverse Geocoding
│   ├── womo_router_uci         RUTX11 UCI JSON-RPC
│   ├── womo_router_cfg         Router-Typ RUTX11 / kein Router (NVS womo_router)
│   ├── womo_place              Standort von Hand (NVS womo_loc) + Ortssuche Open-Meteo
│   ├── womo_buzzer_http        HTTP-Endpunkt für externen Buzzer-Trigger
│   ├── womo_http_mutex         TLS-Session-Serialisierung
│   └── isrg_root_x1_pem.h     Let's Encrypt Root-Zertifikat
├── espnow/
│   └── womo_espnow             ESP-NOW-Transport (Init, Kopplung + Verschlüsselung, Senden/Empfangen)
├── sensorboard/
│   └── womo_sensorboard        Sensorboard-Protokoll: JSON-Parsing, Kommandos/ACK, Heartbeat, Merge-Snapshot
├── storage/
│   └── womo_sd                 SD-Karten-Zugriff (Hintergrundbilder, Screenshots)
└── time/
    ├── womo_time               SNTP + RTC-Sync
    └── womo_sun_calc           Sonnenauf-/-untergang aus GPS-Koordinaten
```

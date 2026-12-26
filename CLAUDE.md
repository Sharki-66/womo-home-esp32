# Claude Code — WoMoHome ESP32 Projekt

## Arbeitsweise (verbindlich)

### Optionen vor Implementierung
Bei jeder Entscheidung die eine Auswahl erfordert (Libraries, Frameworks, Architektur, Tools, APIs):
1. **Recherche** — verfügbare Optionen ermitteln
2. **Präsentation** — Optionen mit Vor-/Nachteilen vorlegen, Empfehlung begründen
3. **Warten** — auf explizite Freigabe durch den Nutzer
4. **Erst dann umsetzen**

Das gilt auch wenn eine Option klar besser erscheint. Keine eigenständige Vorauswahl mit nachträglicher Begründung.

### Nur Fakten, kein Raten
- Keine Annahmen über Hardware, Pinbelegung, Protokolle oder Werte — immer aus Code, Schaltplan oder Messung ableiten
- Unbekannte Werte als TODO kennzeichnen mit Erklärung wie der korrekte Wert ermittelt wird
- Kalibrierungswerte und Hardware-Parameter immer aus echten Messungen ableiten, nie schätzen

### Libraries bevorzugen
- Vor jeder Eigenimplementierung nach fertigen, gepflegten Libraries suchen (ESP Component Registry, GitHub)
- Bewertungskriterien: ESP-IDF v5.x Kompatibilität, Aktivität, Lizenz, Abhängigkeiten, Projektpassung
- Eigenimplementierung nur wenn: keine passende Library existiert, Library-Overhead nicht vertretbar, oder Nutzer es explizit wünscht

### Dokumentation mitpflegen
Bei jeder Code-Änderung die betroffenen Dateien mitaktualisieren:
- `docs/handbuch/README.md` – Nutzerhandbuch, bei jeder Änderung an Bedienung, Anzeigen, Tasten oder Einrichtungsabläufen (Screenshots: `WOMO_ENABLE_SCREENSHOT` in `firmware/display/main/display_config.h`, Bilder als PNG nach `docs/handbuch/img/`)
- `CLAUDE.md` im jeweiligen Firmware-Verzeichnis (Protokoll, Konfiguration)
- `README.md` im jeweiligen Firmware-Verzeichnis (Hardware, Struktur, Topics)
- `sensor_config.h` / analoge Konfigurationsdateien

---

## Projektüberblick

**Ziel:** Digitales Cockpit für ein Wohnmobil (Ducato-Basis). Sensordaten erfassen, anzeigen und Bordnetz steuern.

| Teilprojekt | MCU | Verzeichnis | Aufgabe |
|---|---|---|---|
| **Sensorboard** | ESP32-S3-WROOM-1 N16R8 | `firmware/sensorboard/` | Sensoren erfassen, ESP-NOW → Display, Webdashboard |
| **Display** | ESP32-S3-Touch-LCD-7 | `firmware/display/` | LVGL-GUI, Visualisierung, Steuerung |
| **GasBee nRF** | Seeed XIAO nRF52840 | `firmware/gasbee_nrf/` | BLE-Gaswaage (Flaschenwägung), Advertising-Format v1 (Spezifikation: `firmware/sensorboard/README.md`), nRF Connect SDK v3.4.1, siehe dortige README. Die alte ESP32-C3-GasBee (nur GATT, vom Sensorboard nicht mehr unterstützt) liegt seit 2026-12-19 in `archive/firmware-gasbee-esp32c3/` |
| **TankBee nRF** | Seeed XIAO nRF52840 | `firmware/tankbee_nrf/` | Kapazitiver Füllstandssensor Frisch/Grau/Fäkal (TI FDC1004), Advertising-Format v1, läuft auf der Platine, misst einzeln gegen GND mit CAPDAC (Korrektur CAPDAC-Wechsel vom 2026-12-26 noch nicht geflasht), Empfang am Sensorboard gebaut (2026-12-25, Test offen), Platine `hardware/schematics/TankBee/TankBee-nRF/`, Recherche `docs/tankbee/recherche.md` |
| **Nutzen WoMo-Bees** | – | `hardware/schematics/Nutzen/WoMo-Bees/` | GasBee-nRF + TankBee-nRF als gemeinsame JLCPCB-Bestellung (KiKit-Skript `nutzen.py`) |
| **Router** | Teltonika RUTX11 | — | WLAN/LTE/GNSS, OpenWRT |

## Build-System

```bash
source /home/hajo/esp/v5.5.2/esp-idf/export.sh
cd firmware/<sensorboard|display>
idf.py build
```

GasBee nRF (`firmware/gasbee_nrf/`) und TankBee nRF (`firmware/tankbee_nrf/`) nutzen stattdessen das nRF Connect SDK (Zephyr). Build-Befehl siehe jeweilige README.

Übersicht für Obsidian (Hubs, Architektur-Canvas, offene Punkte): `docs/uebersicht/Start.md`.

Build, Flash und Monitor werden vom Nutzer über VS Code Tasks gestartet — Claude erklärt nur, führt keine Flash-Befehle aus.

## Kommunikation zwischen Teilprojekten

- **ESP-NOW** (seit 2026-06, ersetzt RS485): Sensorboard ↔ Display, JSON Topic-basiert, max. 250 Byte pro Frame. Protokoll: `firmware/display/CLAUDE.md`
- **BLE** (NimBLE, passiver Scan): GasBee (bis zu 2, Flasche A/B), TankBee (bis zu 3, Frisch/Grau/Fäkal) und Ruuvi-Tags → Sensorboard per Advertising, kein Connect. HX711 am Kabel hat Vorrang vor GasBee.
- **HTTP/UCI**: Display → RUTX11 Router (WiFi/LTE/GPS)
- **WiFi**: Sensorboard im selben WLAN wie das Display, auf dessen Kanal (NTP, Web-Dashboard); ohne RUTX11 geht auch ein anderer Router/Hotspot (Router-Typ „Kein Router“)

## Geteilte Konfiguration

`firmware/shared/womo_config.h` — ESP-NOW-Kanal/Payload-Limit, Kommando-Timeouts, Topic-Intervalle, WiFi-Credentials.
Änderungen dort wirken sich auf Sensorboard **und** Display aus.

## Hardware

- **Fahrzeug:** Fiat Ducato
- **Stromversorgung:** 12V Bordnetz (Blei-Säure / LiFePO4)
- **Eigenverbrauch:** INA226 misst Strom/Leistung der Sensorboard-/Display-Einheit (I2C 0x40), nicht die Batterien
- **Netzwerk:** Teltonika RUTX11 (OpenWRT), Dachantenne 2×WLAN + 2×LTE + GNSS

## Sprache & Stil

- Kommunikation: **Deutsch**
- Commit-Messages: **Deutsch**
- Kommentare im Code: **Deutsch**
- Keine Emojis außer auf explizite Anfrage

<!-- OPENWIKI:START -->

## OpenWiki

@AGENTS.md

<!-- OPENWIKI:END -->

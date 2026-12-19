---
tags: [uebersicht]
---
# WoMoHome – Start

Einstiegsseite für Obsidian. Die Notizen in `docs/uebersicht/` enthalten fast nur Links: Inhalte bleiben in den READMEs, CLAUDE.md und Memory Banks der Teilprojekte.

## Karten
- [[Architektur.canvas|Architektur (Canvas)]] – Teilprojekte und Verbindungen auf einen Blick
- [[Offene Punkte]] – alle offenen Tests, Backlogs und Probleme live aus den Memory Banks

## Teilprojekte
| Teilprojekt                                                           | Hub               |
| --------------------------------------------------------------------- | ----------------- |
| Display (ESP32-S3-Touch-LCD-7, LVGL, ESP-NOW)                         | [[Display]]       |
| Sensorboard (ESP32-S3, Sensoren, ESP-NOW)                             | [[Sensorboard]]   |
| GasBee (BLE-Gaswaage, nRF52840) in Verbindung mit Waagemodul          | [[GasBee]]        |
| TankBee (BLE-Tankgeber, kapazitiver Füllstand, nRF52840)              | [[TankBee]]       |
| Mechanik (3D-Druck, Gaswaage, Klemmrahmen)                            | [[Mechanik]]      |
| Infrastruktur (Router, gemeinsame Konfiguration, OTA, Website, Tools) | [[Infrastruktur]] |

## Projektweite Dokumente
- [Repo-README](../../README.md)
- [Projekt-CLAUDE.md](../../CLAUDE.md) – Arbeitsweise, Build, Kommunikation
- [[docs/README|Dokumentationsindex]]
- [[docs/handbuch/README|Nutzerhandbuch]]

## Bedienung in Obsidian
- `Strg+O` – Datei per Name öffnen (z. B. „display progress“)
- `Strg+Shift+F` – Volltextsuche; Filter wie `path:memory-bank Hardware-Test offen`
- Graph-Ansicht (`Strg+G`) – Farben nach Teilprojekt; lokaler Graph zeigt Nachbarn der offenen Notiz
- Rechte Seitenleiste „Backlinks“ – wo wird die aktuelle Datei verlinkt
- Diese Seite ist als Lesezeichen hinterlegt

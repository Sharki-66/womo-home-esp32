# Dokumentation – WoMo Home ESP32

Gesamtübersicht mit allen Teilprojekten und Memory Banks (für Obsidian): [uebersicht/Start.md](uebersicht/Start.md)

## Bedienung

| Dokument | Beschreibung |
|----------|-------------|
| [Handbuch](handbuch/README.md) | Bedienung von Display, Einstellungen und Einrichtung, mit Screenshots |

## Hardware

| Dokument | Beschreibung |
|----------|-------------|
| [ESP32-S3-Touch-LCD-7](hardware/esp32-s3-touch-lcd-7.md) | Waveshare Display-Board (800×480, GT911 Touch) |
| [LCD-Spezifikationen](hardware/WAVESHARE_ESP32_S3_LCD_SPECS.md) | Display-Panel, RGB-Interface, Timing |
| [ESP32-S3 Modul-Specs](hardware/WAVESHARE_ESP32_S3_SPECS.md) | ESP32-S3-WROOM-1, Pinout, PSRAM |
| [Verifizierte Specs](hardware/WAVESHARE_ESP32_S3_VERIFIED_SPECS.md) | Aus Demo-Code bestätigte Werte |

## Firmware

| Dokument | Beschreibung |
|----------|-------------|
| [Sensorboard README](../firmware/sensorboard/README.md) | Hardware, Pins, ESP-NOW-Protokoll, BLE-Formate, NVS, Projektstruktur |
| [Display README](../firmware/display/README.md) | Hardware, Funktionen, Externe APIs, Projektstruktur |
| [Firmware-Update (OTA)](../firmware/shared/OTA.md) | Partitionen, Schlüssel, Release-Ablauf |

## Hardware und Mechanik

| Dokument | Beschreibung |
|----------|-------------|
| [3D-Druckteile](../hardware/3D-Druck/README.md) | Display-Halter, Klemmrahmen, BME680-Halter |

## Planung

| Dokument | Beschreibung |
|----------|-------------|

## System

| Komponente | Hardware | Funktion |
|---|---|---|
| **Display** | Waveshare ESP32-S3-Touch-LCD-7 | LVGL-GUI, Touch, ESP-NOW-Empfang, Router-Anbindung |
| **Sensorboard** | Heemol ESP32-S3 N16R8 DevKitC-1 auf eigener Trägerplatine | Sensoren (BME680/BME280, BNO055, HX711, INA226, ADC), BLE-Empfang GasBee/Ruuvi, ESP-NOW-Sender |
| **Router** | Teltonika RUTX11 | WLAN, LTE, GNSS, Hotspot |

Kommunikation: Display ↔ Sensorboard per ESP-NOW (JSON, max. 250 Byte pro Frame).
Router wird vom Display per HTTP/UCI angesprochen.

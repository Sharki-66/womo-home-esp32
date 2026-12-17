# Project Brief – WoMoHome Sensorboard

## Ziel
Das Sensorboard ist das sensorische Herzstück des digitalen Wohnmobil-Cockpits. Es erfasst alle analogen und digitalen Messwerte, steuert das 12V-Bordnetz und leitet Daten per ESP-NOW an das Display weiter. Zusätzlich bietet es ein WiFi-Web-Dashboard für direkten Browserzugriff.

## MCU
**Heemol ESP32-S3-WROOM-1 N16R8 DevKitC-1**
- 16 MB Flash, 8 MB Octal-PSRAM (intern, GPIO35–37 gesperrt!)
- Betrieb: 3,3V, 12V Bordnetz per bistabilem Relais

## Scope

| Aufgabe | Status |
|---|---|
| Sensordaten erfassen (Klima, IMU, Gas, Batterie, Tank, Strom) | ✅ |
| ESP-NOW → Display (JSON Topic-basiert, ersetzt RS485 seit 2026-06) | ✅ |
| Steuerung 12V Bordnetz + Multimedia-Relais | ✅ |
| Web-Dashboard (HTTP, eingebettete Dateien, mDNS) | ✅ |
| GasBee BLE (passiver Scan Advertising v1, GATT nur zur Kalibrierung) | ✅ |
| Deep-Sleep + Touch-Wakeup | ✅ |
| NTP + RTC-Sync (PCF8523) | ✅ |
| INA226 Strom-/Leistungsmessung Eigenverbrauch Sensorboard/Display | ✅ |
| Original-Tanksonden LT 45x (4 Edelstahl-Elektroden) | ✅ Firmware (2026-12-04), Schwellen noch einmessen |
| NVS-Layer für Kalibrierung (HX711/Bat/Tank per Web-UI) | ❌ TODO |

## Hardware-Übersicht

| Komponente | Beschreibung | Bus / Pin |
|---|---|---|
| IMU | BNO055 – Lage, Kompass, Kalibrierung | I2C 0x28 |
| Klima innen | BME680 – Temp, Feuchte, Druck, IAQ (BSEC) | I2C 0x76 |
| Klima außen | BME280 / BME260 – Temp, Feuchte, Druck, Drucktrend | I2C 0x77 |
| Gasfüllstand | HX711 – 2× Wägezelle (Kanal A + B) | DOUT=GPIO47, SCK=GPIO45 |
| GasBee | BLE-Gaswaage (`firmware/gasbee_nrf`, XIAO nRF52840), passiver Scan | BLE |
| Strom/Leistung | INA226 – Vbus 0–36V, ±81,92mV Shunt | I2C 0x40 |
| Batterien | 2× ADC + Spannungsteiler | Kfz=GPIO4, Board=GPIO5 |
| Tanks | 2× Votronic kapazitiv (0–1V) | Frisch=GPIO1, Grau=GPIO2 (ab Rev 0.6 an J9/J10) |
| Tanksonden alt (ab Rev 0.6) | 2× Elektrodensonde über Widerstandsnetz | Frisch=GPIO10 (J2), Grau=GPIO9 (J3) |
| RTC | PCF8523 – Echtzeituhr | I2C 0x68 |
| ESP-NOW | Funk zum Display, MAX3485 entfernt | GPIO8 (ehem. DE) im Deep-Sleep LOW |
| I2C-Bus | 100 kHz, interne Pull-ups | SDA=GPIO16, SCL=GPIO15 |
| RGB-LED | WS2812 onboard | GPIO48 |

## Platinenrevision
Verbaut: Rev 0.6 (`hardware/schematics/Sensorboard`). Hardware-Stand und bekannte Fehler: `hardware/schematics/Sensorboard/memory-bank/`. Die Firmware wählt revisionsabhängige Pins über `SENSOR_BOARD_REV` in `sensor_config.h` (derzeit 12V EIN/AUS).

## Eingebettetes System
Kein RTOS-Shell, keine Konsole. Alle Konfiguration über `sensor_config.h` und NVS. Flashing über VS Code Tasks.

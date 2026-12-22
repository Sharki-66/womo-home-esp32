---
tags:
  - uebersicht
  - gasbee
---
# GasBee

BLE-Gaswaage (Flaschenwägung), sendet per Advertising an das [[Sensorboard]]. HX711 am Kabel des Sensorboards hat Vorrang.

## GasBee nRF (aktuell, Seeed XIAO nRF52840)
- [[firmware/gasbee_nrf/README|Firmware-README]] – Hardware, BLE-Protokoll, Build, Kalibrierung
- [[firmware/gasbee_nrf/CLAUDE|Firmware-CLAUDE.md]]
- Platine Rev 0.1 (KiCad): `hardware/schematics/GasBee/GasBee-nRF/`
- [[hardware/schematics/GasBee/GasBee-nRF/memory-bank/activeContext|Platine activeContext]]
- [[hardware/schematics/GasBee/GasBee-nRF/memory-bank/progress|Platine progress]]
- Bestellung gemeinsam mit [[TankBee]]: [[hardware/schematics/Nutzen/WoMo-Bees/README|Nutzen WoMo-Bees]]

## GasBee (alt, ESP32-C3)
- Archiviert: `archive/firmware-gasbee-esp32c3/` (nur GATT, vom Sensorboard nicht mehr unterstützt)

## Mechanik
- [[hardware/Gaswaage/README|Gaswaage]] – siehe auch [[Mechanik]]

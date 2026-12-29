---
tags: [uebersicht, sensorboard]
---
# Sensorboard

ESP32-S3-WROOM-1 N16R8: Sensoren erfassen, per ESP-NOW ans [[Display]], Web-Dashboard im RUTX11-Netz. Empfängt Ruuvi-Tags sowie GasBee und TankBee (ausgelagert ins private Repo `womo-bees`) per BLE (passiver Scan).

## Dokumentation
- [[firmware/sensorboard/README|README]] – Hardware, Pins, Topics, NVS, Struktur
- [[firmware/sensorboard/CLAUDE|CLAUDE.md]]
- BLE-Advertising-Format v1 der Bees: im README oben spezifiziert

## Memory Bank (Firmware)
- [[firmware/sensorboard/memory-bank/README|README]]
- [[firmware/sensorboard/memory-bank/projectbrief|projectbrief]]
- [[firmware/sensorboard/memory-bank/productContext|productContext]]
- [[firmware/sensorboard/memory-bank/systemPatterns|systemPatterns]]
- [[firmware/sensorboard/memory-bank/techContext|techContext]]
- [[firmware/sensorboard/memory-bank/activeContext|activeContext]] – aktuelle Arbeit
- [[firmware/sensorboard/memory-bank/progress|progress]] – fertig / offen / Probleme

## Hardware (Platine)
- KiCad: `hardware/schematics/Sensorboard/`, Schaltplan als PDF: `hardware/schematics/Sensorboard/Sensorboard.pdf`
- [[hardware/schematics/Sensorboard/memory-bank/activeContext|Platine activeContext]]
- [[hardware/schematics/Sensorboard/memory-bank/progress|Platine progress]]
- Sensoren am Kabel: Gaswaage mit HX711

---
tags: [uebersicht, tankbee]
---
# TankBee

Kapazitiver Füllstandssensor Frischwasser (TI FDC1004) auf Seeed XIAO nRF52840, sendet per BLE an das [[Sensorboard]] (Empfang gebaut 2026-12-25, Test offen).

- [[docs/tankbee/recherche|Recherche]] – Datenblatt, Elektroden, Schaltung, Advertising-Format, Prüfstand
- [[docs/tankbee/kanistertest|Kanistertest]] – Klebeplan, Messwerte und Handtest mit Kupferband
- Firmware: [[firmware/tankbee_nrf/README|TankBee nRF]] (CAPDAC-Messung, Streifen getrennt gerechnet, Korrektur CAPDAC-Wechsel vom 2026-12-26 noch nicht geflasht), [[firmware/tankbee_nrf/drivers/sensor/fdc1004/README|FDC1004-Treiber]]
- Platine Rev 0.1 (KiCad): `hardware/schematics/TankBee/TankBee-nRF/`
- [[hardware/schematics/TankBee/TankBee-nRF/memory-bank/activeContext|Platine activeContext]]
- [[hardware/schematics/TankBee/TankBee-nRF/memory-bank/progress|Platine progress]]
- Bestellung gemeinsam mit [[GasBee]]: [[hardware/schematics/Nutzen/WoMo-Bees/README|Nutzen WoMo-Bees]]

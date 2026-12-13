# Progress – GasBee-nRF Hardware (KiCad)

| Revision | Status | Offen |
|---|---|---|
| Prototyp (2026-10) | XIAO mit HX711 und LiPo läuft mit Firmware `firmware/gasbee_nrf`, Sensorboard empfängt (2026-10-17) | – |
| Rev 0.1 (2026-12-09) | Schaltplan geprüft (ERC 0, Netzliste inhaltlich ok), PCB neu geroutet, DRC mit Schaltplanabgleich 0 Fehler, LCSC-Nummern, J3 auf PicoBlade (Akkustecker), Fertigungsdaten `production/rev_0.1*` (zuletzt Commit e40f806, gepusht) | Bestellung bei JLCPCB; BAT-Pad-Lage am XIAO messen; J1/SW1/J3-Drehung in der JLCPCB-Vorschau prüfen; J3-Polarität (PicoBlade) beim ersten Einstecken messen; nach Lieferung Inbetriebnahme |

## Bekannte Probleme / Hinweise
- SW1 auf AUS trennt den Akku auch vom Ladechip des XIAO (Laden nur eingeschaltet).
- Wägezelle hängt hinter R3 (10 Ω) an AVDD → kleiner Steigungsfehler, durch Kalibrierung ausgeglichen.
- Polarität der Wägezellen-Signale (J1 Pin 3/4) aus Schaltplan nicht prüfbar – Vorzeichen ggf. in Software.

## Bestellung über Nutzen (2026-12-13)
- Bestellt wird nicht einzeln, sondern über den gemeinsamen Nutzen `hardware/schematics/Nutzen/WoMo-Bees/` (GasBee + TankBee, KiKit, Fertigungsdaten `production/rev_0.1*`). Nach Änderungen an dieser Platine den Nutzen mit `nutzen.py` neu erzeugen (Anleitung in der dortigen README).

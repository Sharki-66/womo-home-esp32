# Active Context – TankBee-nRF Hardware (KiCad)

Stand: 2026-12-13

## Rev 0.1 – Schaltplan fertig, Platine offen

Kapazitiver Füllstandssensor für den Frischwassertank. Grundlage: Kopie der GasBee-nRF-Platine Rev 0.1 (Commit 9f256d8), HX711-Teil entfernt, FDC1004-Teil neu. Recherche, Entscheidungen und Soll-Netzliste: `docs/tankbee/recherche.md` (Abschnitte d und h).

### Schaltung
- XIAO nRF52840 auf Stiftleisten, Akku J3 (PicoBlade) → SW1 → BAT-Lötaugen J2 wie GasBee (unverändert übernommen).
- U2 FDC1004DGSR (C2865994, Footprint `Package_SO:TSSOP-10_3x3mm_P0.5mm` = TI DGS laut Footprint-Beschreibung MPDS035): I2C_SDA an XIAO D4 (linke Leiste Pin 5), I2C_SCL an D5 (Pin 6), CIN4 offen.
- U3 TPS22919DCKR (C2149796): IN +3.3V, ON = FDC_EN an D2 (Pin 3), OUT = FDC_VDD, QOD über JP2 an FDC_VDD, NC offen.
- JP1 (Lötbrücke offen) +3.3V ↔ FDC_VDD, JP2 (Lötbrücke geschlossen) FDC_QOD ↔ FDC_VDD. Beide nicht in Stückliste/Bestückungsdatei.
- R6/R7 4k7 (C23162) Pull-ups nach FDC_VDD; C10 1 µF (C15849) an +3.3V, C11 100 nF (C14663) und C12 1 µF (C15849) an FDC_VDD.
- D1–D5 TPD1E05U06DPYR (C436349) an SHLD1, CIN1, CIN2, CIN3, SHLD2.
- J4 JST XH 6-pol. liegend (C157919): 1 SHLD1, 2 CIN1 (LEVEL unten), 3 CIN2 (RL), 4 CIN3 (LEVEL oben), 5 SHLD2, 6 GND.
- Entfernt gegenüber GasBee: U1, Q1, R1–R5, C1–C7, J1 (alle C1–C7 gehörten zum HX711).

### Prüfung (2026-12-13)
- ERC (kicad-cli 10.0.8, alle Schweregrade): 0 Verstöße.
- Netzliste per Skript Pin für Pin gegen Abschnitt d/h geprüft: 67 Pins, 0 Abweichungen.
- LCSC-Nummern aus der Recherche übernommen, Bestand/Basic-Status beim Hochladen zu JLCPCB prüfen.

### Nächster Schritt: Platine
- `TankBee-nRF.kicad_pcb` ist noch die **unveränderte GasBee-Kopie** (HX711-Footprints, Fertigungsdaten fehlen bewusst). Übernommen wegen Umriss, XIAO-Leisten, J2-Footprint und Antennen-Sperrfläche.
- Vorgehen: „Platine aus Schaltplan aktualisieren“ (F8), HX711-Footprints löschen, neue platzieren. Falls F8 ausgegraut ist wie bei GasBee: Abgleich per pcbnew-Skript, danach DRC mit Schaltplanabgleich.
- Layout-Regeln aus Recherche Abschnitt d: U2 nahe J4, J4 an die Platinenkante zum Tank, CIN-Leitungen kurz zwischen SHLD1-Leitungen, unter CIN eine SHLD1-Fläche statt GND, GND-Fläche unter den I²C-Pins Pflicht, Antennen-Sperrfläche beibehalten.

## Arbeitsweise / Stolpersteine
- Schaltplan wurde per Skript erzeugt (Stichleitung + Netzlabel bzw. Power-Symbol an jedem Pin), weil der Symbolindex des KiCad-MCP `Sensor_Proximity` und `Power_Protection` nicht kannte. Netzlabels statt durchgezogener Leitungen sind gewollt.
- Der MCP-ERC lehnt Pfade außerhalb des geöffneten Projekts ab → `kicad-cli sch erc --severity-all` direkt verwenden.
- Bei Änderungen in KiCad danach Netzliste erneut gegen Abschnitt d prüfen (ERC 0 reicht nicht).
- Übrige Stolpersteine (Freerouting und Sperrflächen, F8 übernimmt LCSC/DNP nicht, fp-lib-table nur beim Öffnen über .kicad_pro): siehe `hardware/schematics/GasBee/GasBee-nRF/memory-bank/activeContext.md`.

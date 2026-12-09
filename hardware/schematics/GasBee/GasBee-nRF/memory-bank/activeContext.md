# Active Context – GasBee-nRF Hardware (KiCad)

Stand: 2026-12-09

## Rev 0.1 – Fertigungsdaten für JLCPCB erstellt (Commit 2e7af7b)

Platine: XIAO nRF52840 auf Stiftleiste aufgelötet, HX711 (U1) mit PNP-Regler Q1 (AVDD 2,75 V über R4 12k / R5 10k), Wägezelle an J1 (JST XH 4-pol.), LiPo an J3 (JST GH 2-pol.) über SW1 an die BAT-Pads des XIAO (J2).
Firmware-Pins: DOUT → D2 (linke Leiste Pin 3), PD_SCK → D3 (Pin 4), siehe `firmware/gasbee_nrf/app.overlay`.

### Änderungen 2026-12-09
- Netz `VCC` in `+3.3V` umbenannt (Nutzer), Buchsenleisten-Footprints aus Bibliothek aktualisiert.
- XIAO-Reihenabstand korrigiert: rechte Leiste 130,24/79,76 → 15,24 mm (Seeed-Maß; vorher 15,0, dann 15,5 – mit 0,5-mm-Raster nicht erreichbar, nur per „Exakt verschieben“/Koordinaten).
- J2 = eigener Footprint `GasBee-nRF:XIAO_BAT_Wire_P1.905` (Projektbibliothek `GasBee-nRF.pretty`, `fp-lib-table`): 2 Lötaugen 1,2/0,6 mm im Raster 1,905 mm, Pad 1 BAT+ 118,0/87,0, Pad 2 BAT− 118,0/85,1 – direkt unter den BAT-Pads, neben Pin 3/4 der linken Leiste. Drähte von den BAT-Pads werden vor dem Auflöten des XIAO eingefädelt.
- Neu geroutet (Nutzer, Freerouting). GND-Flächen F.Cu/B.Cu und Antennen-Sperrfläche (y 92,5–97,5, ganze Breite, nur Kupferfüllung verboten) danach wieder angelegt wie in f109090. Zwei GND-Vias binden B.Cu-Inseln an (125,05/84,00 Ø0,6 und 128,92/87,01 Ø0,5).
- Stückliste: J2 und XIAO-Leisten DNP + nicht in Stückliste. LCSC-Nummern im Feld „LCSC Part #“ (überwiegend Basic): C14663, C19702, C22775, C22859, C22790, C25804, C2143 (Q1), C43656 (U1), C221660 (SW1), C157925 (J1, THT, von JLCPCB bestückt), C189893 (J3).
- Fertigungsdaten `production/rev_0.1*` (Fabrication Toolkit, Drehkorrektur U1/Q1/J3 automatisch).

### Offen vor/bei Bestellung
- BAT-Pad-Lage am echten XIAO nachmessen (nur aus Seeed-Footprint abgeleitet: VBAT ≈ 118,15/87,07, GND ≈ 118,15/85,16).
- JLCPCB-Vorschau: Drehung J1 und SW1 (keine Plugin-Korrektur), THT-Bestückung für J1 anwählen.
- Polarität J3 gegen den LiPo prüfen (Pin 1 = +BATT).
- Basic-Status R4 (C22790) und Q1 (C2143) sowie Bestand SW1 beim Hochladen prüfen.
- Kosmetisch: Bestückungsdruck J1 am Platinenrand (2 DRC-Warnungen).

## Arbeitsweise / Stolpersteine
- Freerouting: Sperrflächen werden im DSN zur vollen Sperre → Antennen-Sperrfläche vor dem Routen löschen, danach wieder anlegen.
- F8 (Platine aus Schaltplan) hat neue Symbolfelder (LCSC) und DNP nicht übernommen → DRC mit Schaltplanabgleich vor dem Erzeugen der Fertigungsdaten laufen lassen; Abgleich notfalls per pcbnew-Skript.
- Neue Projekt-`fp-lib-table` liest KiCad nur beim Öffnen über die `.kicad_pro`.
- Schaltplan lässt sich in KiCad 10 nicht per IPC neu laden → nach externen Änderungen „Datei → Zurücksetzen“.

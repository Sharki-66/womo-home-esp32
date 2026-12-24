# Active Context – GasBee-nRF Hardware (KiCad)

Stand: 2026-12-24

## Inbetriebnahme Rev 0.1 (2026-12-24)

Erste Platine ist kalibriert und läuft mit dem Normalbetrieb-Image. HX711, Wägezelle an J1, Akku an J3 und Laden funktionieren (Messwerte: `firmware/gasbee_nrf/README.md`, Abschnitt Status). Rohwert steigt mit dem Gewicht, die Polarität an J1 passt also bei der verwendeten Waage.

Noch offen: AVDD (Soll 2,75 V) und Ruhestrom messen.

## Rev 0.1 – bestellt am 2026-12-13 (Nutzen WoMo-Bees), geliefert

Bestellt zusammen mit der TankBee über den Nutzen `hardware/schematics/Nutzen/WoMo-Bees/` (dort heißen die Bauteile +100, z. B. U101). Seit 2026-12-13 tragen J1 (XH) und J3 (PicoBlade) das Feld `FT Rotation Offset = 180` (JLCPCB-Vorschau zeigte sie verdreht). SW1 wurde nur in der JLCPCB-Vorschau verschoben, der Versatz steht nicht in den Dateien. JLCPCB hat für U1 (HX711) C6705483 statt C43656 angezeigt (laut LCSC beides HX711 Avia, SOP-16).

Platine: XIAO nRF52840 auf Stiftleiste aufgelötet, HX711 (U1) mit PNP-Regler Q1 (AVDD 2,75 V über R4 12k / R5 10k), Wägezelle an J1 (JST XH 4-pol.), LiPo an J3 (Molex PicoBlade 53261-0271, 2-pol.) über SW1 an die BAT-Pads des XIAO (J2).
Firmware-Pins: DOUT → D2 (linke Leiste Pin 3), PD_SCK → D3 (Pin 4), siehe `firmware/gasbee_nrf/app.overlay`.

### Änderungen 2026-12-09
- Netz `VCC` in `+3.3V` umbenannt (Nutzer), Buchsenleisten-Footprints aus Bibliothek aktualisiert.
- XIAO-Reihenabstand korrigiert: rechte Leiste 130,24/79,76 → 15,24 mm (Seeed-Maß; vorher 15,0, dann 15,5 – mit 0,5-mm-Raster nicht erreichbar, nur per „Exakt verschieben“/Koordinaten).
- J2 = eigener Footprint `GasBee-nRF:XIAO_BAT_Wire_P1.905` (Projektbibliothek `GasBee-nRF.pretty`, `fp-lib-table`): 2 Lötaugen 1,2/0,6 mm im Raster 1,905 mm, Pad 1 BAT+ 118,0/87,0, Pad 2 BAT− 118,0/85,1 – direkt unter den BAT-Pads, neben Pin 3/4 der linken Leiste. Drähte von den BAT-Pads werden vor dem Auflöten des XIAO eingefädelt.
- Neu geroutet (Nutzer, Freerouting). GND-Flächen F.Cu/B.Cu und Antennen-Sperrfläche (y 92,5–97,5, ganze Breite, nur Kupferfüllung verboten) danach wieder angelegt wie in f109090. Zwei GND-Vias binden B.Cu-Inseln an (125,05/84,00 Ø0,6 und 128,92/87,01 Ø0,5).
- Stückliste: J2 und XIAO-Leisten DNP + nicht in Stückliste. LCSC-Nummern im Feld „LCSC Part #“ (überwiegend Basic): C14663, C19702, C22775, C22859, C22790, C25804, C2143 (Q1), C43656 (U1), C221660 (SW1), C157925 (J1, THT, von JLCPCB bestückt), C177225 (J3).
- J3 von JST GH auf Molex PicoBlade 53261-0271 (C177225) getauscht: Akku (803040, 1000 mAh, mit Schutzschaltung) hat „Micro PH 1.25“-Stecker = PicoBlade-kompatibel, keine Rastnase. Pinbelegung laut Nutzer wie vorher (Pin 1 +BATT, Pin 2 GND); Molex-Zeichnung war nicht abrufbar. +BATT-Via an J3 nach 125,2/102,25 verlegt (lag auf Pad 2 GND).
- Fertigungsdaten `production/rev_0.1*` (Fabrication Toolkit, Drehkorrektur U1/Q1 automatisch, J3 nicht). **Veraltet:** bestellt wurde über den Nutzen, dessen Fertigungsdaten enthalten die Stecker-Drehkorrektur.

### Offen nach Lieferung (Inbetriebnahme)
- BAT-Pad-Lage am echten XIAO nachmessen (nur aus Seeed-Footprint abgeleitet: VBAT ≈ 118,15/87,07, GND ≈ 118,15/85,16).
- SW1-Versatz für Nachbestellungen bestimmen und als `FT Position Offset` eintragen.
- Polarität J3: Der erste Akku passt (2026-12-24, lädt). Bei jedem weiteren Akku vor dem Einschalten messen (Pin 1 = +BATT, der Kontakt näher an J1). Falls verpolt: Crimpkontakte im Akkustecker tauschen. JLCPCB-Vorschau: Drehung J3 (keine Plugin-Korrektur für PicoBlade).
- Kosmetisch: Bestückungsdruck J1 am Platinenrand (2 DRC-Warnungen).

## Arbeitsweise / Stolpersteine
- Freerouting: Sperrflächen werden im DSN zur vollen Sperre → Antennen-Sperrfläche vor dem Routen löschen, danach wieder anlegen.
- F8 (Platine aus Schaltplan) hat neue Symbolfelder (LCSC) und DNP nicht übernommen → DRC mit Schaltplanabgleich vor dem Erzeugen der Fertigungsdaten laufen lassen; Abgleich notfalls per pcbnew-Skript.
- Neue Projekt-`fp-lib-table` liest KiCad nur beim Öffnen über die `.kicad_pro`.
- „Platine aus Schaltplan aktualisieren“ war beim Nutzer ausgegraut → Footprint-/Feldabgleich per pcbnew-Skript, danach DRC mit Schaltplanabgleich.
- Schaltplan lässt sich in KiCad 10 nicht per IPC neu laden → nach externen Änderungen „Datei → Zurücksetzen“.

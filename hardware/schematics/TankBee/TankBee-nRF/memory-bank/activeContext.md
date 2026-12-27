# Active Context – TankBee-nRF Hardware (KiCad)

Stand: 2026-12-27

Platinen geliefert. Die Firmware (`firmware/tankbee_nrf/`) läuft im Testmodus auf der ersten Platine: Lastschalter, I²C und FDC1004 ok. Kupferband-Test am 10-l-Kanister: Füllkurve und Handtest gemessen (`docs/tankbee/kanistertest.md`), die unterschiedliche Empfindlichkeit der beiden LEVEL-Streifen gleicht die Firmware seit 2026-12-26 aus (getrennte Rechnung). Messverfahren seit 2026-12-25: einzeln gegen GND mit CAPDAC. Gegenelektrode an J3 Pin 6 (GND), SHLD1 an Pin 1, Pin 5 (SHLD2) frei. Die Platine passt dafür unverändert. Firmware mit korrigiertem CAPDAC-Wechsel ist geflasht, Kupferband-Aufbau 2 geklebt. **Kalibrierung zurückgestellt**, das System ist ins Wohnmobil umgezogen. Nächste Schritte: Kalibrierung fortsetzen (`docs/tankbee/kanistertest.md`), Akkuweg am XIAO reparieren (`firmware/tankbee_nrf/README.md`, „Bekannter Defekt“), Muster am echten Tank.

Idee für später (nicht entschieden): Elektroden als kürzbare Leiterplatte statt Kupferband, siehe `docs/tankbee/recherche.md` Abschnitt i. Erst nach dem Kupferband-Test.

## Rev 0.1 – bestellt am 2026-12-13 (Nutzen WoMo-Bees), geliefert

Bestellt zusammen mit der GasBee über den Nutzen `hardware/schematics/Nutzen/WoMo-Bees/` (dort heißen die Bauteile +200, z. B. U202). J2 (PicoBlade) und J3 (XH) tragen `FT Rotation Offset = 180`. SW1 wurde nur in der JLCPCB-Vorschau verschoben, der Versatz steht nicht in den Dateien.

Kapazitiver Füllstandssensor für den Frischwassertank. Grundlage: Kopie der GasBee-nRF-Platine Rev 0.1 (Commit 9f256d8), HX711-Teil entfernt, FDC1004-Teil neu. Recherche, Entscheidungen und Soll-Netzliste: `docs/tankbee/recherche.md` (Abschnitte d und h).

### Schaltung (Namen nach Umnummerierung durch den Nutzer, 2026-12-13)
- XIAO nRF52840 auf Stiftleisten, Akku J2 (PicoBlade) → SW1 → BAT-Lötaugen J1 (DNP), Funktion wie GasBee.
- U1 TPS22919DCKR (C2149796): IN +3.3V, ON = XIAO D2 (linke Leiste Pin 3), OUT = FDC_VDD, QOD über JP1 an FDC_VDD, NC offen.
- U2 FDC1004DGSR (C2865994, `Package_SO:TSSOP-10_3x3mm_P0.5mm` = TI DGS laut Footprint-Beschreibung MPDS035): SDA an D4 (Pin 5), SCL an D5 (Pin 6), CIN4 offen.
- **JP1** (Lötbrücke, geschlossen) = QOD ↔ FDC_VDD. **JP2** (Lötbrücke, offen) = Bypass +3.3V ↔ FDC_VDD. Notbetrieb ohne U1: JP1 auftrennen, dann JP2 zulöten. Beide nicht in Stückliste/Bestückungsdatei.
- R1 (SDA) / R2 (SCL) 4k7 (C23162) nach FDC_VDD; C2 1 µF (C15849) an +3.3V; C1 100 nF (C14663) und C3 1 µF (C15849) an FDC_VDD.
- J3 JST XH 6-pol. (C157919): 1 SHLD1, 2 CIN1 (LEVEL unten), 3 CIN2 (RL), 4 CIN3 (LEVEL oben), 5 SHLD2, 6 GND.
- D1–D5 TPD1E05U06DPYR (C436349, ESD): D1 SHLD1, D2 SHLD2, D3 CIN1, D4 CIN2, D5 CIN3.

### Prüfung (2026-12-13, Fassung des Nutzers)
- ERC (kicad-cli 10.0.8, alle Schweregrade): 0 Verstöße.
- Netzliste Pin für Pin gegen `docs/tankbee/recherche.md` Abschnitt d geprüft: 67 Pins, 0 Abweichungen.
- Akkunetz J2–SW1 heißt im Schaltplan namenlos `Net-(J2-Pin_1)` (+BATT-Label/Symbol entfernt), elektrisch ohne Bedeutung.
- LCSC-Nummern aus der Recherche übernommen, Bestand/Basic-Status beim Hochladen zu JLCPCB prüfen.

### Platine (Stand 2026-12-13)
- Platzierung und Routing vom Nutzer: U2 um 90° gedreht unter dem XIAO-Ende (Pins 1–4 unten in J3-Reihenfolge), D1–D5 in einer Reihe direkt vor J3, JP1/JP2 auf der Rückseite unter C3/R1 (jederzeit erreichbar), C1 (100 nF) nahe U2. J2, SW1, J3 liegen fest (wie GasBee).
- Elektrodenleitungen ca. 21–27 mm, überwiegend gerade auf B.Cu zu J3.
- Flächen per Skript (Claude): GND F.Cu/B.Cu über den ganzen Umriss (Abstand 0,3 mm, Wärmefallen 0,5/0,5, Inseln < 10 mm² entfernt), Antennen-Sperrfläche y 92,5–97,5 beide Lagen wie GasBee (nur Kupferfüllung verboten, Lage nicht gemessen), Sperrfläche „CIN Abstand“ beide Lagen: CIN1–3-Leitungen und -Pads + 1 mm (keine GND-Fläche an/unter den CIN-Leitungen, Recherche Abschnitt d). 16 GND-Vias 0,6/0,3 mm im Raster ca. 4 mm. Die Fläche unten links (neben SW1) hängt über eine kurze GND-Bahn F.Cu 121,35/103,34 → 120,0/103,34 am GND von D4.
- DRC mit Schaltplanabgleich: 0 Fehler, 0 offene Verbindungen, 2 Warnungen Bestückungsdruck J3 über Platinenkante (wie GasBee J1).
- Nicht umgesetzt: SHLD1-Fläche statt GND unter den CIN-Leitungen (nur Abstand).
- Offen nach Lieferung: J2-Polarität (PicoBlade) messen, bevor der XIAO dran ist; JP1 (geschlossen) / JP2 (offen) kontrollieren; Ruhestrom messen; SW1-Versatz für Nachbestellungen bestimmen.

## Arbeitsweise / Stolpersteine
- Ein erster, per Skript erzeugter Schaltplan (Stichleitung + Label an jedem Pin) war unlesbar; der Nutzer hat ihn in KiCad neu gezeichnet und umnummeriert. Diese Fassung ist maßgeblich. Der Symbolindex des KiCad-MCP kennt `Sensor_Proximity` und `Power_Protection` nicht.
- Der MCP-ERC lehnt Pfade außerhalb des geöffneten Projekts ab → `kicad-cli sch erc --severity-all` direkt verwenden.
- Bei Änderungen in KiCad danach Netzliste erneut gegen Abschnitt d prüfen (ERC 0 reicht nicht).
- Zonen per pcbnew-Skript: Umriss Punkt für Punkt in `zone.Outline()` kopieren, nicht `SetOutline(poly)` mit temporären Python-Objekten (Umrisse wurden dabei vertauscht).
- Netznamen der Elektroden in pcbnew: `Net-(D3-I{slash}O)` usw. (Schaltplan ohne Labels CIN1–3/SHLD1–2).
- Übrige Stolpersteine (Freerouting und Sperrflächen, F8 übernimmt LCSC/DNP nicht, fp-lib-table nur beim Öffnen über .kicad_pro): siehe `hardware/schematics/GasBee/GasBee-nRF/memory-bank/activeContext.md`.

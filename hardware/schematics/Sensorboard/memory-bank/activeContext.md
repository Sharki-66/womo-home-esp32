# Active Context – Sensorboard Hardware (KiCad)

Stand: 2026-12-01

## Verbaut: Rev 0.6 – INA226-Sense kurzgeschlossen

**Fehler:** Beim Verschieben im Schaltplan haben sich die Sense-Leitungen des Shunts R26 (10 mΩ, WSK2512, 4-Pol) gekreuzt und wurden zu einem Netz verbunden: R26 Pad 2, R26 Pad 3, U6 Pin 9 (Vin-) und Pin 10 (Vin+) liegen auf `Net-(U6-Vin+)`. Der INA226 sieht 0 V Differenz → Anzeige unbrauchbar (gemessen 3,28 A statt 0,26 A laut Netzteil). ERC/DRC meldeten nichts.

PCB Rev 0.6 (alles F.Cu, 0,2 mm):
```
R26 Pad 2 (101.73/83.07) → (101.73/84.10) → diagonal → (104.27/86.64) → R26 Pad 3 (104.27/89.93)
R26 Pad 3 → (113.13/89.93) → U6 Pin 10 Vin+ (114.2/91.0) → U6 Pin 9 Vin- (114.2/91.5)
```
Stromrichtung: J5.6 /WB → R26 Pad 4 → Pad 1 → J4 (Brücke) → +12V. Vin+ = Pad 3 (WB-Seite), Vin- = Pad 2 (J4-Seite). Der Shunt misst nur, was über J5.6 hereinkommt.

**Umbau der verbauten Platine (Nutzer, in Arbeit):**
1. Diagonale Bahn zwischen R26 Pad 2 und Pad 3 auftrennen (freie Fläche, einfach).
2. Brücke U6 Pin 9 ↔ Pin 10 (0,5 mm Raster, direkt zwischen den Pads – schwierig). Alternative statt Schneiden: Pin 9 mit feiner Spitze + Nadel vom Pad anheben, dann sitzt der Kurzschluss nur noch auf dem Pad.
3. Pin 9 (Vin-) per Fädeldraht an R26 Pad 2.
4. Prüfen: Spannung über R26 ≈ 2,6 mV pro 260 mA, Firmware-Anzeige `elec.i_a` gegen Netzteil.

## Rev 0.6a (in Arbeit)
- Schaltplan korrigiert (Nutzer, 2026-12-01): R26.3 → Vin+ (U6.10), R26.2 → Vin- (U6.9), Netzliste geprüft.
- PCB aktualisiert, Vin+/Vin- neu geroutet (Nutzer, 2026-12-04).
- GND-Flächen U6/R26 (2026-12-04): F.Cu-Sperrfläche „Kelvin INA226“ (nur Kupferfüllung verboten) um R26, Messpaar und U6; GND an U6 Pin 1/2/7 nur über Bahnen + Via 111.96/91.55. Strompfad F.Cu R26.1→J4 und R26.4→Via auf 0,5 mm, /WB-Via 0,8/0,4. /WB auf B.Cu bleibt 0,2 mm (nur ~0,24 mm Abstand zu „/12V - Kontrolle“ und J5.1, Verbreitern nur mit Neurouting). Zonen neu gefüllt, PCB-Titelblock 0.6a. DRC: nur die 6 bekannten Meldungen (2 ausgeschlossene Wärmefallen J7/J3, 2 Lib, 2 Silk).
- Beschriftung Tankstecker (2026-12-04): J2 Wert „Frischwasser LT45x“, J3 „Grauwasser LT45x“ (Schaltplan + PCB, vorher Wassertank/Abwassertank); auf F.SilkS zweizeilig über den Steckern als gr_text (y 92,3, 1 mm). ERC 0 Fehler, Parität ok.
- J5 Licht/Pumpe (2026-12-05): Netznamen getauscht, jetzt J5.8/Q10 = `/Pumpe`, J5.9/Q9 = `/Licht` (Datenblatt LT 45x). Kupfer unverändert, Firmware-Zuordnung (GPIO17 Pumpe, GPIO18 Licht) unverändert, nur Kommentare/README angepasst.
- Titelblock Schaltplan 0.6a (2026-12-05).
- ERC „four_way_junction“ auf warning: 13 Vierfach-Verbindungspunkte zu sichten (mm): 106.68/217.17, 110.49/104.14, 124.46/217.17, 129.54/88.90, 147.32/66.04, 161.29/254.00, 167.64/88.90, 229.87/132.08, 232.41/190.50, 242.57/254.00, 283.21/168.91, 285.75/95.25, 285.75/165.10. Netzlisten-Check 2026-12-04 ohne Befund.
- Offen: Vierfach-Punkte sichten, Fertigungsdaten `production/SensorBoard_Rev_0.6a.zip`, Skript `tools/netcheck.py`.

## Prüfregeln (Lehre aus Rev 0.6)
- ERC-Prüfung „Four connection points are joined together“ war im Projekt deaktiviert – hätte den Fehler gemeldet. Ab 2026-12-05 auf warning (`four_way_junction` in `Sensorboard.kicad_pro`).
- Vor Fertigungsdaten Netzliste inhaltlich prüfen: Bauteile mit mehreren Pins auf demselben Netz auflisten und jeden Treffer begründen. Idee: Skript `tools/netcheck.py` mit Ausnahmeliste (noch nicht umgesetzt).
- Netzcheck Rev 0.6a (2026-12-01): kein weiterer Kurzschluss. Bekannte, gewollte Treffer: U1 BNO055 VDD+VDDIO, GND/PS0/PS1/COM2/COM3; U1 nRESET + nBOOT_LOAD_PIN gemeinsam über R1 hochgezogen (wie Rev 0.5, ESP kann BNO055 nicht resetten); U4 GND; U6 A0/A1/GND (Adresse 0x40). Kein Netz mit nur einem Pin.

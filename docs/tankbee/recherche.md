# TankBee – Recherche Füllstandssensor Frischwasser (FDC1004)

Stand: 2026-12-10. Vorarbeit, noch keine Hardware und keine Messung. **Die Entscheidungen des Nutzers vom 2026-12-10 stehen in [Abschnitt h](#h-entscheidungen-2026-12-10) und gehen den Empfehlungen in a–g vor.** **Seit 2026-12-25 gilt für das Messverfahren: einzeln gegen GND mit CAPDAC statt Out-of-Phase** ([Kanistertest](kanistertest.md)). Alle Zahlen stammen aus den unter [Quellen](#quellen) genannten Dokumenten (Kurzzeichen in eckigen Klammern, z. B. [DS]) oder sind als **Rechnung** gekennzeichnet. Unbekannte Werte sind als **TODO** markiert, mit dem Weg, wie man sie ermittelt (meist [Prüfstand](#f-prüfstand-plan)).

**Stand 2026-12-13:** Schaltplan und Platine Rev 0.1 fertig (`hardware/schematics/TankBee/TankBee-nRF/`), zusammen mit der GasBee über den Nutzen `hardware/schematics/Nutzen/WoMo-Bees/` bei JLCPCB bestellt.

**Ziel:** Funk-Füllstandssensor für den Frischwassertank (Kunststoff, Wand 3–5 mm, ca. 60 cm hoch, hinten rechts, von außen gut erreichbar). Grundplatine wie GasBee-nRF (XIAO nRF52840 auf Stiftleiste, LiPo an J3 Molex PicoBlade, SW1, BAT-Lötaugen J2, Antennen-Sperrfläche), statt HX711 ein TI FDC1004 mit Kupferband-Elektroden außen an der Tankwand. Firmware wie GasBee: Akku, Advertising-Burst, eigenes Tank-Format, Empfang am Sensorboard per passivem Scan.

## Kurzfassung und Empfehlungen

1. **FDC1004 passt**, mit einer Einschränkung beim Messbereich: ±15 pF pro Messung, bei Single-Ended zusätzlich ein Offset von bis zu 96,875 pF per CAPDAC [DS]. In der störfesten **Out-of-Phase-Technik (OoP)** misst der Chip differenziell, dort wirkt der CAPDAC nicht und die Differenz muss unter 15 pF bleiben [DS 6.4.2]. TI misst in TIDA-00317 an einem 2-mm-Behälter **507 fF pro cm** Wasserhöhe [TIDA]. Linear auf 60 cm hochgerechnet wären das ca. 30 pF (**Rechnung**, andere Wand und Elektrode). Die Füllstandselektrode muss deshalb so ausgelegt werden, dass ihr Hub unter 15 pF bleibt, oder in zwei Abschnitte geteilt werden. **TODO Prüfstand.**
2. **Elektroden nach TI (SNOA925/TIDA-00317):** LEVEL über die volle Höhe (CIN1), Referenz Flüssigkeit RL unten (CIN2), Referenz Umgebung RE oben über dem Maximalpegel (CIN3), CIN4 ohne Elektrode. Daneben und dahinter Schirmstreifen (SHLD1/SHLD2). Formel: Level = h_RL × (C_Level − C_Level(0)) / (C_RL − C_RE), danach linear korrigieren (Gain/Offset).
3. **Versorgung schalten:** Lastschalter **TPS22919DCKR** (LCSC C2149796, Extended, 20 105 Stück am 2026-12-10), Enable an **D2 (P0.28)**, Pull-ups 4,7 kΩ hinter dem Schalter. Ohne Schalter würde der Standby des FDC1004 (29 µA typ., 70 µA max. [DS]) den gemessenen GasBee-Ruhestrom von 6,7 µA um das 5- bis 11-Fache erhöhen (**Rechnung**).
4. **FDC1004 dicht an die Elektroden:** Die Platine sitzt direkt am Tank, die Elektroden hängen mit wenigen cm Leitung dran. Ein langes Kabel belastet den Schirmtreiber (max. 400 pF [DS]) und fängt Störungen ein [BASICS 5.3].
5. **Treiber:** liegt als Zephyr-Modul unter `firmware/tankbee_nrf/drivers/sensor/fdc1004/`. Er ist mit NCS v3.4.1 für `xiao_ble` gebaut, auf Hardware ist er **ungetestet**.
6. **Funk:** Format „TankBee v1“ wie GasBee (Company-ID 0xFFFF, Burst 10 × 1 s alle 5 min), 14 Byte Nutzdaten mit Füllstand in Promille und den Rohkapazitäten, siehe [Abschnitt e](#e-tank-advertising-format-v1-entwurf).

Hinweis zu den Dokumentnummern: Die Application Note „Capacitive Sensing: Out-of-Phase Liquid Level Technique“ ist **SNOA925**. SNOA927 ist „FDC1004: Basics of Capacitive Sensing and Applications“. Beide sind hier ausgewertet.

---

## a) FDC1004 – Daten aus Datenblatt und TI-Dokumenten

Alle Angaben aus [DS] (SNOSCY5C, Rev. C, Oktober 2024), sofern nicht anders angegeben.

### Eckdaten

| Größe | Wert | Stelle |
|---|---|---|
| I²C-Adresse (7 Bit) | **0x50** (b101 0000), fest, keine Adresspins | 6.5.1 |
| I²C-Takt | 10–400 kHz | 5.7 |
| VDD | 3,0–3,6 V (nom. 3,3 V) | 5.3, 7.5 |
| SDA/SCL max. | −0,3 … 6 V (alle anderen Pins: VDD + 0,3 V) | 5.1 |
| Stromaufnahme | Messen 750 µA typ. / 950 µA max., Standby 29 µA typ. / 70 µA max. | 5.5 |
| Abschaltmodus | keiner. Nach dem Einschalten ist der Chip im Standby, bis eine Messung ausgelöst wird | 7.4 |
| Eingangsbereich | ±15 pF pro Messung | 5.5 |
| Offset (CAPDAC) | 5 Bit, 3,125 pF pro Stufe, 0 … 96,875 pF (FRCAPDAC 96,9 pF), „bis 100 pF“ | 5.5, Tab. 6-4 |
| Auflösung | 16 Bit effektiv bei 100 S/s, Rauschen 33,2 aF/√Hz | 5.5 |
| Absoluter Fehler | ±6 fF nach Offset-Kalibrierung | 5.5 |
| Drift | Offset 46 fF (−40…125 °C), CAPDAC-Offset 30 fF, Gain −37,5 ppm/°C, Gain-Fehler 0,2 % | 5.5 |
| PSRR | 13,6 fF/V (Single-Ended) | 5.5 |
| Anregung | 25 kHz, 2,4 Vpp, im Mittel 1,2 V DC über der Kapazität | 5.5 |
| Schirmtreiber | je SHLD max. 400 pF Last bei 25 kHz | 5.5 |
| Messraten | 100, 200, 400 S/s | Tab. 6-5 |
| ESD | HBM ±1000 V, CDM ±250 V | 5.2 |
| Gehäuse | VSSOP-10 (DGS, 3 × 4,9 mm inkl. Pins) oder WSON-10 (DSC, 3 × 3 mm) | 1, 10 |

**Gehäuse/Footprint:** FDC1004**DGS**R ist VSSOP-10 (DGS). LCSC führt C2865994 als „MSOP-10“. Im Schaltplan verwendet: `Package_SO:TSSOP-10_3x3mm_P0.5mm` (Standard-Footprint des KiCad-Symbols, verweist in seiner Beschreibung auf die TI-Gehäusezeichnung MPDS035 = DGS). Abgleich der Padmaße mit Datenblatt Kapitel 10 beim Platinenlayout.

### Pins und Beschaltung

Pinbelegung VSSOP: 1 SHLD1, 2 CIN1, 3 CIN2, 4 CIN3, 5 CIN4, 6 SHLD2, 7 GND, 8 VDD, 9 SCL, 10 SDA [DS Abb. 4-2]. Stimmt mit dem KiCad-Symbol `Sensor_Proximity:FDC1004` überein.

- **Abblockung:** zwei X7R-MLCC, **0,1 µF und 1 µF**, zwischen VDD und GND. Der 0,1-µF-Kondensator sitzt näher am VDD-Pin [DS 7.5]. (Tabelle 4-1 nennt alternativ 1 µF Tantal + 0,1 µF Keramik.)
- **Unbenutzte CIN:** offen lassen [DS Tab. 4-1].
- **SDA/SCL:** brauchen Pull-ups, falls keine im System vorhanden [DS Tab. 4-1]. Unterhalb und um die I²C-Pins ist eine Massefläche Pflicht [BASICS 7.1].
- **Masse und Kanalleitungen:** Die Massefläche soll Abstand zu den CIN-Leitungen halten. CIN-Leitungen kurz halten und jeweils zwischen zwei Schirmleitungen führen (Layoutbeispiel Abb. 7-3) [DS 7.6].
- **I²C-Besonderheiten:** Ein vorzeitiger Abbruch einer Übertragung (STOP vor dem ACK) wird nicht unterstützt und kann die laufende und die nächste Übertragung verfälschen. Störimpulse auf SDA zwischen START und Adressbyte vermeiden [DS 6.5.2]. Der Zephyr-TWI-Treiber des nRF52840 erzeugt normale Transaktionen. TODO: am Muster mit Logikanalysator kontrollieren.

### Schirmung SHLD1/SHLD2 (aktive Schirmung)

- SHLDx führt dasselbe Signal wie der gerade gemessene CIN-Pin. Zwischen CIN und SHLD fließt deshalb kein Strom, die Kapazität CIN–SHLD geht nicht ins Ergebnis ein [DS 6.3.1].
- **Single-Ended ohne CAPDAC:** SHLD1 und SHLD2 intern verbunden. **Mit CAPDAC:** SHLD1 gehört zum gemessenen Kanal, SHLD2 ist offen [DS 6.3.1, 6.4.1].
- **Differenziell (CHA − CHB):** SHLD1 gehört zum Kanal mit der kleineren Nummer, SHLD2 zum größeren (bei CIN1 − CIN4: SHLD1 ↔ CIN1, SHLD2 ↔ CIN4) [DS 6.3.1].
- Abgeschirmtes Kabel: Schirm an den passenden SHLD-Pin. Ein unbenutzter SHLD-Pin darf offen bleiben [DS 6.3.1, 7.6.1].
- Wirkung: richtet das Messfeld aus, hält Störer (Hand, EMV) und die Masseflächen-Parasitärkapazität (laut [SHIELD 2.3] „kann > 100 pF sein“) samt deren Temperaturgang aus der Messung heraus [SHIELD 2.1–2.4]. Je größer der Schirm, desto weniger Störungen, aber auch weniger Empfindlichkeit [BASICS 7.2.3].

### Registerkarte (Tabelle 6-1)

| Pointer | Register | Reset | Inhalt |
|---|---|---|---|
| 0x00/0x01 … 0x06/0x07 | MEASn_MSB / MEASn_LSB | 0x0000 | Ergebnis Messung 1–4: MSB [15:0], LSB [15:8], LSB [7:0] immer 0 |
| 0x08 … 0x0B | CONF_MEAS1 … 4 | 0x1C00 | CHA [15:13], CHB [12:10], CAPDAC [9:5] |
| 0x0C | FDC_CONF | 0x0000 | RST [15], RATE [11:10], REPEAT [8], MEAS_1..4 [7:4], DONE_1..4 [3:0] |
| 0x0D … 0x10 | OFFSET_CAL_CIN1 … 4 | 0x0000 | Feinoffset ±16 pF, Festkomma 5 Bit ganzzahlig (Zweierkomplement) + 11 Bit Bruch |
| 0x11 … 0x14 | GAIN_CAL_CIN1 … 4 | 0x4000 | Gain = Wert / 2^14 (0 … 4) |
| 0xFE | Manufacturer ID | 0x5449 | „TI“ |
| 0xFF | Device ID | 0x1004 | |

- Register sind 16 Bit, MSB zuerst. Lesen: Pointer schreiben, dann lesen. Jeder Schreibzugriff setzt den Pointer [DS 6.5.2].
- CHA: b000–b011 = CIN1–CIN4. CHB: b000–b011 = CIN1–CIN4 (differenziell), **b100 = CAPDAC**, **b111 = aus** (beides Single-Ended). CHA = CHB ist verboten, bei Differenz muss CHA < CHB sein [DS Tab. 6-4].
- RATE: b01 = 100, b10 = 200, b11 = 400 S/s, b00 reserviert [DS Tab. 6-5].
- Offset- und Gain-Kalibrierregister fallen nach Power-On/Reset auf den Standard zurück und müssen bei Bedarf vom Host neu geschrieben werden [DS 6.3.3, 6.3.4].

### Messablauf (Kapitel 6.5.3)

1. **Konfigurieren:** CONF_MEASn schreiben (CHA, CHB, bei Single-Ended mit Offset > 15 pF CAPDAC).
2. **Auslösen:**
   - Einzelmessung: REPEAT = 0 und genau ein MEAS_x = 1. Es kann immer nur eine Messung so ausgelöst werden.
   - Dauermessung: REPEAT = 1, bis zu vier MEAS_x gleichzeitig, FDC_CONF in einer einzigen Übertragung schreiben. Sie läuft, bis REPEAT wieder 0 ist.
   - **Widerspruch im Datenblatt:** Das Beispiel „Messung 2 mit 100 S/s → 0x0C = 0x0540“ enthält Bit 8 (REPEAT = 1), obwohl der Text für die Einzelmessung REPEAT = 0 verlangt. Richtig nach Text wäre 0x0440. Der Treiber folgt dem Text. TODO: am Muster prüfen, ob beide Varianten funktionieren.
3. **Warten:** bis DONE_x = 1. Eine Wandlungszeit nennt das Datenblatt nicht, nur die Rate. **Rechnung:** 1/100 S/s = 10 ms. TODO: am Muster messen (Zeit vom Auslösen bis DONE).
4. **Lesen:** zuerst MSB-, dann LSB-Register. Danach geht DONE_x auf 0.
5. **Umrechnung (Gl. 1):** C [pF] = Messwert[23:0] / 2^19 + C_offset, mit C_offset = CAPDAC × 3,125 pF. Der Messwert ist 24 Bit. Bei ±15 pF Bereich und 2^19 LSB/pF ist er vorzeichenbehaftet (±2^23 entspricht ±16 pF; **Ableitung**, das Datenblatt schreibt nur „binary format“). Der Treiber wertet ihn als Zweierkomplement.
6. Bei Single-Ended ohne CAPDAC misst der Chip 0 … 15 pF. Mit CAPDAC 0 … ±15 pF um einen Offset bis 100 pF [DS 6.4.1]. Bei Differenz: jede Eingangskapazität < 115 pF, |Differenz| < 15 pF [DS 6.4.2].

**Anlaufzeit nach dem Einschalten:** steht nicht im Datenblatt. Der Treiber wartet eine einstellbare Zeit (`power-on-delay-ms`) und fragt danach die Manufacturer-ID ab, bis der Chip antwortet. **TODO:** am Muster mit dem Oszilloskop messen: Enable des Lastschalters → VDD > 3,0 V → erste ACK-Antwort.

---

## b) Elektroden-Konzept für den Kunststofftank

### Prinzip (TI-Anordnung mit drei Elektroden)

Gemessen wird die Streufeld-Kapazität zwischen Sensorelektrode und einer benachbarten Gegenelektrode („parallel fingers“), die sich mit dem Dielektrikum vor der Elektrode ändert [OOP 1, BASICS 6.2]:

- **LEVEL:** über die ganze nutzbare Höhe. Kapazität steigt linear mit der Füllhöhe: C ∝ h_w·ε_w + (h_L − h_w)·ε_a [OOP Gl. 1].
- **Referenz Flüssigkeit (RL):** kurz, ganz unten. Erfasst die Dielektrizitätszahl der Flüssigkeit und deren Änderung (z. B. mit der Temperatur). Der Pegel muss über RL liegen, damit die Messung flüssigkeits- und temperaturunabhängig ist [OOP 1, DS 7.1.1].
- **Referenz Umgebung (RE):** gleich groß wie RL, oben **über** dem Maximalpegel. Erfasst Umgebung und Behälter (Temperatur, Feuchte, Spannung im Behälter). Optional [OOP 1, TIDA 4.1].

**Formel** [OOP Gl. 2, TIDA Gl. 2, DS 7.1.1]:

```
Level = h_RL × (C_Level − C_Level(0)) / (C_RL − C_RE)
```

h_RL = Höhe der Referenzelektrode, C_Level(0) = LEVEL bei leerem Tank. Ohne RE: C_RE durch C_RL(0) ersetzen (RL bei leerem Tank). RL und RE müssen gleich groß sein, weil die Streukapazität nicht proportional zur Fläche ist [OOP 1].

Danach **lineare Korrektur** Level' = Level × Gain + Offset [OOP Gl. 3]. TI ermittelte Gain/Offset durch Fehlerminimierung über alle Messpunkte: in TIDA-00317 0,9 / −0,05, in SNOA925 1,23 / −0,6. Restfehler TIDA-00317 nach Korrektur: ca. 2 % zwischen 25 und 100 %, darunter größer [TIDA 7.1]. Die Werte sind also pro Aufbau einzumessen (TODO Prüfstand und später im Fahrzeug).

### Masse beim Kunststofftank

Der FDC1004 misst gegen GND [DS 6.3.1]. Im Datenblattbeispiel ist der Tank geerdet [DS 7.1.1]. Bei einem Kunststofftank übernimmt eine **Gegenelektrode neben der Sensorelektrode** diese Rolle (Streifen auf GND neben LEVEL/RL/RE, [OOP Abb. 1, TIDA Abb. 2]). Das Wasser selbst muss nicht geerdet werden. Bei der Out-of-Phase-Technik tritt an die Stelle der GND-Elektrode ein von SHLD2 getriebener Streifen [OOP 3.1].

### Out-of-Phase-Technik (OoP)

Problem der klassischen Anordnung: geerdete Störer (Hand, Metall) koppeln über das Wasser in die Messung. In SNOA925 bei 10 cm Wasserstand: Hand berührt den Behälter → +1000,5 fF, Füllstandsfehler 10,34 %. Mit OoP: −1,3 fF, Fehler 0,50 % [OOP Tab. 1].

Umsetzung nach [OOP 3.2, TIDA 4.3]:

- CIN1 = LEVEL, CIN2 = RL, CIN3 = RE (optional), **CIN4 = ohne Elektrode (offen)**.
- MEAS1 = CIN1 − CIN4, MEAS2 = CIN2 − CIN4, MEAS3 = CIN3 − CIN4, also differenziell.
- SHLD1 ist dann in Phase mit CIN1/2/3, SHLD2 in Phase mit CIN4, also gegenphasig. Der von SHLD2 getriebene Streifen ersetzt die GND-Elektrode. Das Wasser bleibt auf konstantem Potenzial, Störungen über das Wasser heben sich auf.
- Aufbau zweilagig: auf der Tankseite die Messelektrode (CHx) und daneben ein SHLD2-Streifen. Dahinter, durch eine Isolierschicht getrennt, SHLD1 hinter der Messelektrode und ein weiterer SHLD2-Streifen hinter dem SHLD2-Streifen [OOP Abb. 5]. Die Schirme hinter RL sind so hoch wie LEVEL [OOP Abb. 6].
- **Symmetrie ist entscheidend.** Bei Fehlanpassung liegt das Wasser nicht mehr auf konstantem Potenzial [OOP 3.2].
- Weil differenziell gemessen wird, wirkt der CAPDAC nicht. Jede Eingangskapazität muss < 115 pF und die Differenz < 15 pF sein [DS 6.4.2]. Siehe unten „Erwartete Kapazitätsänderung“.
- SNOA925 hat den Versuch mit **von Hand geschnittenem Kupferband** gemacht, TIDA-00317 mit einer Starrflex-Platine. Laut SNOA925 sinkt der Fehler mit einer genaueren Platinenelektrode weiter [OOP 4.3.3].

### Anordnung am Tank (Skizze)

![Anordnung der Elektroden am Tank](img/tankbee_elektroden.png)

Nach [OOP Abb. 5, 6, 8], LEVEL geteilt nach Abschnitt h, Gegenelektrode seit 2026-12-25 an GND statt SHLD2. Die Platine auf halber Höhe ist ein Vorschlag (kurze Leitungen zu beiden LEVEL-Hälften). Vektorfassung: [tankbee_elektroden.svg](img/tankbee_elektroden.svg).

### Auslegung der Elektroden (TI-Hinweise)

Aus [TIDA 4.4] und [BASICS 7.2.1]:

- Breitere Elektrode → mehr Empfindlichkeit, nicht linear.
- Abstand Elektrode – Gegen-/Schirmstreifen: ¼ bis ½ der Elektrodenbreite. Mehr bringt keine zusätzliche Empfindlichkeit.
- Isolierung zwischen den beiden Lagen: typisch FR4. Dünner = bessere Schirmung, etwas weniger Empfindlichkeit.
- **Keine Luftspalte** zwischen Elektrode und Tankwand. TI hat die Flex-Platine mit 3M-200MP-Transferklebeband aufgeklebt [TIDA 6].
- Empfindlichkeit hängt ab von Elektrodenbreite, Abständen, Abstand zum Behälter, Wandmaterial und Wanddicke [TIDA 4.4].
- Nicht geeignet: ölige Flüssigkeiten, Seife, Flüssigkeiten mit Film/Rückständen [OOP 4.3.3, TIDA 6]. Bei Frischwasser unkritisch, bei Grauwasser ein Thema (später).

TODO (Prüfstand): Elektrodenbreite, Streifenabstand und Isolierschicht (Material, Dicke) für 3–5 mm Wand festlegen. Die Maße der TIDA-00317-Elektroden stehen nur in den Gerber-/Layoutdaten des Referenzdesigns, nicht im Text.

### Erwartete Kapazitätsänderung

- TIDA-00317, Behälter 5,9 × 5,9 × 12,9 cm, **2 mm Wand**, Wasser: im Mittel **507 fF pro cm**, LEVEL von 0,15 pF (leer) bis 4,21 pF (8 cm) [TIDA 6, 7.1, Tab. 2].
- SNOA925 (Kupferband, OoP): LEVEL 2,16 pF (leer) bis 7,72 pF (10 cm) [OOP Tab. 3].
- **Rechnung:** 507 fF/cm × 60 cm ≈ 30 pF. Das liegt über den ±15 pF einer Messung. Die TankBee-Wand ist mit 3–5 mm dicker, die Empfindlichkeit wird dadurch kleiner (Feldlinien müssen weiter in das Wasser). Wie viel, ist nicht bekannt. **TODO Prüfstand:** Hub der LEVEL-Elektrode über die ganze Höhe messen.
- Lösungswege, falls der Hub zu groß ist:
  1. Schmalere LEVEL-Elektrode oder kleinerer Streifenabstand.
  2. LEVEL in zwei Abschnitte teilen (unten CIN1, oben CIN3). Dann fällt RE weg (Formel mit C_RL(0) statt C_RE).
  3. Single-Ended mit CAPDAC und Bereichsumschaltung in der Firmware (Treiber kann den CAPDAC zur Laufzeit setzen). Dann ist es aber keine OoP-Messung mehr, die Störfestigkeit gegen Hand/Metall ist geringer.

### Hand und Metall in der Nähe

- Hand: Zahlen aus SNOA925 und TIDA-00317 siehe oben. Mit OoP und Schirm auf der Rückseite bleiben die Fehler unter 1 % [OOP Tab. 1, TIDA Tab. 3/4].
- Metall: In den TI-Dokumenten nicht untersucht. Ein geerdetes Blech wirkt wie andere geerdete Störer (Hand), der Schirm auf der Rückseite blockiert Einflüsse von hinten [SHIELD 2.1/2.2]. Seitlich und vor dem Tank (z. B. Karosserie, Halteband aus Metall) ist der Einfluss unbekannt. **TODO Prüfstand:** Alublech in verschiedenen Abständen neben und hinter die Elektroden halten (wie Handtest).
- TODO Fahrzeug: Ist die Tankwand eben und frei? Halteband, Rahmen oder Leitungen in der Nähe?

### Kabel zwischen Platine und Elektroden

- TI: FDC1004 so nah wie möglich an den Sensor, kurze Verbindungen zu CIN und zur Sensormasse [DS 6.3.1, 7.6.1]. Leitungen fangen Störungen ein [BASICS 5.3].
- Abgeschirmtes Kabel: Schirm an SHLD des jeweiligen Kanals [DS 7.6.1]. Kabelkapazität gegen Masse lässt sich mit dem CAPDAC ausgleichen, bis 100 pF. TI nennt als Beispiel Koax 66 pF/m → bis 1,5 m, Twisted Pair 60 fF/m → bis 1600 m [BASICS 5.3].
- **Mit aktivem Schirm** liegt die Kabelkapazität Ader–Schirm nicht mehr am Eingang, sondern am Schirmtreiber, max. 400 pF je SHLD [DS 5.5]. RG174 hat ca. 101 pF/m [RG174]. **Rechnung:** 400 pF / 101 pF/m ≈ 4 m Koax pro Schirmtreiber insgesamt, abzüglich der Schirmelektroden am Tank und deren Kapazität gegen Masse (unbekannt, **TODO** mit LCR-Messgerät messen).
- In der OoP-Messung (differenziell) wirkt der CAPDAC nicht. Kabelkapazität am CIN-Eingang geht dann voll in die Differenz ein.
- **Empfehlung:** TankBee-Platine direkt neben die Elektroden an den Tank (Tank ist von außen gut erreichbar). Elektroden über kurze Drähte (wenige cm) am Steckverbinder, kein langes Kabel.

### Temperaturkompensation

- Ratiometrisch über RL (Flüssigkeit) und RE (Umgebung), siehe Formel. TI nennt ausdrücklich Temperatur, Feuchte und Behälterspannung als Zweck von RE [TIDA Merkmale, BASICS 5.2].
- Chipseitig: Offsetdrift 46 fF, CAPDAC-Drift 30 fF, Gain −37,5 ppm/°C über −40…125 °C [DS 5.5].
- Zusätzlich steht im nRF52840 ein Temperatursensor zur Verfügung (Zephyr-Treiber `nordic/temp`, im Beispiel-Build mitgebaut). Damit lässt sich am Prüfstand ein Restgang gegen die Temperatur aufzeichnen.
- **TODO:** Frost. Verhalten der Messung bei Eis im Tank ist in keiner der Quellen beschrieben. Frage an den Nutzer: Wird der Frischwassertank im Winter entleert?

---

## c) Bauteilvorschläge

Lagerbestand: LCSC (`wmsc.lcsc.com`-Produktdaten) und JLCPCB-Status (Basic/Extended über den JLCPCB-Spiegel jlcsearch.tscircuit.com), beides abgerufen am **2026-12-10**. Bestände ändern sich, vor der Bestellung in der JLCPCB-Vorschau prüfen. Preise in USD, LCSC Einzelstück.

### FDC1004

| Teil | LCSC | Gehäuse | JLCPCB | Bestand LCSC | Bemerkung |
|---|---|---|---|---|---|
| **FDC1004DGSR** | **C2865994** | VSSOP/MSOP-10 | Extended | 4267 | Rolle 3500 Stk., 3,16 $ ab 1 Stk. **Empfehlung.** |
| FDC1004DGST | C2652064 | VSSOP-10 | – | 0 | kleine Rolle, bei LCSC nicht lieferbar |
| FDC1004DSCJ | C2652081 | WSON-10 3 × 3 | Extended | 243 | Pad unten, schwer von Hand zu löten |

### Lastschalter (VDD des FDC1004)

| Option | LCSC | Gehäuse | JLCPCB | Bestand | Daten | Vorteile | Nachteile |
|---|---|---|---|---|---|---|---|
| **A: TPS22919DCKR** | **C2149796** | SC-70-6 | Extended | 20 105 | 1,6–5,5 V, 90 mΩ bei 3,6 V, IQ 8 µA typ. (ein), ISD 2 nA typ. / 20 nA max. bei 25 °C (aus), tON 1,75 ms bei 3,6 V, QOD 24 Ω, ON-Pin mit Smart-Pull-Down 530 kΩ [TPS22919] | billig (0,12 $), klein, KiCad-Symbol `Power_Management:TPS22919DCK`, definiertes Entladen über QOD, kein externer Pull-Down am Enable nötig | Extended-Teil, langsames Einschalten (1,75 ms) |
| B: TPS22917DBVR | C2681320 | SOT-23-6 | Extended | 23 725 | 1–5,5 V, 80 mΩ, IQ 0,5 µA typ., ISD 10 nA typ., tON per CT einstellbar (100 µs bei 5 V und CT offen), Rückstromsperre, QOD [TPS22917] | sehr kleiner Eigenstrom, schnell, Rückstromsperre, KiCad-Symbol `Power_Management:TPS22917DBV` | teurer (0,37 $), Extended |
| C: P-MOSFET AO3401A | C15127 | SOT-23 | **Basic** | 300 125 | 30 V, 85 mΩ bei 2,5 V U_GS [LCSC] | Basic-Teil (keine Extended-Gebühr bei JLCPCB) | kein Sanftanlauf (Einschaltstromstoß in die 1,1 µF Abblockung belastet die 3V3-Schiene des XIAO), kein QOD, Gate braucht Pull-up, Enable invertiert (Low = an) |

**Empfehlung: A (TPS22919DCKR).** Einschaltzeit und Eigenstrom spielen bei einer Messung alle 5 min keine Rolle, QOD sorgt für ein sauberes Aus (Power-On-Reset beim nächsten Einschalten). Beschaltung laut Datenblatt: ON nicht offen lassen (der Smart-Pull-Down hält ihn bei Reset des nRF auf Low), QOD direkt an VOUT für die interne Entladung, NC offen, Eingangskondensator 1 µF reicht in den meisten Fällen [TPS22919 Pin-Funktionen, 8.3.3, Power Supply Recommendations].

**Rechnung Strombedarf:** Messzyklus mit Lastschalter ca. 50 ms (5 ms Einschaltwartezeit, Konfiguration, 3 Messungen à ≥10 ms; TODO messen) × 0,95 mA ≈ 48 µAs je Zyklus, bei 300 s Intervall ≈ 0,16 µA im Mittel. Dauerhaft im Standby wären es 29 µA typ. bzw. 70 µA max. Bei 6,7 µA gemessenem Ruhestrom der GasBee (Firmware ohne USB/Log) wären das das 5,3- bzw. 11,4-Fache.

### I²C-Pull-ups

Bemessung nach I²C-Spezifikation [I2C]: R_min = (VDD − V_OL) / I_OL = (3,3 V − 0,4 V) / 3 mA ≈ 0,97 kΩ. R_max = t_r / (0,8473 × C_b), t_r max. 1000 ns (100 kHz) bzw. 300 ns (400 kHz). Die Buskapazität C_b ist unbekannt (TODO: XIAO-Pin + FDC1004 + Leiterbahn, mit Oszilloskop Anstiegszeit messen). **Rechnung** für 4,7 kΩ: 400 kHz bis C_b ≈ 75 pF, 100 kHz bis ≈ 250 pF.

| Option | LCSC | JLCPCB | Bestand | Bewertung |
|---|---|---|---|---|
| **4,7 kΩ 0603** | **C23162** | Basic | 6 856 000 | **Empfehlung**, 100 und 400 kHz bei kurzem Bus |
| 2,2 kΩ 0603 | C4190 | Basic | 2 072 900 | mehr Reserve bei 400 kHz, mehr Strom während der Messung |
| 10 kΩ 0603 | C25804 | Basic | 9 415 400 | schon in der GasBee-Stückliste, nur 100 kHz (bis C_b ≈ 118 pF, **Rechnung**) |

Der Strom durch die Pull-ups fließt nur, solange der Lastschalter an ist, der Wert ist deshalb fürs Stromsparen egal. Die Pull-ups hängen an **FDC_VDD** (hinter dem Lastschalter). Die Abs.-Max.-Grenze von SDA/SCL (6 V, unabhängig von VDD [DS 5.1]) deutet darauf hin, dass diese Pins keine Diode nach VDD haben. Ausdrücklich steht das nicht im Datenblatt. TODO: am Muster Strom in den ausgeschalteten FDC1004 messen. Interne Pull-ups des nRF52840 werden nicht genutzt. Ob der XIAO selbst Pull-ups an D4/D5 hat, ist nicht geprüft (TODO: Seeed-Schaltplan XIAO nRF52840 Sense, siehe [XIAO]).

Die Firmware betreibt den Bus im Beispiel mit 100 kHz (`I2C_BITRATE_STANDARD`).

### Abblockkondensatoren

| Option | LCSC | JLCPCB | Bestand | Bewertung |
|---|---|---|---|---|
| **100 nF X7R 50 V 0603** (CC0603KRX7R9BB104) | **C14663** | Basic | 1 833 500 | entspricht [DS 7.5], schon in der GasBee-Stückliste |
| 1 µF **X5R** 50 V 0603 (CL10A105KB8NNNC) | C15849 | Basic | 3 760 900 | Basic, aber X5R statt der empfohlenen X7R |
| 1 µF X7R 50 V **0805** (CL21B105KBFNNNE) | C28323 | Basic | 0 bei LCSC | X7R wie empfohlen, LCSC-Bestand 0. TODO: JLCPCB-Bestand beim Bestellen prüfen |
| 1 µF X7R 10 V 0603 (CL10B105KP8VPNC) | C472463 | Extended | 2818 (JLCPCB) | X7R, aber Extended |

Empfehlung: 100 nF C14663 direkt an Pin 8, dahinter 1 µF. Für den 1 µF entscheidet der Nutzer: X7R 0805 (C28323, falls bei JLCPCB lagernd) oder X5R 0603 Basic (C15849). Am Eingang des Lastschalters 1 µF (gleiche Teile) [TPS22919 Power Supply Recommendations].

### ESD-Schutz der Elektrodenleitungen

Jede Schutzdiode hängt mit ihrer Kapazität und ihrem Leckstrom direkt am Messeingang. Eine konstante Kapazität gleicht der CAPDAC aus (Single-Ended) bzw. hebt sich bei symmetrischer Bestückung teilweise auf (OoP). Ihr Temperatur- und Spannungsgang landet aber im Messwert. Deshalb nur Typen unter 1 pF. Signalpegel an CIN/SHLD: 0 … 2,4 V (2,4 Vpp um 1,2 V DC [DS 5.5]).

| Option | LCSC | Gehäuse | JLCPCB | Bestand | Kapazität / Leckstrom | Bewertung |
|---|---|---|---|---|---|---|
| A: TPD1E01B04DPYR (TI) | C779389 | X1SON-2 (0,6 × 1) | Extended | **0** | 0,18 pF typ. [TPD1E01B04], 10 nA | kleinste Kapazität, bidirektional, aber nicht lieferbar |
| A': TPD1E01B04DPYR (TECH PUBLIC) | C22435129 | X1SON-2 | Extended | 6800 | 0,25 pF, 100 nA [LCSC] | Zweitquelle, höherer Leckstrom, Datenblatt des Herstellers prüfen |
| **B: TPD1E05U06DPYR (TI)** | **C436349** | X1SON-2 (0,6 × 1) | Extended | 37 480 | 0,42 pF, 10 nA, 5,5 V Arbeitsspannung, unidirektional [LCSC] | lieferbar, Original-TI, **Empfehlung** |
| C: keine Diode | – | – | – | – | – | FDC1004 hat 1 kV HBM. Nur vertretbar, wenn Elektroden und Leitungen vollständig isoliert sind (Kupferband überklebt, kein berührbares Metall) |

Bestücken an allen nach außen geführten Leitungen: CIN1, CIN2, CIN3, SHLD1, SHLD2. CIN4 bleibt bei OoP ohne Leitung nach außen. Footprint ist 0402-ähnlich (X1SON-2 0,6 × 1 mm). TODO Prüfstand: Messung mit und ohne Dioden vergleichen (Offset, Temperaturgang mit Föhn/Kältespray). Ein Serienwiderstand in CIN ist nicht vorgesehen, weil das Datenblatt den maximalen Offset nur für 0 Ω Serienwiderstand angibt [DS 5.5].

### Elektrodenstecker

Belegung in der Reihenfolge der FDC1004-Pins (kurze, parallele Leiterbahnen): **1 SHLD1, 2 CIN1 (LEVEL unten), 3 CIN2 (RL), 4 CIN3 (LEVEL oben, ursprünglich RE, siehe Abschnitt h), 5 SHLD2, 6 GND**. GND wird nur für die klassische Anordnung mit GND-Gegenelektrode gebraucht, bei OoP bleibt er frei. CIN4 bleibt auf der Platine offen (OoP-Gegenkanal ohne Elektrode).

| Option | LCSC | JLCPCB | Bestand | Bewertung |
|---|---|---|---|---|
| **A: JST XH 6-pol. liegend S6B-XH-A(LF)(SN)** | **C157919** | Extended, THT | 9395 | wie J1 der GasBee (XH-Familie), verpolsicher, Rastnase, Kabelseite XHP-6 + SXH-Crimpkontakte. **Empfehlung** |
| B: JST XH 6-pol. stehend B6B-XH-A(LF)(SN) | C144397 | Extended, THT | 37 635 | wenn das Kabel nach oben weg soll |
| C: Federklemme 3,5 mm 6-pol. WJ250B-3.5-06P | C8418 | Extended, THT | 475 | ohne Crimpen, Kupferband-Litzen direkt klemmbar, größer, nicht verpolsicher |

### Abgeschirmtes Kabel (nur falls die Platine nicht am Tank sitzen kann)

Nicht bei LCSC, Bezug im Elektronikhandel.

| Option | Daten | Bewertung |
|---|---|---|
| Ohne Kabel (Platine am Tank) | Drähte wenige cm | **Empfehlung**, siehe Abschnitt b |
| Koax RG174 je CIN-Leitung, Schirm an SHLD des Kanals | ca. 101 pF/m [RG174] | sauber nach [DS 7.6.1], belastet den Schirmtreiber (max. 400 pF), steif und dick bei drei Leitungen |
| Mehradrig geschirmt (z. B. LiYCY 4 × 0,25 mm²) | gemeinsamer Schirm | ein Schirm für alle Adern passt nur, wenn alle Messungen denselben SHLD nutzen. Bei OoP ist der gemeinsame Schirm SHLD1. Kapazität Ader–Ader geht als Parasitärkapazität ein. TODO Datenblatt des konkreten Kabels, Prüfstand |

---

## d) Schaltungsvorschlag (Netzliste in Textform)

Basis ist die GasBee-nRF-Platine Rev 0.1 (`hardware/schematics/GasBee/GasBee-nRF/`): XIAO auf Stiftleisten, Akku (Molex PicoBlade 53261-0271, C177225) → SW1 (C221660) → BAT-Lötaugen → BAT-Pads des XIAO, Antennen-Sperrfläche. **Entfällt:** HX711, Q1, R1–R5, C1–C7 und J1 (Wägezelle) der GasBee. C1–C7 gehörten alle zur HX711-Beschaltung (Wägezellenfilter, VBG, Abblockung VSUP/DVDD), die Eingangsabblockung übernimmt C2. XIAO-Pins laut `seeed_xiao_connector.dtsi` (NCS v3.4.1).

**Umgesetzt (2026-12-13):** Schaltplan `hardware/schematics/TankBee/TankBee-nRF/TankBee-nRF.kicad_sch`, vom Nutzer neu gezeichnet und **umnummeriert**, die Tabelle verwendet die Namen aus dem Schaltplan. ERC 0 Verstöße, Netzliste Pin für Pin gegen diese Tabelle geprüft (67 Pins, 0 Abweichungen). Die Platine ist noch die unveränderte GasBee-Kopie (siehe Memory Bank dort).

| Netz | Verbindungen |
|---|---|
| +3.3V | XIAO 3V3, U1 (TPS22919) Pin 1 IN, C2 1 µF, JP2 (Bypass) |
| GND | XIAO GND, U2 Pin 7, U1 Pin 2, C1/C2/C3, D1–D5 (GND-Seite), J3 Pin 6, J1 Pin 2, J2 Pin 2, Massefläche |
| FDC_EN | XIAO **D2 (P0.28)** → U1 Pin 3 ON (Smart-Pull-Down intern, kein externer Widerstand) |
| FDC_VDD | U1 Pin 6 OUT, JP1 (QOD-Brücke) Pin 2, JP2 (Bypass) Pin 2, U2 Pin 8 VDD, C1 100 nF (direkt an Pin 8), C3 1 µF, R1, R2 |
| FDC_QOD | U1 Pin 5 QOD, JP1 Pin 1 |
| I2C_SDA | XIAO **D4 (P0.04)**, U2 Pin 10 SDA, R1 4,7 kΩ nach FDC_VDD |
| I2C_SCL | XIAO **D5 (P0.05)**, U2 Pin 9 SCL, R2 4,7 kΩ nach FDC_VDD |
| SHLD1 | U2 Pin 1, J3 Pin 1, D1 |
| CIN1 (LEVEL unten) | U2 Pin 2, J3 Pin 2, D3 |
| CIN2 (RL) | U2 Pin 3, J3 Pin 3, D4 |
| CIN3 (LEVEL oben, siehe Abschnitt h) | U2 Pin 4, J3 Pin 4, D5 |
| CIN4 | U2 Pin 5, **offen** (OoP-Gegenkanal, keine Elektrode) |
| SHLD2 | U2 Pin 6, J3 Pin 5, D2 |
| +BATT | J2 Pin 1 (Akku), SW1 Pin 1 |
| BAT_SW | SW1 Pin 2, J1 Pin 1 (BAT-Lötauge) |
| NC | U1 Pin 4, SW1 Pin 3 offen |

U1 = TPS22919DCKR (`Power_Management:TPS22919DCK`). U2 = FDC1004DGSR (`Sensor_Proximity:FDC1004`, TSSOP-10 3 × 3). D1–D5 = TPD1E05U06DPYR. J1 = BAT-Lötaugen (DNP), J2 = Akku PicoBlade, J3 = Elektroden S6B-XH-A. Frei bleiben D3 (P0.29), D6/D7 (UART0, in der GasBee-Firmware abgeschaltet), D8–D10.

Layout-Hinweise:
- CIN-Leiterbahnen kurz, jeweils zwischen zwei SHLD1-Leiterbahnen, unter den CIN-Leitungen statt GND eine SHLD1-Fläche [DS 7.6.2, Abb. 7-3]. Die GND-Fläche hält Abstand zu den CIN-Leitungen, unter den I²C-Pins ist sie Pflicht [BASICS 7.1].
- U2 nahe J3, J3 an die Platinenkante zum Tank.
- Antennen-Sperrfläche der GasBee beibehalten.
- I²C-Bus nur für den FDC1004. Bei ausgeschaltetem Lastschalter hat er keine Pull-ups (siehe Treiber-README).

Firmware-Gegenstück: `firmware/tankbee_nrf/drivers/sensor/fdc1004/samples/fdc1004_beispiel/app.overlay` (D2 als `power-gpios`, OoP-Konfiguration).

---

## e) Tank-Advertising-Format v1 (Entwurf)

**Umgesetzt (2026-12-24):** Verbindlich ist die Beschreibung in `firmware/tankbee_nrf/README.md`.

Angelehnt an GasBee v1 (`firmware/gasbee_nrf/README.md`, `firmware/sensorboard/README.md`): gleiche Struktur, Company-ID 0xFFFF (Bluetooth SIG: Test/interne Nutzung), eigener Name, Burst-Schema wie GasBee.

| AD-Element | Inhalt | Byte |
|---|---|---|
| Flags | 0x06 | 3 |
| Complete Local Name | `TankBee` (im Advertising selbst, nicht in der Scan-Response) | 9 |
| Manufacturer Specific Data | 0xFFFF + 14 Byte | 18 |

Zusammen 30 von 31 Byte, keine Scan-Response nötig.

| Byte | Typ | Feld | Ungültig |
|---|---|---|---|
| 0 | uint8 | Format-Version = 1 | – |
| 1 | uint8 | Tankart: 1 = Frischwasser, 2 = Grauwasser, 0 = nicht eingestellt (in NVS des TankBee) | – |
| 2–3 | uint16 LE | Füllstand in Promille (0–1000), aus Kalibrierung im TankBee | 0xFFFF |
| 4–5 | int16 LE | C_LEVEL unten (CIN1) in 10 fF (0,01 pF), ±327,67 pF | 0x8000 |
| 6–7 | int16 LE | C_RL in 10 fF | 0x8000 |
| 8–9 | int16 LE | C_LEVEL oben (CIN3) in 10 fF, ursprünglich C_RE (Abschnitt h) | 0x8000 |
| 10–11 | uint16 LE | Akkuspannung in mV | 0xFFFF |
| 12 | uint8 | Sequenzzähler, +1 pro Messzyklus, alle Pakete eines Bursts gleich | – |
| 13 | uint8 | Flags: Bit 0 FDC1004 ok, Bit 1 Akku lädt (BQ25101 ~CHG), Bit 2 kalibriert (Kalibrierung in NVS), Bit 3 Konfigurationsmodus (USB), Bit 4 Messbereich überschritten (Rohwert nahe ±2^23), Bit 5–7 = 0 (Bit 5 „RE nicht bestückt“ entfällt, Abschnitt h) | – |

- **Burst:** alle 5 min messen, danach 10 Pakete im Abstand von 1 s mit derselben `seq` (wie GasBee, `CONFIG_..._MEASURE_INTERVAL_S`, Testmodus 60 s). Konfigurationsmodus an USB: Dauersenden im Sekundentakt, verbindbar, Messung alle 5 s, Bit 3.
- **Auflösung 10 fF:** TIDA-00317 erreicht 507 fF/cm [TIDA 7.1], 10 fF entsprechen dort 0,2 mm. Bei der dickeren TankBee-Wand ist die Empfindlichkeit kleiner (TODO Prüfstand). Falls 10 fF zu grob sind: 1 fF mit int16 reicht nur bis ±32,767 pF, das ist bei Single-Ended mit CAPDAC zu wenig.
- **Rohkapazitäten mitsenden**, damit das Sensorboard die Kalibrierung auch selbst rechnen und Diagnosewerte zeigen kann. Wo die Kalibrierung liegt (TankBee-NVS wie GasBee oder Sensorboard), ist eine offene Entscheidung.
- **Kalibrierung per GATT** (wie GasBee 0x2B11–0x2B13, nur im Konfigurationsmodus): z. B. „leer“ (C_Level(0), C_RL(0)), „voll“ und Gain/Offset lesen/schreiben. UUIDs und Ablauf noch festzulegen.

**Anpassungen außerhalb des TankBee (nur Beschreibung, nicht umgesetzt):**

- Sensorboard:
  - Scanner für `TankBee` (eigene Datei wie `network/gasbee_ble_scanner.c` oder gemeinsamer Scanner für beide Typen). Filter: Name `TankBee`, Company-ID 0xFFFF, Version 1. Nur das erste Paket einer neuen `seq` auswerten.
  - Zuordnung per MAC in NVS, Befehle analog `gasbee_config` / `gasbee_scan_request` (z. B. `tankbee_config`, `tankbee_scan_request`), Abgleich über die Konfig-CRC in `firmware/shared/womo_cfg_sync.h`.
  - Quellenwahl Frischwasser in `sensors/analog_sensor.c`: heute Votronic / Stufensonde / AUTO (`SENSOR_TANK1_SRC`). Neue Quelle „TankBee“ mit eigener Priorität (Entscheidung), Topic `tank` z. B. `s1:"B"`, Veraltet-Erkennung wie `SENSOR_GASBEE_STALE_MS`, Verbrauchsrate aus dem Promillewert.
  - Eco-Modus: Scanfenster auf den gelernten TankBee-Burst-Takt ausdehnen (wie GasBee).
  - Doku: `firmware/sensorboard/README.md` (neuer Abschnitt TankBee-Format).
- Display:
  - Einstellungen > Sensoren: Frischwasser-Sensor einrichten (Konfigurationsmodus über Flag Bit 3 erkennen, wie beim GasBee-Assistenten), Kalibrier-Assistent leer/voll.
  - Quelle `"B"` im Tank-Widget, Akku-Warnung als Fehlerquelle wie bei der GasBee (`sensor_err_raise`), Texte über `womo_locale`.
  - Handbuch `docs/handbuch/README.md`.

---

## f) Prüfstand-Plan

Konkreter Klebeplan und Messtabelle: [kanistertest.md](kanistertest.md).

**Aufbau:**
- Kunststoffkanister, möglichst gleiches Material und ähnliche Wanddicke wie der Frischwassertank (Wanddicke messen und notieren). Höhe möglichst ≥ 30 cm, um den Hub pro cm sicher zu bestimmen.
- Kupferband-Elektroden nach Abschnitt b (OoP: LEVEL, RL unten, RE oben, SHLD2-Streifen daneben, zweite Lage SHLD1/SHLD2 hinter Isolierband). Breiten und Abstände notieren.
- Erstes TankBee-Platinenmuster. Alternativ FDC1004 auf einem MSOP-10-Adapter am XIAO.
- Firmware: `samples/fdc1004_beispiel` (USB-Log, 1 Messung/s). Für einzelne Versuche das Overlay umstellen (Single-Ended/CAPDAC).
- Messbecher (Liter) und Maßband an der Kanisterwand.

**Versuche und Werte:**

| # | Versuch | Ergebnis / offener Wert |
|---|---|---|
| 1 | Inbetriebnahme: ID lesen, Lastschalter-Enable und VDD mit dem Oszilloskop | Anlaufzeit → `power-on-delay-ms`; Wandlungszeit pro Messung (Enable bis DONE) → `CONFIG_FDC1004_MEAS_TIMEOUT_MS`; I²C-Anstiegszeit → Pull-up-Wert |
| 2 | Kanister leer, 10 min loggen | C_Level(0), C_RL(0), C_RE, Rauschen |
| 3 | Füllen in Schritten (z. B. je 2 cm), jeweils 1 min mitteln | Hub pro cm, Gesamthub über die Höhe → passt die Elektrode in ±15 pF? Linearität, Gain/Offset nach Gl. 3 |
| 4 | Handtest: 5/4/3/2/1/0 cm Abstand wie SNOA925, OoP und Single-Ended vergleichen | Störfestigkeit |
| 5 | Alublech (geerdet und ungeerdet) neben, hinter und vor den Elektroden | Einfluss Metall |
| 6 | Wassertemperatur: kaltes (ca. 10 °C) und warmes (ca. 40 °C) Wasser, Föhn/Kältespray an Elektroden und Platine | Temperaturgang mit und ohne RL/RE-Kompensation, nRF-Temperatur mitloggen |
| 7 | Mit/ohne ESD-Dioden, mit/ohne Koax (0,5 m und 1 m) | Offset, Drift, Rauschen |
| 8 | Kapazität der Schirmelektroden (SHLD1, SHLD2) gegen GND mit LCR-Messgerät | Last am Schirmtreiber < 400 pF? |
| 9 | Strom in der Akkuleitung (Messgerät wie bei der GasBee, Metra Hit 28S) | Ruhestrom mit ausgeschaltetem FDC1004, Strom in den ausgeschalteten FDC1004 über SDA/SCL, mittlerer Strom pro Zyklus |
| 10 | Messrate 100/200/400 S/s vergleichen | Rauschen gegen Zeit/Energie |

Ergebnisse in eine Tabelle mit Datum, Aufbau (Elektrodenmaße, Wand) und Firmwarestand eintragen, danach Elektrodenmaß und Messkonfiguration festlegen.

---

## g) Offene Entscheidungen für den Nutzer

1. **Messverfahren:** OoP (differenziell, störfest, Hub < 15 pF nötig) oder Single-Ended mit CAPDAC-Bereichsumschaltung (großer Bereich, weniger störfest)? Empfehlung: OoP, wenn der Prüfstand einen passenden Hub zeigt.
2. **Elektroden:** eine LEVEL-Elektrode oder zwei Abschnitte (dann ohne RE)? Kupferband oder Flex-Leiterplatte (genauer, laut TI geringerer Fehler)?
3. **Lastschalter:** TPS22919 (Empfehlung), TPS22917 oder P-MOSFET (Basic)?
4. **ESD-Schutz:** TPD1E05U06 (Empfehlung), TECH-PUBLIC-TPD1E01B04 oder ohne?
5. **1-µF-Kondensator:** X7R 0805 (C28323, Bestand prüfen) oder X5R 0603 Basic (C15849)?
6. **Stecker:** JST XH liegend (Empfehlung), stehend oder Federklemme? Belegung wie vorgeschlagen?
7. **Platzierung:** Platine direkt am Tank (Empfehlung) oder abgesetzt mit Kabel?
8. **Kalibrierung:** im TankBee (NVS, wie GasBee) oder im Sensorboard? Leer/Voll-Kalibrierung über Display-Assistent?
9. **Advertising-Format:** Felder und Auflösung (10 fF) so übernehmen? Tankart-Byte für späteren Grauwasser-TankBee?
10. **Quellenvorrang am Sensorboard:** TankBee vor Votronic/Stufensonde oder umgekehrt?
11. **Frost:** Wird der Tank im Winter entleert? Sonst Verhalten bei Eis am Prüfstand (Gefrierschrank) prüfen.
12. **Fahrzeug:** Ist die Tankwand eben und frei, gibt es Metall (Halteband, Rahmen) in der Nähe? Wanddicke an der Klebestelle?
13. **Bezug des ersten Musters:** direkt eigene TankBee-Platine bei JLCPCB oder vorher Prüfstand mit FDC1004 auf Adapter?
14. **Projektstruktur:** Treiber bleibt unter `firmware/tankbee_nrf/drivers/sensor/fdc1004/`; die spätere Anwendung kommt nach `firmware/tankbee_nrf/` (eigene README/CLAUDE.md wie GasBee).

---

## h) Entscheidungen 2026-12-10

Vom Nutzer festgelegt. Gehen den Empfehlungen in den Abschnitten a–g vor.

| # (aus g) | Thema | Entscheidung |
|---|---|---|
| 1 | Messverfahren | ~~Out-of-Phase (OoP)~~ **Geändert 2026-12-25: einzeln gegen GND mit CAPDAC.** OoP war am Kanister am Anschlag. Der Streifen neben LEVEL liegt an GND (J3 Pin 6), SHLD1 bleibt hinter LEVEL, SHLD2 bleibt frei. |
| 2 | Elektroden | **Kupferband, LEVEL in zwei Abschnitten:** unten CIN1, oben CIN3, dazu RL unten an CIN2. **RE entfällt**, Formel mit C_RL(0) statt C_RE (Abschnitt b). CIN4 bleibt ohne Elektrode. Daneben der GND-Streifen, dahinter SHLD1 (bis 2026-12-25: SHLD2 daneben, für OoP). Grund: erwarteter Hub über 60 cm (ca. 30 pF, Rechnung) liegt über ±15 pF, ohne Prüfstand ist die Teilung die sichere Wahl. Die Platine legt CIN1–CIN3 und beide Schirme auf J3, die Aufteilung lässt sich am Kupferband ohne neue Platine ändern. |
| 3 | Lastschalter | **TPS22919DCKR**, auf der Platine **überbrückbar** (siehe unten) |
| 4 | ESD-Schutz | TPD1E05U06 (Empfehlung) |
| 5 | 1-µF-Kondensator | **C15849** (X5R 50 V 0603, Basic) für C2 und C3 (Schaltplannamen ab 2026-12-13), entschieden 2026-12-10 |
| 6 | Stecker | JST XH 6-pol. liegend S6B-XH-A (C157919), Belegung wie Abschnitt c, Pin 4 = CIN3 (LEVEL oben) |
| 7 | Platzierung | **Platine direkt am Tank**, Kupferband über wenige cm Draht an J3 (bis 2026-12-13 J4) |
| 8 | Kalibrierung | **wie GasBee:** leer/voll im NVS des TankBee, geschrieben vom Sensorboard per GATT, nur im Konfigurationsmodus (USB). Bedienung über Assistent am Display. Grund: im Konfigurationsmodus misst der TankBee alle 5 s und sendet jede Sekunde, im Normalbetrieb gäbe es nur alle 5 min neue Werte. Folge: Zum Kalibrieren braucht der TankBee am Tank USB-Versorgung (Powerbank). Kann geändert werden, falls sich das nicht bewährt. |
| 9 | Funkformat | **wie GasBee**, Entwurf aus Abschnitt e mit Tankart-Byte und Promille-Feld. Bytes 4–5 = C_LEVEL unten, 8–9 = C_LEVEL oben, Flag-Bit 5 entfällt. |
| 10 | Quellenvorrang | **Votronic vor TankBee vor Stufensonde.** Der TankBee springt nur ein, wenn Votronic fehlt oder ausfällt. |
| 11 | Frost | kein Thema: Der Tank wird im Winter entleert (sonst nähmen Leitungen Schaden) |
| 12 | Fahrzeug | **Tankwand eben, kein Metall in unmittelbarer Nähe.** **TODO Nutzer:** Wanddicke an der späteren Klebestelle messen (Messschieber an einer Tanköffnung, z. B. Einfüllstutzen oder Revisionsdeckel, sonst Ultraschall-Dickenmesser). Die Platine hängt nicht davon ab, wohl aber der Kapazitätshub und damit die Breite des Kupferbands. |
| 13 | Erstes Muster | **direkt die TankBee-Platine** bei JLCPCB, kein Prüfstand mit Adapter. Die Versuche aus Abschnitt f laufen mit dieser Platine (Kanister oder direkt im Fahrzeug). |
| 14 | Projektstruktur | wie vorgeschlagen |

### Lastschalter überbrückbar (JP1/JP2)

Damit sich mit derselben Platine Betrieb mit und ohne Lastschalter testen lässt:

Bauteilnamen seit dem Umnummerieren im Schaltplan (2026-12-13), **JP1 und JP2 haben dabei die Rollen getauscht:**

- **JP1:** Lötbrücke U1 QOD ↔ FDC_VDD, **im Auslieferungszustand geschlossen** (Leiterbahn auftrennbar).
- **JP2:** Lötbrücke +3.3V (U1 IN) ↔ FDC_VDD (U1 OUT), Bypass, **im Auslieferungszustand offen**.
- Ohne Lastschalter testen: **JP1 auftrennen, dann JP2 zulöten.** In der Firmware `power-gpios` im Devicetree weglassen (FDC1004 dauerhaft an).
- Grund für JP1: Bei ausgeschaltetem TPS22919 zieht QOD den Ausgang über 24 Ω nach GND [TPS22919]. Mit geschlossenem JP2 läge die 3V3-Schiene des XIAO dann über 24 Ω an GND (**Rechnung:** 3,3 V / 24 Ω ≈ 140 mA).
- **QOD offen ist zulässig** (geprüft 2026-12-10, SLVSEN5B Abschnitt 8.3.3: „QOD pin is unused and left floating … no quick output discharge functionality“; Tabelle 2: VOUT bei ON = Low dann „Floating“). JP1 aufgetrennt + JP2 zu ist also ein gültiger Betrieb ohne Kurzschluss. Pinbelegung SC-70-6: 1 IN, 2 GND, 3 ON (darf nicht offen bleiben), 4 NC, 5 QOD, 6 VOUT.

### Offene Punkte (TODO)

- Wanddicke an der Klebestelle messen (Nutzer, Punkt 12)
- Elektrodenmaße (Breite, Abstände, Höhe der Abschnitte, Isolierschicht): am Kupferband festlegen, Platine hängt nicht davon ab
- Erledigt (2026-12-24): GATT-UUIDs, Kalibrierung (leer + aktueller Stand in Promille) und Füllstandsrechnung (Summe beider LEVEL-Abschnitte, linear), siehe `firmware/tankbee_nrf/README.md`. Seit 2026-12-26: Abgleich leer/voll, Abschnitte getrennt gerechnet
- RL-Kompensation: nach den ersten Messungen entscheiden, RL wird gesendet und bei der Kalibrierung mitgespeichert
- Treiber-Beispiel `samples/fdc1004_beispiel/app.overlay` von RE auf LEVEL oben umstellen (Konfiguration ist dieselbe, nur die Bedeutung von CIN3 ändert sich)

---

## i) Elektroden als Leiterplatte (Idee, 2026-12-25)

Spätere Alternative zum Kupferband. **Noch nicht entschieden, erst nach dem Kupferband-Test am echten Tank.** Bis dahin gilt Abschnitt h (Kupferband).

**Grundgedanke:** reiner Elektrodenstreifen ohne Bauteile, Anschluss an J3 der vorhandenen TankBee. Die Elektrodenseite muss plan am Tank kleben, durchgesteckte Pins (XIAO, J3) würden dort stören.

### Kürzen auf die Tankhöhe

- Gekürzt wird nur am oberen Ende (LEVEL oben, CIN3), RL sitzt unten.
- Die Firmware rechnet beide LEVEL-Abschnitte getrennt und setzt gleiche Länge voraus. Werden sie durch das Kürzen ungleich lang, den Anteil `TANK_LOW_SHARE_PERMILLE` anpassen. Danach neu kalibrieren.
- Schnittmarken (z. B. alle 5 cm), an denen das Kupfer nur über schmale Stege weiterläuft (weniger Kurzschlussgefahr durch Grat). Keine V-Nut (schwächt den Streifen). Schnittkante entgraten und versiegeln.

### Optionen

| Option | Vorteile | Nachteile |
|---|---|---|
| A: FR4, ein langer Streifen | einfach, formstabil, sägbar | Länge (Fertigung, Versand, TODO Grenzen prüfen), Luftspalt bei gewölbter Wand, nicht für runde Tanks |
| B: Flex-Leiterplatte | schmiegt sich an, mit der Schere kürzbar, auch für runde Tanks | **Schirmlast viel zu hoch** (siehe unten), vermutlich teurer (TODO Preis), Länge begrenzt |
| C: FR4-Module, z. B. 20 cm | kleine Platinen, Länge über die Anzahl | Verbindungen und Lücken an jedem Stoß |

JLCPCB nennt für Flex max. 234 × 490 mm, an anderer Stelle ca. 250 × 500 mm [JLCFLEX, JLCPANEL]. 60 cm gehen dort nicht am Stück:

- **B1 (Vorschlag):** zwei Flex-Streifen, unten LEVEL unten + RL, oben LEVEL oben. TankBee auf halber Höhe am Stoß, damit beide LEVEL-Anschlüsse kurz sind. Nur RL braucht eine Leitung nach unten. Schirme am Stoß verbinden.
- B2: ein Streifen mit ca. 49 cm, ein Teil der Höhe wird nicht erfasst.
- B3: anderer Fertiger für lange Flex-Leiterplatten (TODO Recherche).

**Schirmlast (Rechnung, Plattenkondensator ohne Randfeld, 13 mm × 600 mm):** FR4 1,6 mm (εr 4,4) ca. 190 pF, Flex 0,05 mm (εr 3,4) ca. 4700 pF. Erlaubt sind 400 pF [DS 5.5]. Eine vollflächige Flex-Leiterplatte mit SHLD1 auf der Rückseite scheidet damit aus.

Vorschlag insgesamt (2026-12-25): **A, FR4 1,6 mm mit 2 Lagen**, vorn LEVEL und GND-Streifen, hinten SHLD1, Anschluss in der Mitte, ohne RL. Bei gewölbter Wand Kupferband mit ca. 1 mm Abstandsschicht.

### Tankformen

- **Rund, stehend:** Flex passt, Pegel bleibt linear zur Höhe.
- **Rund, liegend:** Streifenlänge, Füllhöhe und Volumen sind nicht proportional. Die Firmware bräuchte eine Umrechnung oder mehrere Stützpunkte (heute: leer + ein Referenzstand).
- **Nicht geeignet:** Metalltanks (schirmen das Feld ab). Doppelwandige, geschäumte Tanks vermutlich auch nicht (Wand viel dicker). Sicken, Rippen und Kugelformen ergeben Luftspalte.

### Tankmaterial und Kleber

- Material des eigenen Tanks unbekannt. **Annahme PE:** Stichprobe vom 2026-12-25, alle Festtanks mit genauer Materialangabe sind aus PE (Fusion, Carysan, Aplast, Lilie bei Camping Wagner, Reimo 95 l und 112 l für Ducato).
- Wanddicke wird kaum angegeben. Reimo 112 l (8 kg, 1250 × 290 × 670 mm): grob 3 mm im Mittel (**Rechnung** mit Quaderoberfläche und angenommenen 0,94 g/cm³). Ersetzt die Messung nicht.
- JLCPCB liefert Flex auf Wunsch mit einseitigem Klebeband (3M468, 3M9077, tesa8854) [JLCSTIFF]. Für PE/PP empfiehlt 3M den Kleber 300LSE [300LSE], z. B. 9471LE (0,06 mm) oder 9472LE (0,13 mm). In der JLCPCB-Liste nicht gefunden, daher ohne Kleber bestellen und selbst aufbringen.

### Offene Punkte (TODO)

- Kupferband-Test am echten Tank: Hub pro cm, Streifenbreite, Temperatur. Je LEVEL-Abschnitt höchstens ca. 110 pF (15 pF + CAPDAC 96,875 pF)
- Prüfen, ob sich die Wand bei vollem Tank wölbt
- Klebeprobe: 300LSE auf den gereinigten Tank, Haftung nach einigen Tagen prüfen
- Lagenzahl: Leitungen, die am nassen Bereich vorbeiführen (RL bei B1, CIN3 bei Anschluss unten), müssen geschirmt sein. Vermutlich 4 Lagen, bei Flex dann Biegeradius prüfen
- Last der Schirmtreiber (max. 400 pF je SHLD [DS 5.5]): dünnes Flex-Material erhöht die Kapazität zwischen den Lagen

---

## Quellen

Abgerufen am 2026-12-10, sofern nicht anders angegeben.

| Kürzel | Dokument | URL |
|---|---|---|
| [DS] | TI FDC1004 Datenblatt SNOSCY5C (Rev. C, Oktober 2024) | https://www.ti.com/lit/ds/symlink/fdc1004.pdf |
| [OOP] | TI SNOA925, Capacitive Sensing: Out-of-Phase Liquid Level Technique (Januar 2015) | https://www.ti.com/lit/an/snoa925a/snoa925a.pdf |
| [TIDA] | TI TIDU736A, TIDA-00317 Capacitive-Based Liquid Level Sensing Sensor Reference Design (März 2015) | https://www.ti.com/lit/ug/tidu736a/tidu736a.pdf |
| [SHIELD] | TI SNOA926A, Capacitive Sensing: Ins and Outs of Active Shielding (Februar 2015) | https://www.ti.com/lit/an/snoa926a/snoa926a.pdf |
| [BASICS] | TI SNOA927A, FDC1004: Basics of Capacitive Sensing and Applications (Juni 2021) | https://www.ti.com/lit/an/snoa927a/snoa927a.pdf |
| [TPS22919] | TI TPS22919 Datenblatt SLVSEN5B und Produktseite | https://www.ti.com/lit/ds/symlink/tps22919.pdf, https://www.ti.com/product/TPS22919 |
| [TPS22917] | TI TPS22917 Produktseite (Datenblatt Rev. B) | https://www.ti.com/product/TPS22917 |
| [TPD1E01B04] | TI TPD1E01B04 Produktseite (0,18 pF typ.) | https://www.ti.com/product/TPD1E01B04/part-details/TPD1E01B04DPYR |
| [I2C] | NXP UM10204, I²C-bus specification and user manual (Pull-up-Bemessung, Anstiegszeiten) | https://www.nxp.com/docs/en/user-guide/UM10204.pdf |
| [RG174] | z. B. HUBER+SUHNER RG 174/U Datenblatt, 101 pF/m | https://www.mouser.com/datasheet/3/1498/1/H+S_RG_174_U_EN.PDF |
| [LCSC] | LCSC-Produktseiten (Bestand über die LCSC-Produktdaten), Schema `https://www.lcsc.com/product-detail/<Cxxxx>.html`, z. B. FDC1004DGSR | https://www.lcsc.com/product-detail/C2865994.html |
| [JLC] | JLCPCB-Teilestatus Basic/Extended über den Spiegel jlcsearch (tscircuit), Schema `https://jlcsearch.tscircuit.com/api/search?q=<Cxxxx>` | https://jlcsearch.tscircuit.com/ |
| [XIAO] | Seeed Wiki XIAO nRF52840 (Schaltplan-Links) | https://wiki.seeedstudio.com/XIAO_BLE/ |
| [ZEPHYR] | Board `xiao_ble` in NCS v3.4.1: `zephyr/boards/seeed/xiao_ble/seeed_xiao_connector.dtsi`, `xiao_ble-pinctrl.dtsi` (i2c1 = P0.04 SDA / P0.05 SCL) | lokal `~/ncs/v3.4.1/zephyr`, upstream https://github.com/nrfconnect/sdk-zephyr |
| [JLCFLEX] | JLCPCB Flex PCB Capabilities (2026-12-25, über Suchergebnis) | https://jlcpcb.com/capabilities/flex-pcb-capabilities |
| [JLCPANEL] | JLCPCB Design Guidelines for Flex PCB Panels (2026-12-25, über Suchergebnis) | https://jlcpcb.com/blog/design-guidelines-flex-pcb-panels |
| [JLCSTIFF] | JLCPCB FPC Stiffener & EMI Guide (2026-12-25, über Suchergebnis) | https://jlcpcb.com/help/article/fpc-stiffener-emi-guide |
| [300LSE] | 3M High Strength Acrylic Adhesive 300LSE (2026-12-25, über Suchergebnis) | https://multimedia.3m.com/mws/media/1371387O/3m-high-strength-acrylic-adhesive-300lse.pdf |
| [KICAD] | KiCad-Symbolbibliotheken `Power_Management` (TPS22917DBV, TPS22919DCK), `Sensor_Proximity` (FDC1004) | lokal `/usr/share/kicad/symbols/` |

Nicht verifiziert: JLCPCB-Bestand der Teile (nur über den Spiegel jlcsearch, kann veraltet sein), Pull-ups auf dem XIAO an D4/D5, Pinbelegung/Polarität im Datenblatt der Molex-/JST-Teile (nur LCSC-Angaben), RG174-Werte anderer Hersteller.

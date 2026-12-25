---
tags: [tankbee, test]
---
# TankBee – Kupferband-Test am Kanister

Stand: 2026-12-25, erste Messreihe ohne Schirme gemessen (siehe Messwerte), Aufbau mit Schirm und Handtest offen. Grundlagen: [Recherche](recherche.md) Abschnitte b und f, Aufbau am späteren Tank: [tankbee_elektroden.svg](img/tankbee_elektroden.svg).

**Ziel:** Hub pro cm, Linearität und Störfestigkeit bestimmen, daraus die Streifenbreite für den echten Tank festlegen.

## Aufbau

![Aufbau am Testkanister](img/kanistertest_aufbau.png)

Vektorfassung: [kanistertest_aufbau.svg](img/kanistertest_aufbau.svg).

| Größe | Wert |
|---|---|
| Kanister | 30 × 25 × 15 cm (H × B × T), Ecken abgeschrägt, 10 l Wasser |
| Klebefläche | eine Schräge, 60 mm breit (einzige Fläche, die von oben bis unten gerade ist) |
| Material Kanister | milchig durchscheinend, Prägung „PER“ (vermutlich Herstellername). TODO: Zahl im Recycling-Dreieck ablesen |
| Wanddicke | 2,5–3 mm, nur am Einfüllstutzen messbar. An der Schräge evtl. dünner (TODO: leeren Kanister wiegen, ca. 300 g je mm, **Rechnung**) |
| Breite Kupferband b | 13 mm |
| Lücke a | 6 mm (TI: ¼ bis ½ von b = 3,25–6,5 mm) |
| Isolierschicht | dünne Paketfolie, ca. 0,07 mm (**Rechnung** aus 460 pF CIN1–SHLD1). Für SHLD1 zu dünn, siehe Messwerte |
| Firmwarestand | Testmodus 2026-12-24 (Out-of-Phase), Messreihe mit Diagnose-Version (einzeln gegen GND, CAPDAC mit Bereichssuche, [Patch und Protokolle](messungen/2026-12-25/README.md)) |

**Ohne RL:** Vier Streifen zu 13 mm lassen auf 60 mm nur je 2,7 mm Lücke (**Rechnung**), zu wenig nach TI. Deshalb nur ein Paar LEVEL + SHLD2 wie in SNOA925 Bild 5. Die Firmware nutzt RL bisher nicht zur Berechnung. CIN2 bleibt offen, der RL-Wert im Log ist dann ohne Bedeutung. RL ließe sich später als zweites Paar auf einer anderen Schräge testen.

### Lage 1, direkt auf dem Kanister

„Von links“ = ab linker Kante der Schräge, von außen gesehen. Höhe 0 = Unterkante der Streifen, ca. 2 cm über dem Boden (tatsächliches Maß notieren).

| Streifen | von links | Höhe | J3 |
|---|---|---|---|
| SHLD2 | 14–27 mm | 0–240 mm | 5 |
| LEVEL unten (CIN1) | 33–46 mm | 0–118 mm | 2 |
| LEVEL oben (CIN3) | 33–46 mm | 122–240 mm | 4 |

### Laschen für den Anschluss

Abgriff in der Mitte (ca. 12 cm Höhe), damit alle Drähte kurz bleiben. Laschen ca. 5 mm breit und 10 mm lang, beim Zuschneiden gleich mit ausschneiden (aufgeklebtes Band hat oft schlechten Kontakt).

| Lasche | Seite | Höhe (Mitte) |
|---|---|---|
| CIN3, unteres Ende von LEVEL oben | rechts | ca. 132 mm |
| SHLD1 (Lage 2) | rechts | ca. 120 mm, auf Höhe des Spalts |
| CIN1, oberes Ende von LEVEL unten | rechts | ca. 108 mm |
| SHLD2, Lage 1 und Lage 2 übereinander | links | ca. 120 mm |

### Isolierschicht und Lage 2

> **Achtung:** SHLD1 nicht nur mit Paketfolie auf LEVEL kleben. Gemessen wurden so ca. 885 pF Last am Schirmtreiber (erlaubt 400 pF). SHLD1 braucht ca. 1 mm Abstand, z. B. Schaumstoff-Montageband (Vorschlag, noch nicht getestet).

- Paketfolie lückenlos und blasenfrei über Lage 1, ringsum überstehend. Vorher Kanten des Kupferbands glatt streichen.
- Lage 2 deckungsgleich darüber, beide Streifen 0–240 mm: SHLD2 über SHLD2 (J3 Pin 5), SHLD1 über beiden LEVEL-Hälften (J3 Pin 1).
- Die äußeren ca. 5 mm der Laschen bleiben zum Löten frei von Folie.
- Zuletzt alles mit Paketfolie abdecken, Lötstellen nach dem Prüfen ebenfalls.
- Bandbedarf ca. 1 m (**Rechnung**).

### Herkunft der Angaben

- Schichtaufbau und Symmetrie: [TI SNOA925](https://www.ti.com/lit/an/snoa925a/snoa925a.pdf), S. 7 Bild 5/6, Anordnung S. 8 Bild 8, Versuch mit handgeschnittenem Kupferband S. 10.
- Lücke ¼ bis ½ der Elektrodenbreite: [TI TIDU736A](https://www.ti.com/lit/ug/tidu736a/tidu736a.pdf) (TIDA-00317), S. 10 Kapitel 4.4.
- Eigene Festlegung, nicht von TI: Teilung in LEVEL unten/oben, Abgriff in der Mitte und die Maße in mm.

### Anschluss

- Platine rechts neben den Streifen auf halber Höhe, 1–2 cm Schaumstoff darunter. Das USB-Kabel darf lang sein.
- Drähte wenige cm lang (Richtwert unter 10 cm), CIN-Drähte gleich lang, voneinander fernhalten und festkleben.
- Nur außen auf den Laschen löten, nicht auf den Streifen: Eine Lötstelle unter SHLD1 kann die Paketfolie durchstechen. Zügig löten, sonst schmilzt der Kunststoff.
- SHLD2: beide Laschen links zusammenlöten, Draht über der Deckfolie nach rechts führen.
- Falls doch längere Leitungen nötig sind (z. B. 200 mm): CIN1 und CIN3 je als dünnes Koax, Schirm nur an der Platine an SHLD1 (J3 Pin 1), nicht an GND, am Kupferband offen. Belastung ca. 40 pF bei 2 × 0,2 m RG174 (**Rechnung**, 101 pF/m), erlaubt sind 400 pF je Schirmtreiber.
- J3 Pin 3 (CIN2) und Pin 6 (GND) bleiben frei.
- [ ] Multimeter vor dem Anschließen: kein Kontakt zwischen SHLD1, SHLD2, CIN1 und CIN3
- [ ] Multimeter: beide SHLD2-Streifen verbunden

## Ablauf

1. Kanister leeren, Höhenskala ankleben (0 = Unterkante der Streifen).
2. Testmodus-Image, USB anstecken, `tools/tankbee-monitor.sh` starten (alle 5 s ein Wert).
3. Leer 10 min mitlaufen lassen.
4. In 2-cm-Schritten füllen, je 1 min warten, Werte eintragen.
5. Voll: Hand auf 5/4/3/2/1/0 cm annähern, von hinten auf die Schirme und seitlich.

## Messwerte

### Vorversuche (Out-of-Phase, Testmodus-Image)

LEVEL unten und oben standen bei 10 l und bei 17,8 cm am Anschlag (16 000 fF), auch ohne SHLD1, ohne SHLD2 und mit CIN3 allein. Ohne Elektroden normal: 1 863 / 2 036 / 2 530 fF (CIN1/2/3). Kein Durchgang zwischen den Elektroden.

Multimeter bei abgestecktem J3, alle Streifen geklebt: CIN1–SHLD1 460 pF, CIN3–SHLD1 425 pF, SHLD1–SHLD2 80 pF, CIN1/CIN3–SHLD2 80/70 pF (großteils über SHLD1).

### Messreihe 1 (einzeln gegen GND, nur CIN1 und CIN3 angeschlossen)

2026-12-25, beim Ablassen. Höhe **ab Kanisterboden**, Streifen beginnen bei 2 cm (±2 mm), Spalt bei 13,5–14 cm. SHLD1-Streifen entfernt, SHLD2-Streifen geklebt, aber nicht angeschlossen. Offene Eingänge: ca. 3,5–4 pF.

| Höhe ab Boden (cm) | LEVEL unten (fF) | LEVEL oben (fF) | Summe (pF) | Wartezeit nach dem Ablassen |
|---|---|---|---|---|
| 17,8 | 23 560 | 17 496 | 41,06 | stand länger |
| 11,7 | 23 035 | 11 397 | 34,43 | ca. 12 min |
| 8,0 | 19 470 | 10 605 | 30,08 | ca. 12 min |
| 5,0 | 16 080 | 10 102 | 26,18 | ca. 6 min |
| leer | 10 326 | 9 019 | 19,35 | ca. 5 min, sinkt noch |

Zum Ausleeren wurde der Kanister bewegt.

### Handtest (voll)

| Abstand (cm) | LEVEL unten (fF) | LEVEL oben (fF) | Richtung |
|---|---|---|---|
| ohne Hand | | | |
| 5 | | | |
| 4 | | | |
| 3 | | | |
| 2 | | | |
| 1 | | | |
| 0 | | | |

## Auswertung

### Messreihe 1

- **Empfindlichkeit:** im Mittel 1,16 pF/cm (Summe, 17,8 → 5 cm, **Rechnung**), mehr als doppelt so viel wie der TI-Vergleichswert.
- **Linearität zwischen 5 und 17,8 cm:** Abweichung von der Geraden höchstens 0,46 pF ≈ 4 mm.
- **Leerwert liegt nicht auf der Geraden:** erwartet ca. 22,7 pF, gemessen 19,35 pF. Vermutung: Ohne zusammenhängendes Wasser fehlt dessen Kopplung zur Umgebung. Ein Abgleich „ganz leer/voll“ würde bei 5 cm ca. 31 % statt 19 % anzeigen (**Rechnung**, bezogen auf 2–17,8 cm). Leerabgleich deshalb besser mit Wasser an der Streifen-Unterkante.
- **Wasserfilm:** Nach dem Ablassen sinken die Werte minutenlang weiter, bei 11,7 cm ca. 1 pF in 8 min (LEVEL oben).
- **Messart:** Out-of-Phase (±15 pF) reicht mit diesen Streifen nicht. Einzeln gegen GND mit CAPDAC reicht der Bereich.
- **Offen:** Messreihe mit SHLD1 auf ca. 1 mm Abstand und Gegenelektrode an GND, Handtest.

### Vorüberlegungen vor der Messung

- **Messbereich:** Jeder LEVEL-Abschnitt muss unter 15 pF bleiben. Vergleich: TI maß 507 fF/cm bei 2 mm Wand (TIDA-00317, andere Elektroden), das wären hier ca. 6 pF pro Abschnitt (**Rechnung**).
- **Übertragung auf den echten Tank:** Abschnitte dort ca. 30 cm. Der Hub muss deshalb unter ca. 0,5 pF/cm bleiben (**Rechnung:** 15 pF / 30 cm, ohne Leerwert und Reserve). Sonst schmalere Streifen. Gilt nur bei ähnlicher Wanddicke.
- **Linearität:** gleichmäßiger Anstieg, kleiner Knick am Übergang bei ca. 12 cm ist zu erwarten.


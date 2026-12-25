---
tags: [tankbee, test]
---
# TankBee – Kupferband-Test am Kanister

Stand: 2026-12-25. Messreihe 1 ohne Schirme und Handtest mit Schirm gemessen, Messreihe 2 (Füllkurve mit Schirm) gemessen. **Messverfahren: einzeln gegen GND mit CAPDAC** statt Out-of-Phase, Begründung unter Auswertung. Grundlagen: [Recherche](recherche.md) Abschnitte b und f, Aufbau am späteren Tank: [tankbee_elektroden.svg](img/tankbee_elektroden.svg).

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
| Isolierschicht LEVEL–SHLD1 | ca. 1 mm Gummi-Klebeschicht, Material unbekannt. Vorher Paketfolie, ca. 0,07 mm (**Rechnung** aus 460 pF CIN1–SHLD1), zu dünn |
| Abdeckung außen | Paketfolie über Lage 2 |
| Firmwarestand | Vorversuche Testmodus 2026-12-24 (Out-of-Phase), Messreihen und Handtest mit Diagnose-Version (einzeln gegen GND, CAPDAC mit Bereichssuche, [Patch und Protokolle](messungen/2026-12-25/README.md)) |

**Ohne RL:** Vier Streifen zu 13 mm lassen auf 60 mm nur je 2,7 mm Lücke (**Rechnung**), zu wenig nach TI. Deshalb nur ein Paar aus LEVEL und Gegenelektrode, angeordnet wie in SNOA925 Bild 5. Die Firmware nutzt RL bisher nicht zur Berechnung. CIN2 bleibt offen, der RL-Wert im Log ist dann ohne Bedeutung. RL ließe sich später als zweites Paar auf einer anderen Schräge testen.

### Lage 1, direkt auf dem Kanister

„Von links“ = ab linker Kante der Schräge, von außen gesehen. Höhe 0 = Unterkante der Streifen, ca. 2 cm über dem Boden (tatsächliches Maß notieren).

| Streifen | von links | Höhe | J3 |
|---|---|---|---|
| GND (Gegenelektrode) | 14–27 mm | 0–240 mm | 6 |
| LEVEL unten (CIN1) | 33–46 mm | 0–118 mm | 2 |
| LEVEL oben (CIN3) | 33–46 mm | 122–240 mm | 4 |

### Laschen für den Anschluss

Abgriff in der Mitte (ca. 12 cm Höhe), damit alle Drähte kurz bleiben. Laschen ca. 5 mm breit und 10 mm lang, beim Zuschneiden gleich mit ausschneiden (aufgeklebtes Band hat oft schlechten Kontakt).

| Lasche | Seite | Höhe (Mitte) |
|---|---|---|
| CIN3, unteres Ende von LEVEL oben | rechts | ca. 132 mm |
| SHLD1 (Lage 2) | rechts | ca. 120 mm, auf Höhe des Spalts |
| CIN1, oberes Ende von LEVEL unten | rechts | ca. 108 mm |
| GND, Lage 1 und Lage 2 übereinander | links | ca. 120 mm |

### Isolierschicht und Lage 2

> **Achtung:** SHLD1 nicht nur mit Paketfolie auf LEVEL kleben. Gemessen wurden so ca. 885 pF Last am Schirmtreiber (erlaubt 400 pF). Mit ca. 1 mm Abstand funktioniert die Messung (siehe Handtest), die Last wurde dabei nicht nachgemessen.
> SHLD1 gehört an J3 Pin 1, **nicht an GND**: An GND steigt die Summe von 47 auf 83 pF.

- Abstandsschicht (ca. 1 mm) lückenlos und blasenfrei über Lage 1, ringsum überstehend. Vorher Kanten des Kupferbands glatt streichen.
- Lage 2 deckungsgleich darüber, beide Streifen 0–240 mm: GND über GND (J3 Pin 6), SHLD1 über beiden LEVEL-Hälften (J3 Pin 1).
- Die äußeren ca. 5 mm der Laschen bleiben zum Löten frei von Folie.
- Zuletzt alles mit Paketfolie abdecken, Lötstellen nach dem Prüfen ebenfalls. **Kein blankes Kupfer offen lassen**, Berühren verfälscht die Messung um mehrere Zentimeter.
- Bandbedarf ca. 1 m (**Rechnung**).

### Herkunft der Angaben

- Schichtaufbau und Symmetrie: [TI SNOA925](https://www.ti.com/lit/an/snoa925a/snoa925a.pdf), S. 7 Bild 5/6, Anordnung S. 8 Bild 8, Versuch mit handgeschnittenem Kupferband S. 10.
- Lücke ¼ bis ½ der Elektrodenbreite: [TI TIDU736A](https://www.ti.com/lit/ug/tidu736a/tidu736a.pdf) (TIDA-00317), S. 10 Kapitel 4.4.
- Eigene Festlegung, nicht von TI: Teilung in LEVEL unten/oben, Abgriff in der Mitte und die Maße in mm.

### Anschluss

- Platine rechts neben den Streifen auf halber Höhe, 1–2 cm Schaumstoff darunter. Das USB-Kabel darf lang sein.
- Drähte wenige cm lang (Richtwert unter 10 cm), CIN-Drähte gleich lang, voneinander fernhalten und festkleben.
- Nur außen auf den Laschen löten, nicht auf den Streifen: Eine Lötstelle unter SHLD1 kann die Paketfolie durchstechen. Zügig löten, sonst schmilzt der Kunststoff.
- GND-Streifen: beide Laschen links zusammenlöten, Draht über der Deckfolie nach rechts führen.
- Falls doch längere Leitungen nötig sind (z. B. 200 mm): CIN1 und CIN3 je als dünnes Koax, Schirm nur an der Platine an SHLD1 (J3 Pin 1), nicht an GND, am Kupferband offen. Belastung ca. 40 pF bei 2 × 0,2 m RG174 (**Rechnung**, 101 pF/m), erlaubt sind 400 pF je Schirmtreiber.
- J3 Pin 3 (CIN2) und Pin 5 (SHLD2) bleiben frei. SHLD2 ist bei CAPDAC-Messung laut Datenblatt offen (Recherche Abschnitt a).
- [ ] Multimeter vor dem Anschließen: kein Kontakt zwischen SHLD1, GND, CIN1 und CIN3
- [ ] Multimeter: beide GND-Streifen verbunden

## Ablauf

1. Kanister leeren, Höhenskala ankleben (0 = Unterkante der Streifen).
2. Testmodus-Image, USB anstecken, `tools/tankbee-monitor.sh` starten (alle 5 s ein Wert).
3. Leer 10 min mitlaufen lassen.
4. Füllkurve: Kanister auf eine Waage stellen (hier GasBee an USB, alle 5 s ein Wert) und langsam ablassen. Höhe aus dem Gewicht rechnen.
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

### Messreihe 2 (mit Schirm, Ablauf auf der Waage)

2026-12-25, 21:36–23:00, SHLD1 an J3 Pin 1, Gegenelektrode an GND, Paketfolie außen. Kanister auf GasBee-Waage, Ablauf anfangs kurz ca. 270, dann ca. 175 bis unter 90 ml/min. Höhe ab Kanisterboden, aus dem Gewicht zwischen fünf abgelesenen Höhen gerechnet:

| Höhe (cm) | 29,4 | 16,0 | 14,0 | 12,0 | 5,0 (Ende) |
|---|---|---|---|---|---|
| Waage brutto (g) | 21 180 | 16 520 | 15 860 | 15 170 | 12 540 |

Nicht verwendet: Ablesung „6,5 cm“ bei 13 450 g. Nach dem Gewicht waren es ca. 7,4 cm, zwischen 6,5 und 5 cm ergäben sich sonst 607 statt 330–376 g/cm. Gegenprobe „28,0 cm“: gerechnet 28,2 cm.

| Höhe (cm) | LEVEL unten (pF) | LEVEL oben (pF) | Summe (pF) |
|---|---|---|---|
| 26–29 | 21,81 | 25,74 | 47,55 |
| 25 | 21,81 | 25,72 | 47,54 |
| 24 | 21,80 | 25,07 | 46,88 |
| 22 | 21,75 | 22,24 | 43,99 |
| 20 | 21,67 | 18,52 | 40,19 |
| 18 | 21,59 | 15,23 | 36,82 |
| 16 | 21,51 | 12,42 | 33,93 |
| 14 | 21,42 | 9,90 | 31,32 |
| 13 | 21,30 | 9,11 | 30,41 |
| 12 | 20,53 | 8,89 | 29,41 |
| 10 | 18,74 | 8,71 | 27,45 |
| 8 | 16,57 | 8,59 | 25,16 |
| 6 | 14,50 | 8,48 | 22,97 |
| 5 (nach 8 min Stillstand) | 13,22 | 8,38 | 21,61 |

### Handtest (Kanister voll, 29,4 cm ab Boden, Wasser über den Streifen)

Mittel aus je 3–4 Messungen. Änderung in mm mit 1,16 pF/cm aus Messreihe 1 (**Rechnung**). In Messreihe 2 lag die Steigung je nach Streifen bei 1,0–1,6 pF/cm, die Größenordnung bleibt.

| Hand | Summe | Änderung | ungefähr | Außenseite |
|---|---|---|---|---|
| ohne | 47,37 pF | – | – | blankes Kupfer |
| 5 cm dahinter | 47,40 pF | +0,02 pF | 0,2 mm | blankes Kupfer |
| 1 cm dahinter | 47,56 pF | +0,19 pF | 1,6 mm | blankes Kupfer |
| liegt auf dem Kupfer | 52,68 pF | +5,30 pF | 46 mm | blankes Kupfer |
| seitlich am Kanister | 47,41 pF | +0,03 pF | 0,3 mm | blankes Kupfer |
| ohne | 47,55 pF | – | – | Paketfolie |
| flach auf der Folie | 48,16 pF | +0,62 pF | 5 mm | Paketfolie |

Vergleich mit falsch angeschlossenem Schirm (SHLD1 an GND, SHLD2 offen): CIN1 40,0 pF, CIN3 43,0 pF.

## Auswertung

### Messreihe 1

- **Empfindlichkeit:** im Mittel 1,16 pF/cm (Summe, 17,8 → 5 cm, **Rechnung**), mehr als doppelt so viel wie der TI-Vergleichswert.
- **Linearität zwischen 5 und 17,8 cm:** Abweichung von der Geraden höchstens 0,46 pF ≈ 4 mm.
- **Leerwert liegt nicht auf der Geraden:** erwartet ca. 22,7 pF, gemessen 19,35 pF. Vermutung: Ohne zusammenhängendes Wasser fehlt dessen Kopplung zur Umgebung. Ein Abgleich „ganz leer/voll“ würde bei 5 cm ca. 31 % statt 19 % anzeigen (**Rechnung**, bezogen auf 2–17,8 cm). Leerabgleich deshalb besser mit Wasser an der Streifen-Unterkante.
- **Wasserfilm:** Nach dem Ablassen sinken die Werte minutenlang weiter, bei 11,7 cm ca. 1 pF in 8 min (LEVEL oben).
- **Messart:** Out-of-Phase (±15 pF) reicht mit diesen Streifen nicht. Einzeln gegen GND mit CAPDAC reicht der Bereich.
- **CAPDAC-Umschaltung:** Beim Wechsel zwischen Stufe 0 und 3 springt der Wert um ca. 55 fF (Log `09`, 20:03), das sind etwa 0,5 mm.

### Messreihe 2

- **Die beiden Streifen sind unterschiedlich empfindlich:** LEVEL oben ca. 1,6 pF/cm (15–25 cm), LEVEL unten ca. 1,0 pF/cm (5–12 cm). Ursache unbekannt (TODO: Klebung, Luftspalte, Wanddicke und Streifenbreite oben und unten vergleichen).
- **Folge für die Kalibrierung:** Die Firmware rechnet linear mit der Summe. Bei Abgleich mit 5 cm und voll läge die Anzeige in der Mitte ca. 1,5–2 cm zu tief (**Rechnung**).
- **Vorschlag, noch nicht umgesetzt:** jeden Streifen einzeln zwischen seinem Leer- und Vollwert rechnen und nach Länge gewichten. Mit denselben Messwerten bleiben im Mittel höchstens ca. 8 mm Fehler, einzelne Messungen bis 14 mm (**Rechnung**, nachträglich an derselben Messreihe). Braucht den Abgleich bei ganz voll, ein Teilstand reicht nicht.
- **Oberkante der Streifen:** Der Knick liegt bei ca. 24,5 cm statt der geplanten 26 cm. TODO: nachmessen.
- **Übergang:** Zwischen 12 und 14 cm wird die Kurve flacher (ca. 1 pF/cm), aber ohne Sprung.
- **Wasserfilm:** Beim langsamen Ablassen klein, nach dem Stillstand sank die Summe in 8 min nur um ca. 0,15 pF (1–2 mm).
- **CAPDAC-Wechsel:** drei Umschaltungen, Sprünge von 0,06 bis 0,13 pF einschließlich der normalen Änderung (höchstens ca. 1 mm).
- **Nicht gemessen:** Bereich unter 5 cm und Leerwert für diesen Aufbau.

### Handtest und Messverfahren

- **Entscheidung 2026-12-25: einzeln gegen GND mit CAPDAC.** Out-of-Phase ist mit diesen Streifen am Anschlag. Am echten Tank wären es rund 30–50 pF Hub je Abschnitt (**Rechnung:** 30 cm × 1,0–1,6 pF/cm), erlaubt sind 15 pF.
- Der befürchtete Nachteil (Hand koppelt über das Wasser ein) zeigte sich bei vollem Kanister nicht.
- Außen isolieren reicht, dauerhaft anliegen darf nichts.
- **Offen:** Handtest bei teilgefülltem Kanister, Metall in der Nähe, Temperatur, echte Tankwand.

### Vorüberlegungen vor der Messung (für Out-of-Phase, überholt)

- **Messbereich:** Jeder LEVEL-Abschnitt muss unter 15 pF bleiben. Vergleich: TI maß 507 fF/cm bei 2 mm Wand (TIDA-00317, andere Elektroden), das wären hier ca. 6 pF pro Abschnitt (**Rechnung**).
- **Übertragung auf den echten Tank:** Abschnitte dort ca. 30 cm. Der Hub muss deshalb unter ca. 0,5 pF/cm bleiben (**Rechnung:** 15 pF / 30 cm, ohne Leerwert und Reserve). Sonst schmalere Streifen. Gilt nur bei ähnlicher Wanddicke.
- **Linearität:** gleichmäßiger Anstieg, kleiner Knick am Übergang bei ca. 12 cm ist zu erwarten.


---
tags: [tankbee, test]
---
# TankBee – Kupferband-Test am Kanister

Stand: 2026-12-27, **Kalibrierung zurückgestellt**, weil das System ins Wohnmobil umgezogen ist. Aufbau 1 ist fertig gemessen, dabei fiel ein Firmware-Fehler beim CAPDAC-Wechsel auf (Messreihe 3). Aufbau 2 ist geklebt und hat nur den Leerabgleich ([Stand und Fortsetzung](#aufbau-2-stand-und-fortsetzung)). Messreihe 1 ohne Schirme und Handtest mit Schirm gemessen, Messreihe 2 (Füllkurve mit Schirm) gemessen. **Messverfahren: einzeln gegen GND mit CAPDAC** statt Out-of-Phase, Begründung unter Auswertung. Grundlagen: [Recherche](recherche.md) Abschnitte b und f, Aufbau am späteren Tank: [tankbee_elektroden.svg](img/tankbee_elektroden.svg).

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
| Gerade Fläche | 1–28 cm ab Kanisterboden, darunter und darüber je ca. 1 cm Bogen |
| Breite Kupferband b | 13 mm |
| Lücke a | 6 mm (TI: ¼ bis ½ von b = 3,25–6,5 mm) |
| Isolierschicht LEVEL–SHLD1, Aufbau 2 | Moosgummi 1,5 mm, 2 Bahnen zu 30 mm, Widerstand nicht messbar |
| Isolierschicht LEVEL–SHLD1, Aufbau 1 | ca. 1 mm Gummi-Klebeschicht, Material unbekannt. Vorher Paketfolie, ca. 0,07 mm (**Rechnung** aus 460 pF CIN1–SHLD1), zu dünn |
| Abdeckung außen | Paketfolie über Lage 2 |
| Firmwarestand | Vorversuche Testmodus 2026-12-24 (Out-of-Phase), Messreihen und Handtest mit Diagnose-Version (einzeln gegen GND, CAPDAC mit Bereichssuche, [Patch und Protokolle](messungen/2026-12-25/README.md)) |

**Ohne RL:** Vier Streifen zu 13 mm lassen auf 60 mm nur je 2,7 mm Lücke (**Rechnung**), zu wenig nach TI. Deshalb nur ein Paar aus LEVEL und Gegenelektrode, angeordnet wie in SNOA925 Bild 5. Die Firmware nutzt RL bisher nicht zur Berechnung. CIN2 bleibt offen, der RL-Wert im Log ist dann ohne Bedeutung. RL ließe sich später als zweites Paar auf einer anderen Schräge testen.

### Maße von Aufbau 1 und Aufbau 2

Höhen ab Kanisterboden. Die Messreihen 1 bis 3 und der Handtest gehören zu Aufbau 1.

| | Aufbau 1 (nachgemessen 2026-12-26) | Aufbau 2 (geklebt 2026-12-26) |
|---|---|---|
| Streifen gesamt | 2,5–25,5 cm | **1,5–28,4 cm gemessen**, geplant 1,0–27,7 cm (267 mm) |
| LEVEL unten | geplant 118 mm | geplant 131,5 mm |
| Spalt | geplant 4 mm | Mitte bei 15 cm gemessen, geplant 4 mm |
| LEVEL oben | geplant 118 mm | geplant 131,5 mm |

Beide LEVEL-Hälften müssen gleich lang sein, so rechnet die Firmware. Streifen am Stück aufkleben, von beiden Enden 131,5 mm anzeichnen und die 4 mm dazwischen herausnehmen. Bei Aufbau 2 sind 1,5 cm = 0 % und 28,4 cm = 100 %. Die Mitte des Spalts liegt bei 15 cm, beide Hälften sind also gleich lang.

### Lage 1, direkt auf dem Kanister

Maße von Aufbau 2, Höhe 0 = Unterkante der Streifen.

„Von links“ = ab linker Kante der Schräge, von außen gesehen.

| Streifen | von links | Höhe | J3 |
|---|---|---|---|
| GND (Gegenelektrode) | 14–27 mm | 0–267 mm | 6 |
| LEVEL unten (CIN1) | 33–46 mm | 0–131,5 mm | 2 |
| LEVEL oben (CIN3) | 33–46 mm | 135,5–267 mm | 4 |

### Laschen für den Anschluss

Abgriff in der Mitte (ca. 13 cm Höhe), damit alle Drähte kurz bleiben. Laschen ca. 5 mm breit und 10 mm lang, beim Zuschneiden gleich mit ausschneiden (aufgeklebtes Band hat oft schlechten Kontakt).

| Lasche | Seite | Höhe (Mitte) |
|---|---|---|
| CIN3, unteres Ende von LEVEL oben | rechts | ca. 145 mm |
| SHLD1 (Lage 2) | rechts | ca. 133 mm, auf Höhe des Spalts |
| CIN1, oberes Ende von LEVEL unten | rechts | ca. 122 mm |
| GND, Lage 1 und Lage 2 übereinander | links | ca. 133 mm |

### Isolierschicht und Lage 2

> **Achtung:** SHLD1 nicht nur mit Paketfolie auf LEVEL kleben. Gemessen wurden so ca. 885 pF Last am Schirmtreiber (erlaubt 400 pF). Mit ca. 1 mm Abstand funktioniert die Messung (siehe Handtest), die Last wurde dabei nicht nachgemessen.
> SHLD1 gehört an J3 Pin 1, **nicht an GND**: An GND steigt die Summe von 47 auf 83 pF.

- Abstandsschicht (Moosgummi, Bahn 1 von 0–30 mm, Bahn 2 von 30–60 mm ab linker Kante, ohne Zug aufkleben) lückenlos und blasenfrei über Lage 1, ringsum überstehend. Vorher Kanten des Kupferbands glatt streichen.
- Lage 2 deckungsgleich darüber, beide Streifen 0–267 mm: GND über GND (J3 Pin 6), SHLD1 über beiden LEVEL-Hälften (J3 Pin 1).
- Die äußeren ca. 5 mm der Laschen bleiben zum Löten frei von Folie.
- Zuletzt alles mit Paketfolie abdecken, Lötstellen nach dem Prüfen ebenfalls. **Kein blankes Kupfer offen lassen**, Berühren verfälscht die Messung um mehrere Zentimeter.
- Bandbedarf ca. 1,1 m (**Rechnung**: 4 × 27 cm, dazu die Laschen).
- Kontrolle bei abgezogenem J3: SHLD1 gegen beide LEVEL-Streifen zusammen unter 400 pF.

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

### Messreihe 3 (Kalibrierung und Kontrolle, neue Firmware)

2026-12-26, Aufbau 1, Firmware mit getrennter Streifenrechnung, CAPDAC in 8er-Schritten. Leerabgleich bei 2,5 cm, Vollabgleich bei 29 cm (Oberkante 25,5 cm). Dazwischen wurde J3 abgezogen und der Kanister bewegt. Höhen abgelesen, Werte nach Wartezeit, [Protokolle](messungen/2026-12-26/README.md).

| Höhe (cm) | Waage (g) | LEVEL unten (fF) | Stufe | LEVEL oben (fF) | Stufe | Anzeige | Wartezeit |
|---|---|---|---|---|---|---|---|
| 2,5 (Abgleich) | – | 8 150 | 0 | 7 228 | 0 | 0 % | ca. 3 h |
| 29 (Abgleich) | – | 19 679 | 8 | 23 511 | 8 | 100 % | 4 min |
| 19,6–19,7 | – | 19 548 | 8 | 14 526 | 8 | 71,9 % = 19,0 cm | 33 min |
| 17,7 | 16 810 | 19 406 | 8 | 10 292 | 8 | 58,2 % = 15,9 cm | 9 min |
| 14,0 | 15 820 | 19 264 | 8 | 8 487 | 0 | 52,1 % = 14,5 cm | 3 h |
| 10,0 | 14 390 | 15 256 | 8 | 7 652 | 0 | 32,1 % = 9,9 cm | 24 min |
| 4,6, vor dem Stufenwechsel | 12 540 | 10 018 | 8 | 7 406 | 0 | 8,6 % = 4,5 cm | 4 min |
| 4,6, nach dem Stufenwechsel | 12 540 | 11 607 | 0 | 7 388 | 0 | 15,5 % = 6,1 cm | 31 min |

Nach dem Gewicht (Vergleich mit Messreihe 2) waren es bei „17,7 cm“ eher ca. 17,0 cm.

### Aufbau 2: Stand und Fortsetzung

Leerabgleich am 2026-12-27 um 00:06 Uhr bei 1,5 cm, Firmware mit 3er-Schritten, [Protokoll](messungen/2026-12-26/README.md).

| Zeitpunkt | LEVEL unten (fF) | LEVEL oben (fF) | Stufen |
|---|---|---|---|
| 26.12., 22:05, kurz nach dem Absenken | 10 317 | 7 545 | 0 / 0 |
| 26.12., 23:27 | 7 712 | 7 417 | 0 / 0 |
| 27.12., 00:06, **Leerabgleich** | 7 626 | 7 499 | 3 / 6 |
| 27.12., 09:58 | 7 539 | 7 499 | 3 / 6 |

- Über Nacht sank LEVEL unten um 87 fF (unter 1 mm), LEVEL oben blieb gleich, kein Stufenwechsel. Der Wasserfilm brauchte nach dem Absenken rund 2 h, bis der Wert ruhig war.
- **Der TankBee ist nicht gültig kalibriert:** Gespeichert sind der neue Leerwert und die alten Spannen von Aufbau 1 (11 529 / 16 283 fF). Er meldet trotzdem „kalibriert“ und einen falschen Füllstand. Bis zum Vollabgleich nicht verwenden oder die Kalibrierung löschen (16 Nullbytes auf `0539f38b`, nur am USB).
- **Votronic-Sensor:** Er steckte bei Aufbau 1 im Kanister und war an 12 V angeschlossen, sein Einfluss ist nicht gemessen. Im Fahrzeug sitzt entweder TankBee oder Votronic im Tank, deshalb beim Kalibrieren weglassen.
- **Schaudt-Stufensonde:** Sie bleibt im Fahrzeug immer als Backup im Tank. Ihre blanken Elektroden verbinden das Wasser mit der Bordmasse. Der Einfluss auf den TankBee ist nicht gemessen.

Fortsetzung:

1. Wasser auf die Streifen-Unterkante (1,5 cm), mindestens 2 h warten, Leerabgleich wiederholen, falls J3 abgezogen oder der Kanister bewegt wurde.
2. Schaudt-Sonde oder blanke Elektrode im Wasser testen, ohne und mit Verbindung zu Masse.
3. Ohne J3 abzuziehen auf mindestens 29 cm füllen (Oberkante 28,4 cm), Stufenwechsel im Log auf Sprünge prüfen, Vollabgleich.
4. Langsam ablassen, Kontrollpunkte bei ca. 22, 15 (soll 50 %) und 8 cm, je ca. 30 min warten. Gewicht mit der GasBee mitschreiben.
5. Kurz im Akkubetrieb messen: Weicht der Wert vom USB-Betrieb ab?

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
- **Folge für die Kalibrierung:** Die Firmware rechnete bis 2026-12-25 linear mit der Summe. Bei Abgleich mit 5 cm und voll läge die Anzeige in der Mitte ca. 1,5–2 cm zu tief (**Rechnung**).
- **Umgesetzt 2026-12-26:** jeden Streifen einzeln zwischen seinem Leer- und Vollwert rechnen und nach Länge gewichten. Mit denselben Messwerten bleiben im Mittel höchstens ca. 8 mm Fehler, einzelne Messungen bis 14 mm (**Rechnung**, nachträglich an derselben Messreihe). Braucht den Abgleich bei ganz voll, ein Teilstand reicht nicht.
- **Oberkante der Streifen:** Der Knick liegt bei ca. 24,5 cm statt der geplanten 26 cm. TODO: nachmessen.
- **Übergang:** Zwischen 12 und 14 cm wird die Kurve flacher (ca. 1 pF/cm), aber ohne Sprung.
- **Wasserfilm:** Beim langsamen Ablassen klein, nach dem Stillstand sank die Summe in 8 min nur um ca. 0,15 pF (1–2 mm).
- **CAPDAC-Wechsel:** drei Umschaltungen, Sprünge von 0,06 bis 0,13 pF einschließlich der normalen Änderung (höchstens ca. 1 mm).
- **Nicht gemessen:** Bereich unter 5 cm und Leerwert für diesen Aufbau.

### Messreihe 3

- **Fehler beim CAPDAC-Wechsel:** Beim Wechsel von Stufe 8 auf 0 springt der Messwert ohne Pegeländerung um **+1,9 pF** (LEVEL oben, 16:04 Uhr, beim Ablassen) und **+2,3 pF** (LEVEL unten, 20:37 Uhr, Gewicht unverändert). Das sind 1–2 cm. Die Stufe 8 verschiebt den Messbereich also um etwa 27 statt 25 pF.
- **In Schritten von 3 trat das nicht auf:** Die Diagnose-Firmware vom 2026-12-25 (Stufen 0, 3, 6) hatte nur Sprünge von 0,06–0,13 pF. Dazu passt, dass die Vollwerte von heute mit +2,27 pF Korrektur (21,9 / 25,8 pF) fast genau denen aus Messreihe 2 entsprechen (21,8 / 25,7 pF). Ursache im Chip unbekannt.
- **Folge:** Die Kalibrierung vom 2026-12-26 ist unbrauchbar, weil der Leerwert mit Stufe 0 und der Vollwert mit Stufe 8 gemessen wurde. Die guten Werte bei 10 und 4,6 cm (vor dem Wechsel) waren Zufall: Der Stufenfehler hat den Wasserfilm ausgeglichen.
- **Nachgerechnet mit +2,27 pF für Stufe 8 (Rechnung):** 19,8 / 17,1 / 14,4 / 10,6 / 5,5 cm statt abgelesen 19,65 / 17,7 (nach Gewicht 17,0) / 14,0 / 10,0 / 4,6 cm. Es bleiben also 0,1 bis 0,9 cm zu viel, vermutlich durch den Wasserfilm.
- **Wasserfilm:** Nach schnellem Ablassen (29 auf 19,7 cm in ca. 10 s) zeigte der Sensor anfangs 3 cm zu viel, nach ca. 10 min war der größte Teil weg. Bei 2,5 cm sank LEVEL unten über etwa 3 h noch um 1,5 pF.
- **Keine Ursachen:** Schiefstand (Höhe auf beiden Seiten gleich) und eine nahe Masseleitung (Weglegen änderte nur ca. 0,1 pF).
- **Korrektur 2026-12-26:** Die Firmware schaltet jetzt in 3er-Schritten (geflasht am 2026-12-26). TODO: Sprünge an Aufbau 2 beim Füllen prüfen, danach neu kalibrieren.

### Handtest und Messverfahren

- **Entscheidung 2026-12-25: einzeln gegen GND mit CAPDAC.** Out-of-Phase ist mit diesen Streifen am Anschlag. Am echten Tank wären es rund 30–50 pF Hub je Abschnitt (**Rechnung:** 30 cm × 1,0–1,6 pF/cm), erlaubt sind 15 pF.
- Der befürchtete Nachteil (Hand koppelt über das Wasser ein) zeigte sich bei vollem Kanister nicht.
- Außen isolieren reicht, dauerhaft anliegen darf nichts.
- **Offen:** Handtest bei teilgefülltem Kanister, Metall in der Nähe, Temperatur, echte Tankwand.

### Vorüberlegungen vor der Messung (für Out-of-Phase, überholt)

- **Messbereich:** Jeder LEVEL-Abschnitt muss unter 15 pF bleiben. Vergleich: TI maß 507 fF/cm bei 2 mm Wand (TIDA-00317, andere Elektroden), das wären hier ca. 6 pF pro Abschnitt (**Rechnung**).
- **Übertragung auf den echten Tank:** Abschnitte dort ca. 30 cm. Der Hub muss deshalb unter ca. 0,5 pF/cm bleiben (**Rechnung:** 15 pF / 30 cm, ohne Leerwert und Reserve). Sonst schmalere Streifen. Gilt nur bei ähnlicher Wanddicke.
- **Linearität:** gleichmäßiger Anstieg, kleiner Knick am Übergang bei ca. 12 cm ist zu erwarten.


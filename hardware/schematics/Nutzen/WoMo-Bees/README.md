# Nutzen WoMo-Bees (GasBee-nRF + TankBee-nRF)

Gemeinsamer Nutzen (Panel) für **eine** JLCPCB-Bestellung mit Bestückung: links eine GasBee-nRF, rechts eine TankBee-nRF, jeweils Rev 0.1. Nach der Lieferung werden die beiden Platinen an den Mousebites herausgebrochen.

Erzeugt mit KiKit aus den Einzelprojekten. **Nicht von Hand bearbeiten:** Änderungen immer in `GasBee/GasBee-nRF/` bzw. `TankBee/TankBee-nRF/` machen und den Nutzen neu erzeugen.

## Aufbau

```
[Rand 5 mm] 2 mm [GasBee 20 x 35,5] 2 mm [TankBee 20 x 35,5] 2 mm [Rand 5 mm]
```

- Größe 56,0 × 35,5 mm, 2 Lagen.
- Stege 3 mm breit mit Mousebites (Bohrung 0,5 mm, Abstand 0,8 mm), nur an den senkrechten Kanten, Stegmitten 4 / 15 / 33 mm unter der Oberkante. Oben und unten keine Stege: unten ragen die JST-XH-Stecker rund 7 mm über die Kante, links ragt SW1 rund 1,3 mm über (Höhe 20–30 mm), deshalb dort keine Stege.
- Ränder links/rechts 5 mm mit 4 Werkzeugbohrungen 1,152 mm (Lötstopp-Freistellung 1,3 mm, Vorgabe aus KiKit-Preset `jlcTooling`) und 3 Passmarken (1 mm Kupfer, 2 mm Öffnung, beide Seiten).
- Innenecken mit 1 mm Fräsradius verrundet.

## Referenzen im Nutzen

Damit Stückliste und Bestückungsdatei eindeutig sind, werden die Referenzen nur im Nutzen umnummeriert. Auf dem Bestückungsdruck stehen weiterhin die Originalnamen.

| Platine | Schema | Beispiel |
|---|---|---|
| GasBee-nRF | Nummer + 100 | U1 → U101, J3 → J103 |
| TankBee-nRF | Nummer + 200 | U2 → U202, J3 → J203 |
| Namen ohne Nummer (XIAO-Leisten) | Suffix `_GB` / `_TB` | |

## Neu erzeugen

KiKit 1.8.1 läuft in einer eigenen Python-Umgebung mit Zugriff auf das pcbnew-Modul von KiCad 10.0.8:

```bash
python3 -m venv --system-site-packages ~/.local/share/kikit-venv
~/.local/share/kikit-venv/bin/pip install kikit
cd hardware/schematics/Nutzen/WoMo-Bees
~/.local/share/kikit-venv/bin/python nutzen.py
```

Danach Fertigungsdaten mit dem Fabrication Toolkit (JLC-Plugin) erzeugen, in KiCad über das Plugin-Menü (Optionen wie bei der GasBee: automatische Drehkorrektur, Zonen füllen, DNP nicht ausschließen) oder ohne Oberfläche:

```bash
cp -r ~/.local/share/kicad/10.0/3rdparty/plugins/com_github_bennymeg_JLC-Plugin-for-KiCad /tmp/fabtk
cd /tmp && python3 -m fabtk.cli -p <Pfad>/WoMo-Bees.kicad_pcb -t -f -nI -nB
```

Ohne Oberfläche stürzt das Plugin bei `-aN` (Archivname) ab. Deshalb ohne `-aN` aufrufen und die Dateien danach in `rev_0.1*` umbenennen.

Die Design-Regeln stammen aus der GasBee. Die Regeln und Netzklassen beider Projekte sind identisch (geprüft am 2026-12-13). KiKit kann Regeln mehrerer Platinen nicht zusammenführen.

## Prüfung (2026-12-13)

- DRC (kicad-cli): 0 Fehler, 0 offene Verbindungen. 8 Warnungen zum Bestückungsdruck: J-Stecker an der Kante (wie in den Einzelplatinen) und Überlappungen der festgeschriebenen Originalreferenzen.
- Alle 40 Bauteile beider Platinen sind mit Wert, Footprint, LCSC-Nummer und DNP/BOM-Kennzeichen unverändert übernommen (Skriptvergleich).
- Bestückungsdatei: Drehwinkel aller 17 GasBee-Bauteile identisch zu `GasBee/GasBee-nRF/production/rev_0.1_positions.csv`, nur um die Nutzenlage verschoben.
- `production/rev_0.1*`: Gerber + Bohrdaten (`rev_0.1.zip`), Stückliste, Bestückungsdatei, IPC-Netzliste.

## Bestellung

**Rev 0.1 am 2026-12-13 bei JLCPCB bestellt** (Fertigung mit Bestückung), in Produktion. In der JLCPCB-Vorschau wurden die Stecker gedreht und SW101/SW201 verschoben; die Stecker-Drehung steht inzwischen in den Dateien (siehe unten), der SW1-Versatz nicht.

## Hinweise aus der ersten Bestellung (für Nachbestellungen)

- **JST-Stecker ragen unten über den Nutzen hinaus** (rund 7 mm, beide Platinen). Klären, ob JLCPCB das für die Bestückung akzeptiert. Sonst einen unteren Rand mit genügend Abstand ergänzen (Stecker hängen dann über dem Frässchlitz).
- Gebühr für „verschiedene Designs“ im Angebot prüfen (2 Designs, laut JLCPCB-Hilfe bei selbst gebautem Nutzen kostenlos, Angaben uneinheitlich).
- **Drehkorrektur der Stecker** (2026-12-13): In GasBee (J1 XH, J3 PicoBlade) und TankBee (J3 XH, J2 PicoBlade) steht im Schaltplan und auf der Platine das versteckte Feld `FT Rotation Offset = 180`. Das Fabrication Toolkit dreht diese Stecker damit in der Bestückungsdatei um 180°, so wie es die JLCPCB-Vorschau verlangt (vorher zeigten die Gehäuse in die Platine).
- **SW101/SW201:** Das JLCPCB-Modell liegt gegenüber dem KiCad-Footprint versetzt (Nullpunkt auf der Linie der Haltestifte, geschätzt rund 3,4 mm). Bei der ersten Bestellung (2026-12-13) wurde der Versatz in der JLCPCB-Vorschau von Hand korrigiert und **nicht** in die Dateien übernommen. Für eine Nachbestellung den Versatz messen und als `FT Position Offset` eintragen, sonst in der Vorschau erneut korrigieren.
- Bei J101/J203 THT-Bestückung anwählen.
- **U101 (HX711):** In der JLCPCB-Vorschau stand C6705483 statt C43656. Laut LCSC sind beide Teile ein HX711 von Avia Semicon im Gehäuse „SOP-16“, die Körperbreite steht auf keiner der beiden Seiten. In der 3D-Vorschau sitzt das Modell auf dem Footprint `SOIC-16_3.9x9.9mm_P1.27mm`.
- Offene Punkte der Einzelplatinen (BAT-Pad-Lage am XIAO messen, J-Polarität PicoBlade): siehe deren `memory-bank/`.

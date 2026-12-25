# Claude Code – TankBee nRF (XIAO nRF52840 + FDC1004)

Hardware, Funkformat, GATT und Kalibrierung: [README.md](README.md). Toolchain und Boardeigenheiten wie [GasBee nRF](../gasbee_nrf/CLAUDE.md). Flashen macht der Nutzer.

## Verbindliche Schnittstelle

Advertising-Format v1 und GATT-UUIDs aus der README. Gegenstelle am Sensorboard gibt es noch nicht. Änderungen am Format nur mit neuer Versionsnummer, sobald sie existiert.

## Entscheidungen (2026-12-24)

- **Messverfahren (2026-12-25):** einzeln gegen GND mit CAPDAC statt Out-of-Phase, weil OoP am Kanister am Anschlag war. Gegenelektrode an GND, SHLD2 frei. Stufenwahl in `tank_capdac_next()`: Schritt 8 = 25 pF, kleiner als der 30 pF breite Bereich, deshalb kein Hin- und Herspringen.
- **Füllstand:** Summe beider LEVEL-Abschnitte, linear zwischen Leerwert und Referenz. RL nur mitgesendet und mitgespeichert, Kompensation erst nach Messungen.
- **Kalibrierung:** Leerabgleich + aktueller Stand in Promille, ein gemeinsamer NVS-Eintrag `tankbee/cal`. Tankart unter `tankbee/type`.
- **Eigene 128-Bit-UUIDs**, damit TankBee und GasBee nicht verwechselt werden.
- **battery.c und status_led.c sind Kopien** der GasBee, damit deren laufende Firmware unberührt bleibt. Fehlerkorrekturen in beiden Projekten nachziehen.
- **Kalibrieraufträge** werden vor der Messung geholt. Ein Auftrag, der während einer Messung eintrifft, gilt für die nächste.
- `tank_level.c` und `adv_format.c` ohne Zephyr halten, damit `tests/test_tank.c` am PC läuft.
- **Vorrang am Sensorboard:** Votronic vor TankBee vor Stufensonde.

## Offen

- Kalibrierung: LEVEL unten und oben getrennt rechnen (Kanister: 1,0 gegen 1,6 pF/cm), Vorschlag in `docs/tankbee/kanistertest.md`, noch nicht entschieden
- CAPDAC-Stand auf der Platine testen, übrige Inbetriebnahme (Checkliste in der README)
- Sensorboard: Scanner, Zuordnung per MAC, Quellenwahl
- Display: Einrichten, Kalibrier-Assistent, Anzeige

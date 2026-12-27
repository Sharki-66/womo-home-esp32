# Claude Code – TankBee nRF (XIAO nRF52840 + FDC1004)

Hardware, Funkformat, GATT und Kalibrierung: [README.md](README.md). Toolchain und Boardeigenheiten wie [GasBee nRF](../gasbee_nrf/CLAUDE.md). Flashen macht der Nutzer.

## Verbindliche Schnittstelle

Advertising-Format v1 und GATT-UUIDs aus der README. Gegenstelle am Sensorboard gibt es noch nicht. Änderungen am Format nur mit neuer Versionsnummer, sobald sie existiert.

## Entscheidungen (2026-12-24)

- **Messverfahren (2026-12-25):** einzeln gegen GND mit CAPDAC statt Out-of-Phase, weil OoP am Kanister am Anschlag war. Gegenelektrode an GND, SHLD2 frei. Stufenwahl in `tank_capdac_next()`: Schritt 3 = 9,4 pF, kleiner als der 30 pF breite Bereich, deshalb kein Hin- und Herspringen. Seit 2026-12-26 statt Schritt 8, weil der Wert zwischen Stufe 8 und 0 um ca. 2 pF sprang.
- **Füllstand (2026-12-26):** LEVEL unten und oben getrennt zwischen Leer- und Vollwert, dann gemittelt (gleich lange Abschnitte), weil sie am Kanister unterschiedlich empfindlich waren. RL nur mitgesendet und mitgespeichert, Kompensation erst nach Messungen.
- **Kalibrierung:** Leerabgleich + Vollabgleich (nur 1000 Promille, kein Teilstand), ein gemeinsamer NVS-Eintrag `tankbee/cal`. Tankart unter `tankbee/type`.
- **Eigene 128-Bit-UUIDs**, damit TankBee und GasBee nicht verwechselt werden.
- **battery.c und status_led.c sind Kopien** der GasBee, damit deren laufende Firmware unberührt bleibt. Fehlerkorrekturen in beiden Projekten nachziehen.
- **Kalibrieraufträge** werden vor der Messung geholt. Ein Auftrag, der während einer Messung eintrifft, gilt für die nächste.
- `tank_level.c` und `adv_format.c` ohne Zephyr halten, damit `tests/test_tank.c` am PC läuft.
- **Vorrang am Sensorboard:** Votronic vor TankBee vor Stufensonde.

## Offen

- **Zurückgestellt (2026-12-27):** Aufbau 2 am Kanister fertig kalibrieren, dabei die 3er-Schritte beim CAPDAC auf Sprünge prüfen (auch Stufen über 9). Leerwert ist gespeichert, Vollwert fehlt, der gemeldete Füllstand ist falsch. Fortsetzung: `docs/tankbee/kanistertest.md`
- Akkuweg am ersten XIAO defekt (README, „Bekannter Defekt“): Akku wird nicht geladen, Akkuanzeige falsch
- Einfluss der Schaudt-Stufensonde (bleibt immer im Tank) auf die Messung testen
- Übrige Inbetriebnahme (Checkliste in der README)
- Sensorboard: Scanner, Zuordnung per MAC, Quellenwahl
- Display: Einrichten, Kalibrier-Assistent, Anzeige

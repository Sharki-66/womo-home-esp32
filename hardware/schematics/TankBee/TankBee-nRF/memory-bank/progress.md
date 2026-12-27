# Progress – TankBee-nRF Hardware (KiCad)

| Revision | Status | Offen |
|---|---|---|
| Rev 0.1 (2026-12-13) | Schaltplan fertig: Kopie GasBee-nRF Rev 0.1, HX711-Teil raus, FDC1004 (U2) + TPS22919 (U1) + JP1/JP2 + ESD D1–D5 + J3 rein, vom Nutzer neu gezeichnet und umnummeriert. ERC 0, Netzliste gegen `docs/tankbee/recherche.md` Abschnitt d geprüft. | Platine geroutet (Nutzer), GND-Flächen + Sperrflächen + GND-Vias (2026-12-13), DRC 0 Fehler. **Am 2026-12-13 bestellt** über den Nutzen WoMo-Bees, geliefert. Erste Platine läuft (2026-12-25): Lastschalter, I²C, FDC1004 ok | Akku, Ruhestrom, Muster am echten Tank |

## Bekannte Probleme / Hinweise
- **Erste bestückte Platine (2026-12-26):** Der Akku wird nicht geladen, Akkuspannung falsch. Vermutlich Unterbrechung am BAT-Pad des XIAO, nicht auf dieser Platine. Messwerte: `firmware/tankbee_nrf/README.md`.
- Wie GasBee: SW1 auf AUS trennt den Akku auch vom Ladechip des XIAO (Laden nur eingeschaltet).
- J2-Polarität (Akku, PicoBlade) beim ersten Einstecken messen, bevor der XIAO dran ist.
- Ohne Lastschalter testen: JP1 auftrennen, dann JP2 zulöten (Reihenfolge wichtig, sonst 3V3 über QOD 24 Ω an GND).
- Nicht im Schaltplan: optionaler 100-kΩ-Pull-Down an FDC_EN (Recherche Abschnitt d nennt ihn als DNP-Option). Der Smart-Pull-Down des TPS22919 reicht laut Datenblatt.
- Elektrodenmaße und Wanddicke offen (Recherche Abschnitt h), betreffen nur das Kupferband, nicht die Platine.

## Bestellung über Nutzen (2026-12-13)
- Bestellt wird nicht einzeln, sondern über den gemeinsamen Nutzen `hardware/schematics/Nutzen/WoMo-Bees/` (GasBee + TankBee, KiKit, Fertigungsdaten `production/rev_0.1*`). Nach Änderungen an dieser Platine den Nutzen mit `nutzen.py` neu erzeugen (Anleitung in der dortigen README).

# Progress – TankBee-nRF Hardware (KiCad)

| Revision | Status | Offen |
|---|---|---|
| Rev 0.1 (2026-12-13) | Schaltplan fertig: Kopie GasBee-nRF Rev 0.1, HX711-Teil raus, FDC1004 + TPS22919 + JP1/JP2 + ESD + J4 rein. ERC 0, Netzliste gegen `docs/tankbee/recherche.md` Abschnitt d geprüft. | Platine (Platzierung, J4 an Tankkante, SHLD-Führung, Routing, DRC), Fertigungsdaten, Bestellung zusammen mit oder nach GasBee |

## Bekannte Probleme / Hinweise
- Wie GasBee: SW1 auf AUS trennt den Akku auch vom Ladechip des XIAO (Laden nur eingeschaltet).
- J3-Polarität (PicoBlade) beim ersten Einstecken messen, bevor der XIAO dran ist.
- Ohne Lastschalter testen: JP2 auftrennen, dann JP1 zulöten (Reihenfolge wichtig, sonst 3V3 über QOD 24 Ω an GND).
- Nicht im Schaltplan: optionaler 100-kΩ-Pull-Down an FDC_EN (Recherche Abschnitt d nennt ihn als DNP-Option). Der Smart-Pull-Down des TPS22919 reicht laut Datenblatt.
- Elektrodenmaße und Wanddicke offen (Recherche Abschnitt h), betreffen nur das Kupferband, nicht die Platine.

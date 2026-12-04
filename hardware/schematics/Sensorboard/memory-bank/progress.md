# Progress – Sensorboard Hardware (KiCad)

| Revision | Status | Offen |
|---|---|---|
| Rev 0.5 | Abgelöst. Bekannter Fehler: Q1/Q2 (J7 12V EIN/AUS) P-Kanal statt N-Kanal | – |
| Rev 0.6 (2026-11-22) | Verbaut. Firmware `SENSOR_BOARD_REV` = 6 | INA226-Sense kurzgeschlossen → Umbau (s. `activeContext.md`); 12V EIN/AUS am EBL testen (Q6/Q7 IRLML6244); Tank-Eingänge J9/J10 und Reed-Tanks J2/J3 messen |
| Rev 0.6a (2026-12-01) | Schaltplan korrigiert; PCB neu geroutet, GND-Flächen U6/R26 angepasst, PCB-Titelblock 0.6a, DRC ok (2026-12-04) | Titelblock Schaltplan, Fertigungsdaten; ERC-Prüfung „Four connection points“ einschalten |

## Bekannte Probleme
- Rev 0.6: INA226 Vin+/Vin- kurzgeschlossen (Schaltplanfehler, gekreuzte Leitungen).
- Rev 0.6: Schaltplan-Netze Licht/Pumpe an J5.8/J5.9 vertauscht (nur in Firmware korrigiert, Schaltplan noch falsch beschriftet).

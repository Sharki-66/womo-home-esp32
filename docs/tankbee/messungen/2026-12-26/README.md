# TankBee – Messprotokolle Kanistertest 2026-12-26

Auswertung: [kanistertest.md](../../kanistertest.md), Messreihe 3 (Aufbau 1) sowie „Aufbau 2: Stand und Fortsetzung“. Vorn die Uhrzeit des PCs.

- `01_kalibrierung_kanister.log`: serielles Log der TankBee (Testmodus-Image mit getrennter Streifenrechnung).
- `02_waage_gasbee.log`: Bruttogewicht aus dem Advertising der GasBee, auf der der Kanister stand. Lücke von ca. 19:03 bis 20:03 Uhr.
- `03_aufbau2_kalibrierung.log`: neuer Streifen (Aufbau 2), Firmware mit CAPDAC in 3er-Schritten, 26.12. 21:58 bis 27.12. 09:58 Uhr. Die Prozentwerte darin sind ungültig (alte Kalibrierung).

**Achtung:** Werte mit `DAC 8` liegen um ca. 1,9–2,3 pF zu niedrig (Fehler beim CAPDAC-Wechsel, siehe Auswertung).

| Uhrzeit in `01` | Zustand |
|---|---|
| 11:40 – 14:59 | auf 2,5 cm abgesenkt, Leerabgleich 14:57:48 |
| 14:59 – 15:01 | J3 abgezogen, Kanister gefüllt |
| 15:01 – 15:20 | 29 cm, Vollabgleich 15:05:18 |
| 15:20 – 15:54 | 19,6–19,7 cm |
| 15:54 – 16:04 | 17,7 cm, gegen 15:58 Masseleitung weggelegt |
| 16:05 – 20:05 | 14,0 cm |
| 20:06 – 20:31 | 10,0 cm |
| 20:33 – 21:12 | 4,6 cm |
| ab 21:12:22 | Elektroden getrennt, Werte in beiden Protokollen nicht mehr verwenden |
| 16:04:18 und 20:37:27 | Wechsel von Stufe 8 auf 0, Sprung im Messwert |

| Uhrzeit in `03` | Zustand |
|---|---|
| 21:58 – ca. 22:03 | Wasserstand nicht notiert |
| ab ca. 22:04 | 1,5 cm (Streifen-Unterkante) |
| zwischen 22:28 und 23:04 | 12 V am Votronic-Sensor abgezogen (hing nicht im Wasser) |
| 23:20 und 23:28 – 23:50 | USB ab, Akku und J3 zeitweise ab |
| 00:06 | Leerabgleich |
| ab 00:07 | unverändert, Nachtmessung |

# TankBee – Messprotokolle Kanistertest 2026-12-26

Auswertung: [kanistertest.md](../../kanistertest.md), Messreihe 3 (Aufbau 1). Vorn die Uhrzeit des PCs.

- `01_kalibrierung_kanister.log`: serielles Log der TankBee (Testmodus-Image mit getrennter Streifenrechnung).
- `02_waage_gasbee.log`: Bruttogewicht aus dem Advertising der GasBee, auf der der Kanister stand. Lücke von ca. 19:03 bis 20:03 Uhr.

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

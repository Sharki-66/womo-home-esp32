# TankBee – Messprotokolle Kanistertest 2026-12-25

Auswertung: [kanistertest.md](../../kanistertest.md). Serielle Logs der TankBee, vorn die Uhrzeit des PCs. Farbcodes entfernt.

- `01`–`06`: Testmodus-Image (Out-of-Phase), 16 000 fF = Anschlag. „17cm“ im Namen = 17,8 cm ab Boden (nachgemessen).
- `07`–`09`: Diagnose-Firmware (einzeln gegen GND, CAPDAC mit Bereichssuche). `09` ist die durchgehende Aufzeichnung vom Ablassen bis leer.
- `10`–`14`: gleiche Diagnose-Firmware, voll bei 29,4 cm, mit Schirm auf ca. 1 mm Abstand. `10` SHLD1 an GND (falsch), `11` SHLD1 an Pin 1 und Gegenelektrode an GND, `12` Handtest auf blankem Kupfer, `14` Handtest mit Paketfolie. `13` fehlt absichtlich (Ansage nicht gehört, keine Hand aufgelegt).
- `15`: Füllkurve beim Ablassen (Messreihe 2). `TANK` = serielles Log der TankBee, `GAS` = Advertising der GasBees (Bruttogewicht). Der Kanister stand auf `GasBee-A`, `GasBee-B` ist ein unbeteiligtes Gerät in der Nähe.
- In `12` und `14` stehen die Ansagen als Zeilen mit `###`.
- Die ersten Zeilen einer Datei können ältere, gepufferte Werte enthalten. Es gilt die Betriebszeit in eckigen Klammern: Nach einem Sprung beginnen die aktuellen Werte.

| Uhrzeit in `09` | Höhe ab Boden |
|---|---|
| bis ca. 19:25:20 | 17,8 cm |
| ca. 19:26 – 19:37:45 | 11,7 cm |
| ca. 19:38 – 19:50:25 | 8,0 cm |
| ca. 19:51 – 20:03 | 5,0 cm |
| 20:03 – 20:05 | Ausleeren, Kanister bewegt |
| ab ca. 20:05:20 | leer |

## Diagnose-Firmware

`diagnose-firmware.patch` ändert `firmware/tankbee_nrf` (Stand 2026-12-24) nur für Messungen, nicht für den Betrieb. Seit der Umstellung auf CAPDAC am 2026-12-25 misst die normale Firmware genauso, der Patch wird nicht mehr gebraucht. Er passt nur auf den Stand von Commit `bffa5a0`:

```bash
git apply docs/tankbee/messungen/2026-12-25/diagnose-firmware.patch      # einspielen, danach Testmodus bauen
git apply -R docs/tankbee/messungen/2026-12-25/diagnose-firmware.patch   # zurücknehmen
```

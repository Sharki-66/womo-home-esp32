# TankBee nRF – kapazitiver Funk-Füllstandssensor

Misst den Füllstand des Frischwassertanks von außen durch die Kunststoffwand (TI FDC1004, Kupferband-Elektroden) und sendet ihn per BLE-Advertising. MCU ist ein Seeed XIAO nRF52840, Betriebsart und Stromsparen entsprechen der [GasBee](../gasbee_nrf/README.md).

**Stand 2026-12-24:** gebaut mit NCS v3.4.1 ohne Warnungen, Rechnung und Funkformat am PC getestet. Erster Start auf der Platine Rev 0.1 am 2026-12-25: Lastschalter, I²C und FDC1004 funktionieren. Ohne Elektroden ca. 1,90 / 2,07 / 2,57 pF (CIN1/2/3), Streuung ±3–4 fF (damals noch Out-of-Phase). Seit 2026-12-25 misst die Firmware einzeln gegen GND mit CAPDAC, **seit 2026-12-26 läuft dieser Stand auf der Platine, seit dem Abend mit 3er-Schritten beim CAPDAC (siehe Hardware).** Die Kalibrierung ist seit 2026-12-27 zurückgestellt, der gemeldete Füllstand ist bis dahin falsch ([Stand](../../docs/tankbee/kanistertest.md#aufbau-2-stand-und-fortsetzung)). Das Verfahren selbst lief mit der Diagnose-Firmware am [Kanister](../../docs/tankbee/kanistertest.md). Empfang am Sensorboard und Zuordnung am Display (Einstellungen > Sensoren) sind gebaut (2026-12-25), Test offen. Es zählt die Zuordnung am Display, nicht die Tankart.

## Hardware

Platine Rev 0.1: `hardware/schematics/TankBee/TankBee-nRF/`. Messprinzip und Bauteile: [Recherche](../../docs/tankbee/recherche.md).

| Signal | XIAO | nRF52840 |
|---|---|---|
| FDC_EN (Lastschalter TPS22919) | D2 | P0.28 |
| I2C_SDA | D4 | P0.04 |
| I2C_SCL | D5 | P0.05 |

| J3 | Signal | Elektrode |
|---|---|---|
| 1 | SHLD1 | Schirm hinter den Messelektroden |
| 2 | CIN1 | LEVEL unten |
| 3 | CIN2 | RL, Referenz Flüssigkeit, ganz unten |
| 4 | CIN3 | LEVEL oben |
| 5 | SHLD2 | frei |
| 6 | GND | Gegenelektrode, Streifen neben den Messelektroden |

Gemessen wird jeder Eingang einzeln gegen GND. Der Chip erfasst ±15 pF um einen Offset (CAPDAC, 32 Stufen zu 3,125 pF), zusammen bis ca. 110 pF pro Kanal. Die Firmware stellt die Stufe je Kanal vor der Messung nach, in Schritten von 3 (0, 3, 6 …). Solange der Wert im Bereich liegt, bleibt sie stehen. Beim Wechsel springt der Wert um höchstens 0,13 pF (Stufen 0/3/6, ca. 1 mm). 8er-Schritte sprangen um ca. 2 pF (1–2 cm) und wurden deshalb am 2026-12-26 ersetzt. TODO: Stufen über 9 prüfen, siehe [Messreihe 3](../../docs/tankbee/kanistertest.md#messreihe-3).

SHLD1 braucht ca. 1 mm Abstand zu den Messelektroden (Schirmlast max. 400 pF) und darf nicht an GND liegen. Außen alles isolieren.

### Kupferband am Tank

![Anordnung der Elektroden am Tank](../../docs/tankbee/img/tankbee_elektroden.png)

Schematisch, Vektorfassung: [tankbee_elektroden.svg](../../docs/tankbee/img/tankbee_elektroden.svg). Die Streifenbreite b ist noch offen (TODO: Wanddicke am Tank messen). Am Kanister funktionieren 13 mm.

Klebeplan und Messwerte: [Kanistertest](../../docs/tankbee/kanistertest.md).

## Struktur

```
src/main.c           Mess-Schleife, NVS, Kalibrierbefehle
src/tank_sensor.c    FDC1004 messen, CAPDAC nachstellen, 5 Messungen mitteln
src/tank_level.c     Kalibrierung, Füllstand, CAPDAC-Wahl (ohne Zephyr)
src/adv_format.c     Advertising-Format v1 (ohne Zephyr)
src/ble_tank.c       Advertising und GATT
src/battery.c        Akku, Ladestatus, USB-Erkennung (Kopie GasBee)
src/status_led.c     Status-LED im Testmodus (Kopie GasBee, umbenannt)
drivers/sensor/fdc1004/  Zephyr-Treiber
tests/test_tank.c    PC-Test für tank_level und adv_format
```

## Betrieb

- **Akku:** alle 300 s messen (Testmodus 60 s), danach 10 Pakete im Abstand von 1 s.
- **USB angesteckt (Konfigurationsmodus):** alle 5 s messen, dauerhaft senden, Schreibbefehle erlaubt.
- **Fehler:** Ohne FDC1004 wird mit ungültigen Werten und Flag Bit 0 = 0 gesendet. Reicht für einen LEVEL-Kanal auch die höchste CAPDAC-Stufe nicht, ist der Füllstand ungültig und Bit 4 gesetzt.

## Advertising-Format v1

Name `TankBee` im Advertising, Manufacturer Data mit Company-ID 0xFFFF + 14 Byte:

| Byte | Typ | Feld | Ungültig |
|---|---|---|---|
| 0 | uint8 | Version = 1 | – |
| 1 | uint8 | Tankart: 0 nicht eingestellt, 1 Frischwasser, 2 Grauwasser | – |
| 2–3 | uint16 LE | Füllstand in Promille | 0xFFFF |
| 4–5 | int16 LE | LEVEL unten in 10 fF | 0x8000 |
| 6–7 | int16 LE | RL in 10 fF | 0x8000 |
| 8–9 | int16 LE | LEVEL oben in 10 fF | 0x8000 |
| 10–11 | uint16 LE | Akku in mV | 0xFFFF |
| 12 | uint8 | Sequenzzähler, +1 pro Messung | – |
| 13 | uint8 | Bit 0 FDC1004 ok, 1 lädt, 2 kalibriert, 3 Konfigurationsmodus, 4 Messbereich überschritten | – |

## GATT

UUID-Schema: `0539f384-09fb-4958-9b65-b97998c3be7b` ist der Service, die Characteristics zählen den ersten Block hoch. Schreiben geht nur mit USB.

| UUID beginnt mit | Inhalt | Zugriff |
|---|---|---|
| `0539f385` | Füllstand, uint16 Promille | Read, Notify |
| `0539f386` | LEVEL unten, RL, LEVEL oben, je int32 in fF (nur gültig, wenn Flag Bit 0 gesetzt ist) | Read, Notify |
| `0539f387` | Akku, uint16 mV | Read, Notify |
| `0539f388` | Tankart, uint8 0–2 | Read, Write |
| `0539f389` | Leerabgleich, `01` | Write |
| `0539f38a` | Vollabgleich, uint16 LE, nur 1000 (`E803`) | Write |
| `0539f38b` | 4 × int32 LE in fF: Leerwert unten, Leerwert oben, Spanne unten, Spanne oben. Beide Spannen 0 löscht | Read, Write |

## Kalibrierung

Jeder LEVEL-Abschnitt wird für sich zwischen seinem Leer- und Vollwert gerechnet (auf 0–100 % begrenzt), der Füllstand ist das Mittel beider Abschnitte. Die Abschnitte müssen **gleich lang** sein (`TANK_LOW_SHARE_PERMILLE`), dürfen aber unterschiedlich empfindlich sein, wie am [Kanister](../../docs/tankbee/kanistertest.md) (1,6 gegen 1,0 pF/cm). 0 % ist die Streifen-Unterkante, 100 % die Oberkante.

1. USB anstecken (Powerbank reicht), mit nRF Connect verbinden.
2. Leer: Wasser **bis zur Streifen-Unterkante** stehen lassen, nicht ganz entleeren. Ohne zusammenhängendes Wasser liegt der Wert zu tief (Kanister, Messreihe 1). Warten, bis die Werte stehen, dann `01` auf `0539f389`.
3. Voll: Wasser bis über die Streifen-Oberkante, warten, dann `E803` auf `0539f38a`. Ein Teilstand wird abgelehnt, weil er nichts über den oberen Abschnitt aussagt.
4. Kontrolle über `0539f38b` und an zwei bis drei bekannten Höhen.

Der Vollabgleich wird verworfen, wenn sich einer der Abschnitte um weniger als 200 fF geändert hat (Plausibilitätsgrenze, TODO nach den ersten Messungen prüfen). RL wird gesendet und mitgespeichert, aber noch nicht zur Kompensation genutzt.

Seit 2026-12-26 hat der NVS-Eintrag ein neues Format. Eine ältere Kalibrierung wird beim Start ignoriert, dann neu kalibrieren.

## Build und Flashen

VS Code: `womo-tankbee.code-workspace` öffnen, Tasks „Build TankBee nRF (Testmodus)“ bzw. „(Normalbetrieb)“, dann Reset zweimal drücken und „Flash TankBee nRF (UF2)“.

Kommandozeile:

```bash
cd firmware/tankbee_nrf
~/.vscode/extensions/nordic-semiconductor.nrf-connect-*/platform/nrfutil/bin/nrfutil-sdk-manager \
  toolchain launch --ncs-version v3.4.1 -- \
  env ZEPHYR_BASE=$HOME/ncs/v3.4.1/zephyr \
  west build -p always -b xiao_ble -d build . -- -DEXTRA_CONF_FILE=debug.conf
```

Ohne `-- -DEXTRA_CONF_FILE=debug.conf` entsteht der Normalbetrieb ohne LED und Log. Log im Testmodus: `tools/tankbee-monitor.sh`.

LED im Testmodus: Blau blinkt = sendet, Blau an = verbunden, Rot = FDC1004 antwortet nicht, Grün 1× = Messung, Grün 3× = Einstellung gespeichert.

PC-Test:

```bash
gcc -Wall -Wextra -Werror -fsanitize=address,undefined -Isrc tests/test_tank.c \
    src/tank_level.c src/adv_format.c -o /tmp/test_tank && /tmp/test_tank
```

## Bekannter Defekt: Akkuweg am ersten XIAO (2026-12-26)

Der erste TankBee lädt seinen Akku nicht und meldet eine falsche Akkuspannung. Es liegt nicht an der Software, GasBee und TankBee messen gleich.

| Beobachtung | Wert |
|---|---|
| Akku allein (abgezogen) | 3,97 V |
| Meldung am USB | springt zwischen ca. 3,76 und 4,16 V (27 / 95 %), nie „lädt“ |
| Meldung nur mit Akku | 0 mV, der TankBee läuft trotzdem, 3,3 V sind da |
| SW1 aus, USB an, mittlerer Pin von SW1 | ca. 0,2 V (offen), erwartet 3,8–4,2 V |

Vermutung nach dem Seeed-Schaltplan v1.1: Vom BAT-Pad gehen zwei Wege ab, zu Q1 (Versorgung, in Ordnung) und zum Laderegler mit Spannungsteiler (unterbrochen). Unter dem XIAO noch nicht nachgemessen.

- **Folge:** Der Akku wird am USB nicht geladen und läuft leer. Die Akkuanzeige am Display ist falsch, die Akkuwarnung kann fälschlich auslösen.
- **Reparatur (offen):** XIAO tauschen oder den Plus-Draht zusätzlich mit dem Ausgang des Ladereglers verbinden.
- **Ersatz-XIAO mit abgerissenem Minus-Pad:** voraussichtlich brauchbar, weil BAT− laut Schaltplan auf GND liegt und über die Stiftleiste verbunden ist. Durchgang vorher messen.
- **Idee für die Firmware (nicht entschieden):** ohne Akku am Laderegler „ungültig“ statt eines Prozentwerts senden.

## Checkliste erste Inbetriebnahme

- [ ] Ohne Strom: JP1 geschlossen, JP2 offen
- [ ] Akkupolarität an J2 messen, bevor SW1 eingeschaltet wird
- [x] Testmodus: FDC1004 antwortet, Rohwerte rauschen leicht (2026-12-25)
- [ ] Hand an isoliertem Kupferband an CIN1, CIN2, CIN3: der jeweilige Wert ändert sich
- [ ] Anlaufzeit FDC_VDD messen → `power-on-delay-ms` in `app.overlay`
- [ ] Ruhestrom im Normalbetrieb messen
- [ ] Firmware mit CAPDAC: gleiche Werte wie die Diagnose-Firmware? Mit 8er-Schritten nein (2026-12-26), mit 3er-Schritten noch prüfen
- [ ] Kapazität über die Tankhöhe: bleibt jeder Abschnitt unter ca. 110 pF?

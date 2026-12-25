# FDC1004-Treiber (Zephyr, Out-of-tree-Modul)

Sensortreiber für den TI FDC1004, einen 4-Kanal-Kapazitäts-Digital-Wandler mit I²C. Vorgesehen für den TankBee (Funk-Füllstandssensor Frischwasser, XIAO nRF52840). Hintergrund und Quellen: [docs/tankbee/recherche.md](../../../../../docs/tankbee/recherche.md).

**Status:** Gebaut mit NCS v3.4.1 (Zephyr 4.4.2) für `xiao_ble` am 2026-12-10, ohne Warnungen. Auf der TankBee-Platine Rev 0.1 läuft er seit 2026-12-25 (Lastschalterbetrieb, Differenzmessung). CAPDAC zur Laufzeit funktioniert (Diagnose-Firmware, Stufen 0 bis 9). Betrieb ohne Lastschalter und die absolute Genauigkeit sind noch ungeprüft.

## Inhalt

```
zephyr/module.yml                         Modulbeschreibung (cmake, kconfig, dts_root)
CMakeLists.txt, Kconfig                   Build und Optionen (CONFIG_FDC1004*)
fdc1004.c                                 Treiber
fdc1004.h                                 Registerkarte, interne Strukturen
include/zephyr/drivers/sensor/fdc1004.h   Private Kanäle/Attribute, fdc1004_get_raw()
include/zephyr/dt-bindings/sensor/fdc1004.h  DT-Konstanten FDC1004_CIN1..4 usw.
dts/bindings/sensor/ti,fdc1004.yaml       Devicetree-Binding
samples/fdc1004_beispiel/                 Minimalbeispiel und Overlay-Vorlage für xiao_ble
```

## Einbinden

In der `CMakeLists.txt` der Anwendung **vor** `find_package(Zephyr)`:

```cmake
list(APPEND EXTRA_ZEPHYR_MODULES ${CMAKE_CURRENT_SOURCE_DIR}/drivers/sensor/fdc1004)
```

`prj.conf`: `CONFIG_SENSOR=y`. `CONFIG_FDC1004` ist automatisch an, sobald ein Knoten mit `compatible = "ti,fdc1004"` aktiv ist.

## Devicetree

Siehe Binding und [Beispiel-Overlay](samples/fdc1004_beispiel/app.overlay).

| Eigenschaft | Bedeutung |
|---|---|
| `reg` | I²C-Adresse, beim FDC1004 fest `0x50` (Datenblatt 6.5.1) |
| `meas-cha` | Positiver Eingang je Messung, 1–4 Einträge = Anzahl Messungen |
| `meas-chb` | Negativer Eingang je Messung: `FDC1004_CIN1..4` (Differenz, CHA < CHB), `FDC1004_CHB_CAPDAC` oder `FDC1004_CHB_DISABLED` (Single-Ended). Standard: Single-Ended ohne CAPDAC |
| `meas-capdac` | CAPDAC-Startwert 0–31 (× 3,125 pF), nur bei `FDC1004_CHB_CAPDAC` |
| `measurement-rate` | 100, 200 oder 400 S/s (Standard 100) |
| `power-gpios` | Optional: Enable des Lastschalters in VDD. Dann ist der Chip nur während `sensor_sample_fetch()` versorgt |
| `power-on-delay-ms` | Wartezeit nach dem Einschalten (Standard 5 ms, **TODO: am Muster messen**) |

## Sensor-API

- `sensor_sample_fetch(dev)`: alle konfigurierten Messungen. `sensor_sample_fetch_chan(dev, SENSOR_CHAN_FDC1004_MEASn)`: nur eine Messung.
- `sensor_channel_get(dev, SENSOR_CHAN_FDC1004_MEASn, &val)`: Kapazität in **pF** (`val1` ganze pF, `val2` Millionstel). Bei Single-Ended mit CAPDAC ist der Offset enthalten. In der Standardkonfiguration ist MEASn = CINn gegen GND.
- `fdc1004_get_raw(dev, chan, &raw)`: 24-Bit-Rohwert mit Vorzeichen, um eine Übersteuerung zu erkennen.
- `sensor_attr_set(dev, SENSOR_CHAN_ALL, SENSOR_ATTR_SAMPLING_FREQUENCY, {100|200|400})`
- `sensor_attr_set(dev, SENSOR_CHAN_FDC1004_MEASn, SENSOR_ATTR_FDC1004_CAPDAC, {0..31})`: CAPDAC zur Laufzeit, z. B. für eine eigene Bereichsumschaltung.

Rückgabewerte: `-EIO` (I²C, Chip antwortet nicht), `-ENODEV` (falsche ID), `-ETIMEDOUT` (kein DONE-Bit), `-ENODATA` (keine gültige Messung), `-ENOTSUP` (Kanal/Attribut nicht passend).

## Ablauf und Entscheidungen

- **Messung:** pro Messung Single-Shot (REPEAT = 0), danach DONE-Bit abfragen, MSB- und dann LSB-Register lesen (Datenblatt 6.5.3). Umrechnung `pF = raw / 2^19 (+ CAPDAC × 3,125 pF)` (Gleichung 1, Tabelle 6-4). Das Datenblatt-Beispiel `0x0540` setzt zusätzlich das REPEAT-Bit, im Widerspruch zum Text; der Treiber folgt dem Text.
- **Lastschalter (`power-gpios`):** Init schaltet aus und spricht den Chip nicht an. `sample_fetch` schaltet ein, wartet `power-on-delay-ms`, fragt die Manufacturer-ID ab, bis der Chip antwortet (`CONFIG_FDC1004_POWER_UP_TIMEOUT_MS`), schreibt die komplette Konfiguration neu, misst und schaltet in jedem Fall wieder aus. Ein fehlender Chip fällt erst beim Messen auf (`-EIO`), nicht beim Booten.
- **Ohne Lastschalter:** Init prüft die IDs und konfiguriert. Fehlt der Chip, schlägt das Init fehl (`device_is_ready()` = false). Der Chip bleibt im Standby (typ. 29 µA, max. 70 µA laut Datenblatt).
- **CAPDAC:** wird nur mit `FDC1004_CHB_CAPDAC` geschrieben. Bei Differenzmessung wirkt er laut Datenblatt nicht; ob er bei CHB = `b111` wirkt, beschreibt das Datenblatt nicht eindeutig.
- **Power-Management:** `PM_DEVICE`-Aktionen: Suspend/Turn-Off schalten den Lastschalter aus (ohne Lastschalter: laufende Dauermessung beenden). `sample_fetch` im Suspend liefert `-EIO`.
- **I²C-Bus:** Liegen die Pull-ups hinter dem Lastschalter, hat der Bus bei ausgeschaltetem FDC1004 keine Pull-ups. Andere I²C-Geräte am selben Bus funktionieren dann nur während einer FDC1004-Messung. Beim TankBee ist der Bus deshalb für den FDC1004 reserviert.
- **Nicht umgesetzt:** Offset- und Gain-Kalibrierregister (0x0D–0x14), Dauermessung (REPEAT), Interrupt (der FDC1004 hat keinen Interrupt-Pin).

## Beispiel bauen

```bash
cd firmware/tankbee_nrf/drivers/sensor/fdc1004/samples/fdc1004_beispiel
~/.vscode/extensions/nordic-semiconductor.nrf-connect-*/platform/nrfutil/bin/nrfutil-sdk-manager \
  toolchain launch --ncs-version v3.4.1 -- \
  env ZEPHYR_BASE=$HOME/ncs/v3.4.1/zephyr west build -b xiao_ble -d build .
```

Ergebnis: `build/fdc1004_beispiel/zephyr/zephyr.uf2`. Das Beispiel gibt LEVEL/RL/RE im Sekundentakt über die USB-Konsole aus (Standard-Konsole des Boards `xiao_ble`, kein Stromsparen).

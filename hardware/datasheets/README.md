# Datenblätter

Herstellerunterlagen der verbauten Bauteile. Der Ordner steht in `.gitignore`: neue Datenblätter bleiben lokal, nur die schon früher eingecheckten sind im Repo (diese README per `git add -f`).

## Nicht im Repo

| Datei | Grund | Download |
|---|---|---|
| `Esp32-s3_technical_reference_manual_en.pdf` | 13 MB, seit 2026-12-23 nicht mehr getrackt | https://documentation.espressif.com/esp32-s3_technical_reference_manual_en.pdf (lokal lag Version 1.2) |
| `Seeed_XIAO-nRF52840-Sense_EU-DoC.pdf` | neu, bleibt lokal (2026-12-24) | https://files.seeedstudio.com/Seeed_Certificate/documents_certificate/102010469-EUDOC.pdf |
| `Seeed_XIAO-nRF52840-Sense_CE-Pruefbescheinigung.pdf` | neu, bleibt lokal (2026-12-24) | https://files.seeedstudio.com/Seeed_Certificate/documents_certificate/102010469-CE.pdf |

Weitere Datenblätter über 10 MB ebenso behandeln: `tools/check-structure.sh` warnt bei getrackten Dateien über 10 MB.

## CE und Funk: XIAO nRF52840 Sense (GasBee nRF)

Seeed-Artikel 102010469, beide Dokumente zusammen aufbewahren:

- **EU-Konformitätserklärung** (Seeed, 2022-04-27): RED 2014/53/EU und RoHS 2011/65/EU. Aufgeführt sind EN 55032, EN 55035, EN 301 489-1/-17 und EN IEC 63000, die Funknorm EN 300 328 fehlt dort.
- **CE-Prüfbescheinigung** (Shenzhen Accurate Technology, Nr. SZNS1220114-02176E, Datum dort „02/10/2022“): zusätzlich Funk EN 300 328 V2.2.2, Sicherheit EN 62368-1 und Exposition EN 62479/EN 50663.
- Alle Prüfberichte (28 MB, nicht abgelegt): https://files.seeedstudio.com/wiki/XIAO-BLE/XIAO-nRF52840-Sense-Certification.zip

Die Dokumente gelten für den XIAO, nicht für die GasBee als fertiges Gerät.

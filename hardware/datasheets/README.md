# Datenblätter

Herstellerunterlagen der verbauten Bauteile. Der Ordner steht in `.gitignore`: neue Datenblätter bleiben lokal, nur die schon früher eingecheckten sind im Repo (diese README per `git add -f`).

## Nicht im Repo

| Datei | Grund | Download |
|---|---|---|
| `Esp32-s3_technical_reference_manual_en.pdf` | 13 MB, seit 2026-12-23 nicht mehr getrackt | https://documentation.espressif.com/esp32-s3_technical_reference_manual_en.pdf (lokal lag Version 1.2) |

Weitere Datenblätter über 10 MB ebenso behandeln: `tools/check-structure.sh` warnt bei getrackten Dateien über 10 MB.

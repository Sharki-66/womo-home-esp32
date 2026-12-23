# Display-Werkzeuge

| Datei | Zweck |
|---|---|
| `buzzer_studio.html` | Töne für den Buzzer im Browser entwerfen |
| `MaterialSymbolsOutlined.ttf` | Ausgangsschrift der Icon-Fonts, **nicht im Repo** (10 MB, siehe unten) |

## Material Symbols (Icon-Fonts)

Die Icon-Fonts `main/gui/fonts/lv_font_material_16.c` und `lv_font_material_24.c` sind mit `lv_font_conv` aus der variablen Schrift „Material Symbols Outlined“ erzeugt (Google, Apache-2.0-Lizenz). Gebraucht wird die Schrift nur, wenn Icons dazukommen.

Download (seit 2026-12-23 nicht mehr im Repo, per `.gitignore` ausgeschlossen):

```bash
curl -L -o MaterialSymbolsOutlined.ttf \
  "https://raw.githubusercontent.com/google/material-design-icons/master/variablefont/MaterialSymbolsOutlined%5BFILL%2CGRAD%2Copsz%2Cwght%5D.ttf"
```

Die bisher genutzte Fassung war Version 2.929 (laut `fc-scan`). Eine neuere Fassung kann Glyphen anders zeichnen, deshalb neu erzeugte Fonts am Display prüfen.

Neu erzeugen: Befehl mit allen Optionen und der Codepoint-Liste steht im Kopf von `lv_font_material_16.c` bzw. `_24.c`. Neue Icons an `--range` anhängen und in beiden Größen erzeugen. Die Konstanten für die Icons stehen in `main/display_config.h`.

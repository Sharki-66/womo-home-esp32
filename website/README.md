# WoMoHome – Projekt-Website

Statische Projektseite (Astro 6 + Tailwind 4), gehostet auf Netlify.
Build-Konfiguration: `../netlify.toml` (Basis `website/`, Ausgabe `dist/`).

## Seiten

| Datei | Inhalt |
|---|---|
| `src/pages/index.astro` | Startseite: Komponenten, Features, Selbstbau, Kaufen, FAQ, Kontakt |
| `src/pages/horizont.astro` | Demo des künstlichen Horizonts (simulierte Daten) |
| `src/pages/schaltplan.astro` | Sensorboard-Schaltplan (`public/Sensorboard.svg`) |
| `src/pages/impressum.astro` | Impressum + Haftungsausschluss |
| `src/pages/datenschutz.astro` | Datenschutzerklärung |
| `src/layouts/Layout.astro` | Gemeinsames Layout, Tag/Nacht-Theme |
| `netlify/functions/counter.mjs` | Besucherzähler (`/api/counter`, Netlify Blobs; eindeutige Besucher pro Tag per Hash mit Tages-Salt, keine IP gespeichert) |

## Inhalte aktuell halten

- Abschnitt „Gassensoren“ (`#gassensoren` in `index.astro`): unterstützte und geplante Waagen. Status erst auf
  „unterstützt“ setzen, wenn die Anbindung auf der Hardware läuft.
- Feature-Texte und Hardware-Liste in `index.astro` bei Firmware-Änderungen mitziehen
  (Quellen: `firmware/*/README.md`, `firmware/*/memory-bank/progress.md`).
- Schaltplan-SVG nach Änderungen am KiCad-Projekt neu exportieren und an beide Stellen kopieren:

  ```sh
  kicad-cli sch export svg -o <ziel> hardware/schematics/Sensorboard/Sensorboard.kicad_sch
  # -> hardware/schematics/Sensorboard/Sensorboard.svg und website/public/Sensorboard.svg
  ```

  Revision und KiCad-Version in `schaltplan.astro` anpassen.

- Abschnitt „Mechanik & Einbau“ (`#mechanik` in `index.astro`): Renderbilder und Zeichnungs-PDFs
  liegen in `public/mechanik/`. Nach Änderungen an den FreeCAD-Modellen (`hardware/3D-Druck/*`) die PDFs von dort neu hineinkopieren **und die
  Renderbilder erneuern** (sonst zeigt die Seite die alte Geometrie, so geschehen beim BME680-Halter).
  Kartenbilder BME680-Halter und Klemmrahmen sind Screenshots der GLB per model-viewer in Chromium
  headless (`--default-background-color=00000000`): Druckteil allein in Anthrazit (Nachbarteile per
  Alpha 0 ausgeblendet), Orbit BME `-40deg 60deg`, Rahmen `-25deg 45deg`; Rückansicht
  `display-klemmrahmen-einbau.png` mit Nachbarteilen, Orbit `155deg 125deg`. Auf Inhalt zugeschnitten.
  Display-Halter = Klemmrahmen aus `Display-Halter-flach/` (seit 2026-12-13, ersetzt Wandrahmen + Träger).
  STL/STEP werden nicht kopiert, sondern per GitHub-Link auf die Hardware-Ordner verlinkt.
- 3D-Ansicht je Mechanik-Karte: `@google/model-viewer` (Apache 2.0), wird erst beim Klick auf
  „3D-Ansicht“ nachgeladen (eigenes Chunk ~1 MB). Modelle als GLB in `public/mechanik/3d/`, erzeugt mit
  `hardware/3D-Druck/export_glb.py` (Hauptteil deckend, Nachbarteile halbtransparent, Farben aus der FCStd).
  Nach Modelländerungen neu exportieren:
  `/snap/bin/freecad.cmd -c "exec(open('<repo>/hardware/3D-Druck/export_glb.py').read())"`

## Befehle

| Befehl | Aktion |
|---|---|
| `npm install` | Abhängigkeiten installieren |
| `npm run dev` | Entwicklungsserver auf `localhost:4321` |
| `npm run build` | Produktions-Build nach `./dist/` |
| `npm run preview` | Build lokal ansehen |

Der Besucherzähler läuft nur auf Netlify (bzw. mit `netlify dev`), lokal bleibt die Zeile leer.

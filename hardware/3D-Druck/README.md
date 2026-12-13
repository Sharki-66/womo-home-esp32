# 3D-Druckteile

| Ordner | Inhalt |
|---|---|
| `BME680-Halter/` | Sensorhalter für das BME680-Modul (Innenklima/IAQ), Panelmontage in 10-mm-MDF, Bohrung Ø20, Halt durch Sägezahnrippen + 2 Federzungen mit Rastnase (eindrücken, rastet hinter der Platte). Material PETG (kein ASA wegen Ausgasung). Kopf = flache Kammer vor dem Panel (Ø26 × 7 mm, Raster 0,8/2,5 mm + 10 Randschlitze), Boden zum Rohr geschlossen: Sensornase misst nur Raumluft, Nasenschlitz hinten abdichten. Druck Raster auf dem Bett, komplett ohne Stützen. Geometrie parametrisch in `BME680_Sensorhalter_build.py`. |
| `Display-Halter/` | Wandrahmen + Displayträger für das Waveshare ESP32-S3-Touch-LCD-7 als Ersatz für das Schaudt LT 45X. Montage nur von vorne: Träger oben in die Taschen einstecken, unten einschwenken, mit 2× M3 × 16 von unten sichern. Träger 170 × 95 mm; das Sensorboard liegt mit der Lötseite auf 4 angeformten Vierkanten 8 × 8 × 3 mm (H1–H4), keine Abstandshalter. Träger nur mit Stützmaterial druckbar (Vierkante hinten, Dome vorne). |
| `Display-Halter-flach/` | Alternative: Glas liegt direkt auf dem Panelholz, Modul steckt im Ausschnitt (172 × 99,2 mm, bisheriger Ausschnitt unten um 6,2 mm erweitert, 2 Griffmulden). Klemmrahmen Rev B (2026-12-13): 218,96 × 136,76 × 3,6 mm, Band 13 mm rundum, Lippe nur 3 mm über das Glas (schwarzer Rand bleibt Touchfläche), Fase 2 × 45°, 8 Senkschrauben Spax 3,0 × 12 (oben/unten je Ecke + Mitte, seitlich mittig, alle 5 mm neben der Glaskante). Rev A (199 × 125 × 2,4, 4 Schrauben) war zu weich, Bohrungen saßen außermittig. Geometrie per Skript `Klemmrahmen_build.py`. Druck PETG, Vorderseite aufs Bett, ohne Stützen. Sensorboard an den Display-Laschen auf Gewindebolzen M3 × 8. |

Je Ordner: FreeCAD-Modell (`.FCStd`) mit Zeichnungsblatt, Zeichnung als PDF/SVG, Druckdateien (`.stl`) und STEP.

`export_glb.py` erzeugt die 3D-Ansichten für die Website (`website/public/mechanik/3d/*.glb`, auch die Gaswaage aus
`hardware/Gaswaage/`). Welche Objekte Haupt- und welche Nachbarteile sind, steht in `MODELLE` im Skript. Druckteile (BME680-Halter, Klemmrahmen) werden einheitlich anthrazit exportiert (`DRUCKTEIL_FARBE`), unabhängig von der Farbe in FreeCAD. Aufruf ohne GUI:
`/snap/bin/freecad.cmd -c "exec(open('/home/hajo/womo-home-esp32/hardware/3D-Druck/export_glb.py').read())"`

## Lizenz

© 2026 Hajo Harms

Diese Konstruktionen (FreeCAD-Modelle, Zeichnungen, STL- und STEP-Dateien) sind lizenziert unter der
**CERN Open Hardware Licence Version 2 – Permissive (CERN-OHL-P v2)**:
https://ohwr.org/cern_ohl_p_v2.txt

Es gilt wie für die übrige Hardware im Projekt (Sensorboard): Nachbau, Änderung und Weitergabe sind erlaubt,
der Urheberhinweis muss erhalten bleiben. Nachbau und Einbau erfolgen auf eigene Gefahr.

#!/usr/bin/env python3
"""Nutzen (Panel) aus GasBee-nRF und TankBee-nRF für eine gemeinsame JLCPCB-Bestellung.

Aufruf (KiKit in eigener venv, siehe README.md):
    ~/.local/share/kikit-venv/bin/python nutzen.py

Aufbau (Ansicht von oben):
    [Rand 5 mm] 2 mm [GasBee] 2 mm [TankBee] 2 mm [Rand 5 mm]
Stege mit Mousebites nur an den senkrechten Kanten, weil unten die JST-Stecker
rund 7 mm über die Kante ragen und SW1 links rund 1,3 mm übersteht.
"""
import re
from pathlib import Path

from kikit import panelize
from kikit.annotations import TabAnnotation
from kikit.panelize_ui_impl import polygonToSubstrate
from kikit.units import mm
import pcbnew
from shapely.geometry import box

HIER = Path(__file__).resolve().parent
SCHEMATICS = HIER.parent.parent
BOARDS = [
    # (Datei, Referenz-Offset, Suffix für Namen ohne Nummer)
    (SCHEMATICS / "GasBee/GasBee-nRF/GasBee-nRF.kicad_pcb", 100, "_GB"),
    (SCHEMATICS / "TankBee/TankBee-nRF/TankBee-nRF.kicad_pcb", 200, "_TB"),
]
AUSGABE = HIER / "WoMo-Bees.kicad_pcb"

ABSTAND = 2 * mm         # Fräsabstand zwischen Platinen und zu den Rändern
RAND = 5 * mm            # Randstreifen links/rechts (Werkzeugbohrungen, Passmarken)
STEG_BREITE = 3 * mm
STEG_Y = [4 * mm, 15 * mm, 33 * mm]   # Stegmitten ab Oberkante der Platine
# SW1 steht links ca. 20-30 mm unter der Oberkante über -> dort keine Stege
UEBERSTAND = 8 * mm      # Stecker ragen bis 7,2 mm über die Kante hinaus


def ref_umbenenner(offset, suffix):
    def umbenennen(_seq, ref):
        m = re.fullmatch(r"([A-Za-z]+)(\d+)", ref)
        if m:
            return f"{m.group(1)}{offset + int(m.group(2))}"
        return ref + suffix
    return umbenennen


def main():
    panel = panelize.Panel(str(AUSGABE))
    erste = pcbnew.LoadBoard(str(BOARDS[0][0]))
    panel.inheritDesignSettings(erste)
    panel.inheritProperties(erste)
    panel.inheritLayerNames(erste)

    x = 0
    for datei, offset, suffix in BOARDS:
        bbox = panel.appendBoard(
            str(datei), pcbnew.VECTOR2I(x, 0),
            origin=panelize.Origin.TopLeft,
            tolerance=UEBERSTAND,
            refRenamer=ref_umbenenner(offset, suffix),
            bakeRef=True,
            # Regeln beider Projekte sind identisch (geprüft), nur die erste übernehmen
            inheritDrc=(offset == BOARDS[0][1]))
        x = bbox.GetRight() + ABSTAND

    # Platzhalter für die Randstreifen, damit die Stege bis dorthin reichen
    minx, miny, maxx, maxy = panel.boardsBBox()
    breite = 1 * mm
    rahmen = [
        polygonToSubstrate(box(minx - 2 * ABSTAND - breite, miny, minx - 2 * ABSTAND, maxy)),
        polygonToSubstrate(box(maxx + 2 * ABSTAND, miny, maxx + 2 * ABSTAND + breite, maxy)),
    ]
    panel.buildPartitionLineFromBB(rahmen)

    # Stege an linker und rechter Kante jeder Platine
    panel.clearTabsAnnotations()
    for s in panel.substrates:
        sx0, sy0, sx1, _ = s.bounds()
        for y in STEG_Y:
            s.annotations.append(TabAnnotation(None, (sx0, sy0 + y), [1, 0], STEG_BREITE))
            s.annotations.append(TabAnnotation(None, (sx1, sy0 + y), [-1, 0], STEG_BREITE))
    schnitte = panel.buildTabsFromAnnotations(fillet=1 * mm)

    panel.makeRailsLr(RAND, hspace=ABSTAND)
    panel.addMillFillets(1 * mm)

    # Werkzeugbohrungen (JLC-Vorgabe 1,152 mm) und Passmarken in den Rändern
    panel.addCornerTooling(4, int(RAND / 2), int(2.5 * mm), int(1.152 * mm), solderMaskMargin=int(1.3 * mm))
    panel.addCornerFiducials(3, int(RAND / 2), int(6.5 * mm), int(1 * mm), int(2 * mm))

    panel.makeMouseBites(schnitte, diameter=0.5 * mm, spacing=0.8 * mm,
                         offset=0.25 * mm, prolongation=0.5 * mm)
    # KiKit-Elemente (Passmarken, Bohrungen) nicht in Stückliste/Bestückungsdatei
    for fp in panel.board.GetFootprints():
        if fp.GetReference().startswith("KiKit_"):
            fp.SetExcludedFromBOM(True)
            fp.SetExcludedFromPosFiles(True)
    panel.save(refillAllZones=True)
    print("Nutzen gespeichert:", AUSGABE)
    minx, miny, maxx, maxy = panel.panelBBox()
    print(f"Größe: {(maxx - minx) / mm:.2f} x {(maxy - miny) / mm:.2f} mm")


if __name__ == "__main__":
    main()

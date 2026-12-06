# -*- coding: utf-8 -*-
"""Parametrischer Aufbau des BME680-Sensorhalters (Panelmontage).

Ausführen in FreeCAD (Makro oder Python-Konsole) mit geöffnetem
BME680_Sensorhalter.FCStd: ersetzt die Form von 'Sensorhalter' und
'Splint_Filament'. Die TechDraw-Ansichten bleiben verknüpft, die
Maß-Referenzen (Vertex-Nummern) müssen danach ggf. neu gesetzt werden.

Koordinaten: z = 0 Unterkante Kopfring (Anlage am Panel), Rohr nach -z,
Kopf nach +z. Platinenebene = XZ-Ebene (Nut bei y = -1,7 ... 0,2).
Druckrichtung: Rohrende auf dem Druckbett, Kopf oben.
"""
import math

import FreeCAD as App
import Part

V = App.Vector

# --- Rohr / Bohrung -------------------------------------------------------
L_ROHR = 17.6        # Rohrlänge (Panel ca. 10 mm + Platine)
R_ROHR = 10.0        # Rohr außen Ø20 = Forstner-Bohrung im Panel
R_BOHRUNG = 8.5      # Bohrung innen Ø17 = Nutgrund (Platine 16 mm breit)

# --- Führungsnuten (Rippen je Seite, Nut dazwischen) ----------------------
RIPPE_X = 7.0                    # Rippen-Innenkante (|x|)
RIPPEN_Y = [(-2.9, -1.7),        # Rippe vorne
            (0.2, 1.4)]          # Rippe hinten -> Nut 1,9 mm (y -1,7 .. 0,2)

# --- Splint (1,75-mm-Filament) --------------------------------------------
SPLINT_D = 2.0                   # Querbohrung
SPLINT_Y = -0.75                 # Mitte Nut
SPLINT_Z = -L_ROHR + 2.5         # 2,5 mm über Rohrende
SPLINT_FIL_D = 1.75

# --- Kopf -----------------------------------------------------------------
R_KOPF = 13.0        # Kopf außen Ø26
WAND_KOPF = 1.6
R_KOPF_IN = R_KOPF - WAND_KOPF
BODEN = 1.2          # Boden zwischen Bohrung und Kopfinnenraum
NASE_X = (-2.8, 2.8)             # Durchbruch für Platinennase (5 x 4,5 mm)
NASE_Y = (-1.85, 1.28)

# Kopfinnenraum stützfrei: Schnittmenge aus Innenkugel und 45°-Kegel.
# Liegt die Kegelspitze über der Außenkugel, entsteht oben eine
# Mittelöffnung (KEGEL_SPITZE 14,0 -> Ø2,1; R_KOPF_IN*sqrt(2) -> Kamin
# tangential an die Innenkugel).
KEGEL_SPITZE = 14.0

# Lochkranz oben (senkrechte Bohrungen in den Kegel, überhangfrei)
LOCH_N = 6
LOCH_D = 2.0
LOCH_R = 3.5
LOCH_WINKEL0 = 0.0

# Bohrungsdecke als Satteldach (45° in y), First = flacher Anschlagstreifen
# über der Platinenoberkante (z = 0). Streifen deckt Platine + Bauteile
# (y -2,05 .. 2,05) mit Luft ab, wird als kurze Brücke gedruckt.
ANSCHLAG_Y = (-2.3, 2.3)

# --- Lüftungsschlitze -----------------------------------------------------
SCHLITZ_N = 10
SCHLITZ_WINKEL0 = 18.0           # Grad, Versatz zu den Nuten (x-Achse)
SCHLITZ_B = 1.6
SCHLITZ_Z = (2.2, 8.0)           # Unterkante / Beginn 45°-Dach


def _schlitz_cutter():
    """Ein Schlitz mit 45°-Dach, radial entlang +x."""
    b = SCHLITZ_B / 2
    z0, z1 = SCHLITZ_Z
    pts = [V(0, -b, z0), V(0, b, z0), V(0, b, z1), V(0, 0, z1 + b),
           V(0, -b, z1), V(0, -b, z0)]
    prof = Part.Face(Part.makePolygon(pts))
    prof.translate(V(5.0, 0, 0))
    return prof.extrude(V(R_KOPF + 5.0, 0, 0))


def build_halter():
    # Grundkörper: Rohr + Kopfhalbkugel
    rohr = Part.makeCylinder(R_ROHR, L_ROHR, V(0, 0, -L_ROHR))
    halb = Part.makeBox(4 * R_KOPF, 4 * R_KOPF, R_KOPF + 1,
                        V(-2 * R_KOPF, -2 * R_KOPF, 0))
    kopf = Part.makeSphere(R_KOPF).common(halb)
    body = rohr.fuse(kopf)

    # Bohrung bis Unterkante Kopfring
    body = body.cut(Part.makeCylinder(R_BOHRUNG, L_ROHR + 1,
                                      V(0, 0, -L_ROHR - 1)))

    # Rippen der Führungsnuten
    rippen = []
    for sx in (1, -1):
        for y0, y1 in RIPPEN_Y:
            x0 = RIPPE_X if sx > 0 else -R_BOHRUNG - 0.5
            rippen.append(Part.makeBox(R_BOHRUNG + 0.5 - RIPPE_X, y1 - y0,
                                       L_ROHR, V(x0, y0, -L_ROHR)))
    rippen = Part.makeCompound(rippen).common(
        Part.makeCylinder(R_ROHR, L_ROHR, V(0, 0, -L_ROHR)))
    body = body.fuse(rippen)

    # Bohrungsdecke: Satteldach füllen (Raum über den Dachflächen massiv)
    tiefe = R_BOHRUNG + 1
    y0, y1 = ANSCHLAG_Y
    dach_frei = Part.Face(Part.makePolygon([
        V(0, y0, 0), V(0, y1, 0), V(0, y1 + tiefe, -tiefe),
        V(0, y0 - tiefe, -tiefe), V(0, y0, 0)]))
    dach_frei.translate(V(-R_BOHRUNG - 1, 0, 0))
    dach_frei = dach_frei.extrude(V(2 * R_BOHRUNG + 2, 0, 0))
    dach = Part.makeCylinder(R_BOHRUNG + 0.1, tiefe, V(0, 0, -tiefe)).cut(dach_frei)
    body = body.fuse(dach)

    # Kopfinnenraum: Innenkugel ∩ 45°-Kegel (stützfrei)
    zone = Part.makeSphere(R_KOPF_IN).common(
        Part.makeBox(4 * R_KOPF, 4 * R_KOPF, R_KOPF,
                     V(-2 * R_KOPF, -2 * R_KOPF, BODEN)))
    kegel = Part.makeCone(KEGEL_SPITZE - BODEN, 0, KEGEL_SPITZE - BODEN,
                          V(0, 0, BODEN))
    innen = zone.common(kegel)
    # Oberhalb des unteren Schnittpunkts Kegel/Innenkugel nur Kegel, sonst
    # bliebe oben eine flache Kugelkappe als Überhang stehen. Durchstößt die
    # Spitze die Außenkugel, entsteht so die Mittelöffnung.
    disk = 2 * R_KOPF_IN ** 2 - KEGEL_SPITZE ** 2
    if disk >= 0:
        z_u = (KEGEL_SPITZE - math.sqrt(disk)) / 2
        innen = innen.fuse(kegel.common(Part.makeBox(
            4 * R_KOPF, 4 * R_KOPF, 2 * R_KOPF, V(-2 * R_KOPF, -2 * R_KOPF, z_u))))
    body = body.cut(innen)

    # Lochkranz oben
    loecher = []
    for k in range(LOCH_N):
        a = math.radians(LOCH_WINKEL0 + k * 360 / LOCH_N)
        loecher.append(Part.makeCylinder(
            LOCH_D / 2, R_KOPF, V(LOCH_R * math.cos(a), LOCH_R * math.sin(a), BODEN)))
    if loecher:
        body = body.cut(Part.makeCompound(loecher))

    # Durchbruch Platinennase im Boden
    body = body.cut(Part.makeBox(NASE_X[1] - NASE_X[0], NASE_Y[1] - NASE_Y[0],
                                 BODEN + 0.2, V(NASE_X[0], NASE_Y[0], -0.1)))

    # Splint-Querbohrung
    body = body.cut(Part.makeCylinder(SPLINT_D / 2, 2 * R_ROHR + 2,
                                      V(-R_ROHR - 1, SPLINT_Y, SPLINT_Z),
                                      V(1, 0, 0)))

    # Lüftungsschlitze
    cutter = _schlitz_cutter()
    schlitze = []
    for k in range(SCHLITZ_N):
        c = cutter.copy()
        c.rotate(V(0, 0, 0), V(0, 0, 1), SCHLITZ_WINKEL0 + k * 360 / SCHLITZ_N)
        schlitze.append(c)
    body = body.cut(Part.makeCompound(schlitze))

    # Flächen zusammenfassen nur, wenn das Ergebnis gültig bleibt
    # (removeSplitter beschädigt die Form bei manchen Parametern)
    sauber = body.copy().removeSplitter()
    if sauber.isValid() and abs(sauber.Volume - body.Volume) < 1e-3:
        return sauber
    return body


def build_splint():
    laenge = 2 * R_ROHR + 2
    return Part.makeCylinder(SPLINT_FIL_D / 2, laenge,
                             V(-laenge / 2, SPLINT_Y, SPLINT_Z), V(1, 0, 0))


def apply(doc=None):
    doc = doc or App.ActiveDocument
    doc.getObject("Sensorhalter").Shape = build_halter()
    doc.getObject("Splint_Filament").Shape = build_splint()
    doc.recompute()


if __name__ in ("__main__", "BME680_Sensorhalter_build"):
    if App.ActiveDocument and App.ActiveDocument.getObject("Sensorhalter"):
        apply()

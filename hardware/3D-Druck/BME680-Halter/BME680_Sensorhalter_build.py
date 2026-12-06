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
L_ROHR = 22.0        # Rohrlänge (Panel 10 mm + Federzungen dahinter)
R_ROHR = 10.0        # Rohr außen Ø20 = Forstner-Bohrung im Panel
R_BOHRUNG = 8.5      # Bohrung innen Ø17 = Nutgrund (Platine 16 mm breit)

# --- Führungsnuten (Rippen je Seite, Nut dazwischen) ----------------------
RIPPE_X = 7.0                    # Rippen-Innenkante (|x|)
RIPPEN_Y = [(-2.9, -1.7),        # Rippe vorne
            (0.2, 1.4)]          # Rippe hinten -> Nut 1,9 mm (y -1,7 .. 0,2)

# --- Splint (1,75-mm-Filament) --------------------------------------------
SPLINT_D = 2.0                   # Querbohrung
SPLINT_Y = -0.75                 # Mitte Nut
SPLINT_Z = -15.1                 # fest an der Platinenunterkante (z -14),
                                 # nicht an das Rohrende gekoppelt
SPLINT_FIL_D = 1.75

# --- Befestigung in der Wand (MDF) ----------------------------------------
PANEL_DICKE = 10.0
RAST_SPIEL = 0.1                 # Rastfläche 0,1 mm hinter der Plattenrückseite

# Sägezahn-Rippen im Plattenbereich (Haupthalt). Schräge zum Rohrende,
# Stufe zum Kopf (beim Druck oben, überhangfrei).
ZAHN_WINKEL = [0, 60, 120, 180, 240, 300]
ZAHN_B = 1.2                     # Rippenbreite tangential
ZAHN_H = 0.3                     # Zahnhöhe über Ø20
ZAHN_TEILUNG = 1.5
ZAHN_Z = (-9.8, -0.8)

# Federzungen mit Rastnase (Zusatzsicherung). Fuß unten (Rohrende),
# freies Ende oben an der Plattenrückseite.
ZUNGE_WINKEL = [90, 270]         # 90° versetzt zu den Platinennuten
ZUNGE_B = 4.0
ZUNGE_SPALT = 0.8                # Schlitzbreite
ZUNGE_FUSS_Z = -L_ROHR + 2.0     # 2 mm Ring am Rohrende bleibt stehen
ZUNGE_DICKE_FUSS = 1.5
ZUNGE_DICKE_SPITZE = 1.0
ZUNGE_SPALT_OBEN = 0.5           # Luft über der Zunge (Dach 45°)
RAST_NASE_R = 10.4               # 0,4 mm Überstand
RAST_RAMPE = 30.0                # Einführschräge, Grad zur Rohrachse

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


def _zahnrippe():
    """Eine Sägezahn-Rippe radial entlang +x (Profil in x-z, Breite in y)."""
    z0, z1 = ZAHN_Z
    n = int(round((z1 - z0) / ZAHN_TEILUNG))
    r0, r1 = R_ROHR, R_ROHR + ZAHN_H
    pts = [V(r0 - 0.2, 0, z0 - 0.2), V(r0, 0, z0)]   # Fuß 45°, kein Überhang
    for i in range(n):
        z = z0 + (i + 1) * ZAHN_TEILUNG
        pts += [V(r1, 0, z)]
        if i < n - 1:
            pts += [V(r0, 0, z)]
    pts += [V(r0 - 0.2, 0, z0 + n * ZAHN_TEILUNG), V(r0 - 0.2, 0, z0 - 0.2)]
    prof = Part.Face(Part.makePolygon(pts))
    prof.translate(V(0, -ZAHN_B / 2, 0))
    return prof.extrude(V(0, ZAHN_B, 0))


def _zungen_teile():
    """Schnittkörper und Rastnase einer Federzunge radial entlang +x."""
    b = ZUNGE_B / 2
    s = ZUNGE_SPALT
    w = b + s
    z_f = ZUNGE_FUSS_Z
    z_t = -PANEL_DICKE - RAST_SPIEL          # Oberkante Zunge = Rastfläche
    z_g = z_t + ZUNGE_SPALT_OBEN
    x0, x1 = R_BOHRUNG - 0.5, R_ROHR + 1.0

    schnitt = []
    # Seitliche Schlitze mit halbrundem Fuß
    for yc in (b + s / 2, -b - s / 2):
        schnitt.append(Part.makeBox(x1 - x0, s, z_g - z_f - s / 2,
                                    V(x0, yc - s / 2, z_f + s / 2)))
        schnitt.append(Part.makeCylinder(s / 2, x1 - x0, V(x0, yc, z_f + s / 2),
                                         V(1, 0, 0)))
    # Spalt über der Zunge mit 45°-Dach
    dach = Part.Face(Part.makePolygon([
        V(0, -w, z_t), V(0, w, z_t), V(0, w, z_g), V(0, 0, z_g + w),
        V(0, -w, z_g), V(0, -w, z_t)]))
    dach.translate(V(x0, 0, 0))
    schnitt.append(dach.extrude(V(x1 - x0, 0, 0)))
    # Zunge innen nach oben dünner (Keil)
    keil = Part.Face(Part.makePolygon([
        V(x0, 0, z_f), V(R_ROHR - ZUNGE_DICKE_FUSS, 0, z_f),
        V(R_ROHR - ZUNGE_DICKE_SPITZE, 0, z_t), V(x0, 0, z_t), V(x0, 0, z_f)]))
    keil.translate(V(0, -b, 0))
    schnitt.append(keil.extrude(V(0, 2 * b, 0)))

    # Rastnase: rotationssymmetrisch (Außenkontur R_NASE), auf Zungenbreite
    z_r1 = z_t - 0.3
    z_r0 = z_r1 - (RAST_NASE_R - R_ROHR) / math.tan(math.radians(RAST_RAMPE))
    r_in = R_ROHR - 0.3              # Nasenfuß liegt ganz auf der Zunge
    prof = Part.Face(Part.makePolygon([
        V(r_in, 0, z_r0), V(R_ROHR, 0, z_r0), V(RAST_NASE_R, 0, z_r1),
        V(RAST_NASE_R, 0, z_t), V(r_in, 0, z_t), V(r_in, 0, z_r0)]))
    ring = prof.revolve(V(0, 0, 0), V(0, 0, 1), 360)
    nase = ring.common(Part.makeBox(x1, 2 * b, z_t - z_r0 + 1,
                                    V(0, -b, z_r0 - 0.5)))
    return schnitt, nase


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

    # Sägezahn-Rippen
    zaehne = []
    for a in ZAHN_WINKEL:
        r = _zahnrippe()
        r.rotate(V(0, 0, 0), V(0, 0, 1), a)
        zaehne.append(r)
    body = body.fuse(Part.makeCompound(zaehne))

    # Federzungen mit Rastnase
    schnitte, nasen = [], []
    for a in ZUNGE_WINKEL:
        schnitt, nase = _zungen_teile()
        for s in schnitt:
            s.rotate(V(0, 0, 0), V(0, 0, 1), a)
            schnitte.append(s)
        nase.rotate(V(0, 0, 0), V(0, 0, 1), a)
        nasen.append(nase)
    body = body.cut(Part.makeCompound(schnitte)).fuse(Part.makeCompound(nasen))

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

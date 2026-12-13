# Klemmrahmen fuer den flachen Displayhalter neu aufbauen (Rev B, 2026-12-13)
#
# Aufruf ohne Oberflaeche:
#   /snap/bin/freecad.cmd -c "exec(open('<Pfad>/Klemmrahmen_build.py').read())"
#
# Aendert im Dokument Display_Halter_flach.FCStd:
#   - Klemmrahmen (Form), Profil (Hilfskoerper fuer die Zeichnung), Params
#   - Masse und Texte der Zeichnung (Eckpunkte werden ueber Koordinaten gesucht)
#   - exportiert Klemmrahmen.stl und Klemmrahmen.step
# Die Zeichnung als PDF/SVG wird mit Klemmrahmen_zeichnung_export.FCMacro
# in FreeCAD mit Oberflaeche ausgegeben (TechDraw-Export braucht die GUI).
import os
import FreeCAD
import Part
import MeshPart
from FreeCAD import Vector as V

HIER = "/home/hajo/womo-home-esp32/hardware/3D-Druck/Display-Halter-flach"
DOC = os.path.join(HIER, "Display_Halter_flach.FCStd")

# ---- Parameter (Werte aus Modell und Nutzervorgaben, siehe README) ----
BAND = 13.0        # Rahmenband neben dem Glas, rundum
UEBERDECK = 3.0    # Lippe auf dem Glas (schwarzer Rand > 11 mm bleibt Touchflaeche)
TASCHE = 0.8       # Taschentiefe (Glas 1,0 gemessen -> 0,2 Vorspannung)
LIPPE_T = 2.8      # Lippendicke -> Rahmen gesamt 3,6 mm
FASE = 2.0         # Fase 45 Grad an der Fenster-Vorderkante
LOCH_ABST = 5.0    # Bohrungsmitte neben der Glaskante (1,5 mm Holz bis zur Griffmulde)
R_AUSSEN = 4.0     # Eckradius aussen
R_FENSTER = 1.5    # Eckradius Fenster
LUFT = 0.2         # Luft Glas in der Tasche je Seite
D_LOCH = 3.4       # Durchgang Spax 3,0
D_KOPF = 6.4       # Senkung oben
PROFIL_X = 50.0    # Lage des Profilschnitts (zwischen den Bohrungen)

d = None
for _d in FreeCAD.listDocuments().values():
    if os.path.abspath(_d.FileName) == os.path.abspath(DOC):
        d = _d
if d is None:
    d = FreeCAD.openDocument(DOC)
gb = d.getObject("Display_Glas").Shape.BoundBox
ztop = TASCHE + LIPPE_T

ox0, ox1 = gb.XMin - BAND, gb.XMax + BAND
oy0, oy1 = gb.YMin - BAND, gb.YMax + BAND
outer = Part.makeBox(ox1 - ox0, oy1 - oy0, ztop, V(ox0, oy0, 0))
outer = outer.makeFillet(R_AUSSEN, [e for e in outer.Edges
                                    if abs(e.Vertexes[0].Z - e.Vertexes[1].Z) > 1])
pocket = Part.makeBox(gb.XLength + 2 * LUFT, gb.YLength + 2 * LUFT, TASCHE + 0.01,
                      V(gb.XMin - LUFT, gb.YMin - LUFT, -0.01))
wx0, wx1 = gb.XMin + UEBERDECK, gb.XMax - UEBERDECK
wy0, wy1 = gb.YMin + UEBERDECK, gb.YMax - UEBERDECK
win = Part.makeBox(wx1 - wx0, wy1 - wy0, 10, V(wx0, wy0, -1))
win = win.makeFillet(R_FENSTER, [e for e in win.Edges
                                 if abs(e.Vertexes[0].Z - e.Vertexes[1].Z) > 1])
r = outer.cut(pocket).cut(win)
fase_kanten = [e for e in r.Edges
               if abs(e.BoundBox.ZMin - ztop) < 1e-6 and abs(e.BoundBox.ZMax - ztop) < 1e-6
               and e.BoundBox.XMin >= wx0 - 1e-6 and e.BoundBox.XMax <= wx1 + 1e-6
               and e.BoundBox.YMin >= wy0 - 1e-6 and e.BoundBox.YMax <= wy1 + 1e-6]
r = r.makeChamfer(FASE, fase_kanten)

# 8 Bohrungen: oben/unten Ecke-Mitte-Ecke, links/rechts mittig
lx0, lx1 = gb.XMin - LOCH_ABST, gb.XMax + LOCH_ABST
ly0, ly1 = gb.YMin - LOCH_ABST, gb.YMax + LOCH_ABST
ymitte = (gb.YMin + gb.YMax) / 2
LOECHER = [(lx0, ly1), (0.0, ly1), (lx1, ly1),
           (lx0, ymitte), (lx1, ymitte),
           (lx0, ly0), (0.0, ly0), (lx1, ly0)]
h_senk = (D_KOPF - D_LOCH) / 2  # 90 Grad Senkung
for x, y in LOECHER:
    r = r.cut(Part.makeCylinder(D_LOCH / 2, ztop + 2, V(x, y, -1)))
    r = r.cut(Part.makeCone(D_LOCH / 2, D_KOPF / 2 + 0.05, h_senk + 0.05, V(x, y, ztop - h_senk)))
r = r.removeSplitter()
assert r.isValid() and len(r.Solids) == 1
d.getObject("Klemmrahmen").Shape = r
d.getObject("Klemmrahmen").Label = "Klemmrahmen (Druckteil, PETG schwarz)"

# Profil (Schnitt 1 mm breit oben bei PROFIL_X, nur fuer die Zeichnung)
schnitt = Part.makeBox(1, oy1 - wy1 + 2, ztop + 2, V(PROFIL_X - 0.5, wy1 - 1, -1))
d.getObject("Profil").Shape = r.common(schnitt)

# Kollisionspruefung mit Glas und Holz, Lage der Bohrungen zum Holz
glas = d.getObject("Display_Glas").Shape
holz = d.getObject("Panelbrett").Shape
print("Rahmen/Glas %.3f mm3, Rahmen/Holz %.3f mm3" % (r.common(glas).Volume, r.common(holz).Volume))
for x, y in LOECHER:
    schaft = Part.makeCylinder(1.5, 10, V(x, y, -10))   # Spax 3,0 im Holz
    rest = schaft.cut(holz).Volume
    print("Bohrung x %7.2f y %7.2f  Schaft ausserhalb Holz %.3f mm3" % (x, y, rest))

# ---- Params-Tabelle ----
P = d.getObject("Params")
def setze(zeile, name, wert, text):
    P.set("A%d" % zeile, "'" + name)
    P.set("B%d" % zeile, str(wert))
    P.set("C%d" % zeile, "'" + text)
setze(9, "R_band", BAND, "Rahmenband neben Glas, rundum (Rev B, vorher 3 seitlich / 7 oben-unten)")
setze(10, "R_loch_abst", LOCH_ABST, "Bohrungsmitte neben Glaskante, rundum (1,5 mm Holz bis Griffmulde)")
setze(13, "R_lippe_t", LIPPE_T, "Lippendicke (Rev B, vorher 1,6) -> Rahmen 3,6 dick")
setze(14, "R_fase", FASE, "Fase 45 Grad Fenster-Vorderkante (Rev B, vorher 1)")
setze(15, "R_schr_X", round(lx1 - lx0, 2), "Bohrungsabstand X Ecken (8 Bohrungen: oben/unten 3, seitlich je 1)")

# ---- Zeichnung ----
d.recompute()

def eckpunkt(view, p3):
    """Index des Eckpunkts der Ansicht, der p3 (3D) am naechsten liegt.
    Eckpunkte liegen relativ zur Mitte der Quellform, unskaliert (am Modell geprueft)."""
    bb = None
    for src in view.Source:
        bb = src.Shape.BoundBox if bb is None else bb.united(src.Shape.BoundBox)
    c = view.projectPoint(bb.Center, False)
    q = view.projectPoint(p3, False)
    qx, qy = q.x - c.x, q.y - c.y
    best = None
    i = 0
    while True:
        try:
            v = view.getVertexByIndex(i)
        except Exception:
            break
        if v is None:
            break
        dd = ((v.Point.x - qx) ** 2 + (v.Point.y - qy) ** 2) ** 0.5
        if best is None or dd < best[0]:
            best = (dd, i)
        i += 1
    return best

def dim_neu(name, view, p1, p2):
    dim = d.getObject(name)
    a, b = eckpunkt(view, p1), eckpunkt(view, p2)
    dim.References2D = [(view, ("Vertex%d" % a[1], "Vertex%d" % b[1]))]
    print("Mass %-10s Vertex%-3d (Abw %.3f) - Vertex%-3d (Abw %.3f)" % (name, a[1], a[0], b[1], b[0]))

# TechDraw rechnet die Ansichten mit Oberflaeche im Hintergrund: warten, sonst
# werden Masse an die alten Eckpunkte gehaengt
if FreeCAD.GuiUp:
    import time
    import FreeCADGui
    for n in ("KR_Vorne", "KR_Seite", "KR_Profil"):
        d.getObject(n).touch()
    d.recompute()
    t0 = time.time()
    while time.time() - t0 < 8:
        FreeCADGui.updateGui()
        time.sleep(0.2)

kv = d.getObject("KR_Vorne")
ks = d.getObject("KR_Seite")
kp = d.getObject("KR_Profil")
dim_neu("KR_B", kv, V(ox0, oy0 + R_AUSSEN, ztop), V(ox1, oy0 + R_AUSSEN, ztop))
dim_neu("KR_H", kv, V(ox0 + R_AUSSEN, oy0, ztop), V(ox0 + R_AUSSEN, oy1, ztop))
dim_neu("KR_FB", kv, V(wx0, wy0 + R_FENSTER, ztop), V(wx1, wy0 + R_FENSTER, ztop))
dim_neu("KR_FH", kv, V(wx0 + R_FENSTER, wy0, ztop), V(wx0 + R_FENSTER, wy1, ztop))
dim_neu("KR_SX", kv, V(lx0 + D_KOPF / 2, ly1, ztop), V(lx1 + D_KOPF / 2, ly1, ztop))
dim_neu("KR_SY", kv, V(lx1 + D_KOPF / 2, ly1, ztop), V(lx1 + D_KOPF / 2, ly0, ztop))
dim_neu("KR_t", ks, V(ox1, oy0 + R_AUSSEN, 0), V(ox1, oy0 + R_AUSSEN, ztop))
dim_neu("PR_t", kp, V(PROFIL_X + 0.5, oy1, 0), V(PROFIL_X + 0.5, oy1, ztop))
dim_neu("PR_tasche", kp, V(PROFIL_X + 0.5, gb.YMax + LUFT, 0), V(PROFIL_X + 0.5, gb.YMax + LUFT, TASCHE))
dim_neu("PR_lippe", kp, V(PROFIL_X + 0.5, wy1, TASCHE), V(PROFIL_X + 0.5, gb.YMax + LUFT, TASCHE))
d.getObject("KR_SY").FormatSpec = "%.2f"
d.getObject("KR_SX").FormatSpec = "%.2f"
# Blattaufteilung A3 fuer den groesseren Rahmen (219 x 137)
for name, x, y in (("KR_Profil", 285, 192), ("Panel_Vorne", 100, 70),
                   ("Titel_Panel", 60, 128), ("Titel_Profil", 322, 252)):
    d.getObject(name).X = x
    d.getObject(name).Y = y
d.getObject("KR_H").X = -113

d.getObject("Titel_Profil").Text = [
    "Profil Lippe  5:1",
    "Tasche 0,8 (Glas 1,0 -> 0,2 Vorspannung)",
    "Lippe 2,8 / Fase 2x45° / Überdeckung Glas 3 mm / Band 13 mm"]
d.getObject("Hinweise").Text = [
    "HINWEISE / DRUCK + MONTAGE (Rev B 13.12.26)",
    "Material: PETG schwarz (nicht PLA, Wohnmobil >50 °C), 100 % Füllung",
    "Schichthöhe 0,2 mm, 4 Perimeter, Vorderseite aufs Bett, ohne Stützen",
    "",
    "Panelbrett 10 mm: bisherigen Ausschnitt 172 x 93 unten um",
    "6,2 mm erweitern -> 172 x 99,2, Ecken R5",
    "2 Griffmulden 12 x 5 x 2 tief links/rechts, 3 mm unter Glaskante",
    "",
    "Sensorboard auf 4 Gewindebolzen M3 x 8 in den Display-Laschen",
    "Kabel vor dem Einsetzen anstecken (Reserve 15-20 cm)",
    "Display einsetzen, Glas liegt auf dem Holz",
    "Rahmen auflegen, 8 Löcher vorbohren, 8x Spax 3,0 x 12 Senkkopf",
    "(3,6 Rahmen + 10 Holz: 16 mm würden hinten durchstehen)",
    "Ausbau: Rahmen ab, Glas an den Griffmulden herausheben",
    "Schwarzer Glasrand (>11 mm) bleibt als Touchfläche frei",
    "Allgemeintoleranz ISO 2768-m"]
t = d.getObject("Template_A3")
et = dict(t.EditableTexts)
et["fc-date"] = "13.12.26"
t.EditableTexts = et
d.recompute()

# ---- Export Druckdateien ----
mesh = MeshPart.meshFromShape(Shape=r, LinearDeflection=0.02, AngularDeflection=0.1, Relative=False)
mesh.write(os.path.join(HIER, "Klemmrahmen.stl"))
r.exportStep(os.path.join(HIER, "Klemmrahmen.step"))
d.save()
bb = r.BoundBox
print("Klemmrahmen %.2f x %.2f x %.2f mm, Volumen %.0f mm3, Bohrungen %d" % (bb.XLength, bb.YLength, bb.ZLength, r.Volume, len(LOECHER)))
print("Bohrungen:", [(round(x, 2), round(y, 2)) for x, y in LOECHER])

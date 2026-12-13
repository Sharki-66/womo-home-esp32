# 3D-Modelle fuer die Website als GLB exportieren (headless, ohne Zusatzpakete)
#
# Aufruf:
#   /snap/bin/freecad.cmd -c "exec(open('/home/hajo/womo-home-esp32/hardware/3D-Druck/export_glb.py').read())"
#
# Je Modell: Hauptteil deckend, Nachbarteile halbtransparent (NACHBAR_ALPHA).
# Farben kommen aus den ShapeAppearance-Daten der FCStd (die GUI wird nicht
# gebraucht). Ausgabe nach website/public/mechanik/3d/<name>.glb.
# Koordinaten: FreeCAD Z-oben, mm  ->  glTF Y-oben, m.
import json
import os
import re
import struct
import zipfile

import FreeCAD
import MeshPart

REPO = "/home/hajo/womo-home-esp32"
OUT = os.path.join(REPO, "website/public/mechanik/3d")
NACHBAR_ALPHA = 0.35
# Druckteile (PETG schwarz) einheitlich anthrazit statt FreeCAD-Farbe; glTF-Farben sind linear
DRUCKTEIL_FARBE = (0.045, 0.045, 0.045)
DRUCKTEILE = {"bme680-halter", "display-klemmrahmen"}  # Gaswaage: Hauptteil ist Trespa, Farbe bleibt
# Tessellierung (Sehnenfehler mm, Winkelfehler rad); Nachbarteile groeber (Dateigroesse)
TOL = (0.05, 0.2)
TOL_NACHBAR = (0.3, 0.5)

# name: (FCStd, Hauptteile, Nachbarteile) – Objektnamen aus dem Modell
MODELLE = {
    "bme680-halter": ("hardware/3D-Druck/BME680-Halter/BME680_Sensorhalter.FCStd",
                      ["Sensorhalter"],
                      ["BME680_Dummy", "Splint_Filament"]),
    "display-klemmrahmen": ("hardware/3D-Druck/Display-Halter-flach/Display_Halter_flach.FCStd",
                            ["Klemmrahmen"],
                            ["Panelbrett", "Display_Glas", "Display_Modul", "M3_Laschen",
                             "Waveshare_Platine", "Abstandshalter", "HAT"]),  # Loetspitzen: 48k Dreiecke, kaum sichtbar
    "gaswaage": ("hardware/Gaswaage/Gaswaage.FCStd",
                 ["Trespaplatte_gefraest"],
                 ["Fuss_1", "Fuss_2", "Fuss_3", "Fuss_4", "Stecker_4pol",
                  "Ader_schwarz_1_2", "Ader_gelb_2_3", "Ader_schwarz_3_4", "Ader_gelb_4_1",
                  "Ader_rot_1_E_", "Ader_rot_2_A_", "Ader_rot_3_Ap", "Ader_rot_4_Ep"]),
}


def farben(pfad):
    """Objektname -> (r, g, b, transparenz) aus GuiDocument.xml + ShapeAppearance-Dateien."""
    z = zipfile.ZipFile(pfad)
    gui = z.read("GuiDocument.xml").decode()
    res = {}
    for m in re.finditer(r'<ViewProvider name="([^"]+)".*?</ViewProvider>', gui, re.S):
        f = re.search(r'name="ShapeAppearance".*?file="([^"]+)"', m.group(0), re.S)
        if not f:
            continue
        b = z.read(f.group(1))
        # Aufbau je Material: ambient, diffuse, specular, emissive (je 4 Byte A,B,G,R),
        # shininess, transparency (float); davor uint32 Anzahl
        a, bl, g, r = b[8:12]
        tr = struct.unpack("<f", b[24:28])[0]
        res[m.group(1)] = (r / 255, g / 255, bl / 255, tr)
    return res


def dreiecke(shape, tol):
    """Tessellieren je BREP-Flaeche, Normalen aus der Flaeche (glatt innerhalb, Kante scharf)."""
    pos, nor, idx = [], [], []
    lin, ang = tol
    for face in shape.Faces:
        # Face.tessellate begrenzt den Winkelfehler nicht (duenne Kabel -> 20k Dreiecke)
        pts, tris = MeshPart.meshFromShape(Shape=face, LinearDeflection=lin,
                                           AngularDeflection=ang, Relative=False).Topology
        if not tris:
            continue
        basis = len(pos)
        umkehr = face.Orientation == "Reversed"
        for p in pts:
            try:
                u, v = face.Surface.parameter(p)
                n = face.Surface.normal(u, v)
                if umkehr:
                    n = -n
            except Exception:
                n = FreeCAD.Vector(0, 0, 1)
            pos.append(p)
            nor.append(n)
        for t in tris:
            idx.append((basis + t[0], basis + t[1], basis + t[2]))
    return pos, nor, idx


def teile(doc, name):
    """(Shape in Weltkoordinaten, Farb-Objektname) – App::Link auf App::Part wird aufgeloest."""
    o = doc.getObject(name)
    if o.TypeId == "App::Link":
        ziel = o.LinkedObject
        if ziel.TypeId == "App::Part":
            for kind in ziel.Group:
                if hasattr(kind, "Shape") and kind.Shape.Solids:
                    s = kind.Shape.copy()
                    s.Placement = o.Placement.multiply(kind.Placement)
                    yield s, kind.Name
            return
        s = ziel.Shape.copy()
        s.Placement = o.Placement
        yield s, ziel.Name
        return
    yield o.Shape, o.Name


def glb_schreiben(datei, meshes):
    """meshes: Liste (name, pos, nor, idx, rgba, transparent)."""
    bin_ = bytearray()
    views, accs, gmeshes, mats, nodes = [], [], [], [], []

    def view(daten, ziel):
        while len(bin_) % 4:
            bin_.append(0)
        views.append({"buffer": 0, "byteOffset": len(bin_), "byteLength": len(daten), "target": ziel})
        bin_.extend(daten)
        return len(views) - 1

    for name, pos, nor, idx, rgba, transp in meshes:
        # FreeCAD (x, y, z) mm -> glTF (x, z, -y) m
        P = [(p.x / 1000, p.z / 1000, -p.y / 1000) for p in pos]
        N = []
        for n in nor:
            l = (n.x ** 2 + n.y ** 2 + n.z ** 2) ** 0.5 or 1
            N.append((n.x / l, n.z / l, -n.y / l))
        mn = [min(c[i] for c in P) for i in range(3)]
        mx = [max(c[i] for c in P) for i in range(3)]
        vp = view(struct.pack("<%df" % (3 * len(P)), *[c for p in P for c in p]), 34962)
        vn = view(struct.pack("<%df" % (3 * len(N)), *[c for n in N for c in n]), 34962)
        vi = view(struct.pack("<%dI" % (3 * len(idx)), *[i for t in idx for i in t]), 34963)
        accs += [
            {"bufferView": vp, "componentType": 5126, "count": len(P), "type": "VEC3", "min": mn, "max": mx},
            {"bufferView": vn, "componentType": 5126, "count": len(N), "type": "VEC3"},
            {"bufferView": vi, "componentType": 5125, "count": 3 * len(idx), "type": "SCALAR"},
        ]
        a0 = len(accs) - 3
        mat = {"name": name, "pbrMetallicRoughness": {"baseColorFactor": list(rgba),
                                                       "metallicFactor": 0.0, "roughnessFactor": 0.6}}
        if transp:
            mat.update({"alphaMode": "BLEND", "doubleSided": True})
        mats.append(mat)
        gmeshes.append({"name": name, "primitives": [{"attributes": {"POSITION": a0, "NORMAL": a0 + 1},
                                                       "indices": a0 + 2, "material": len(mats) - 1}]})
        nodes.append({"name": name, "mesh": len(gmeshes) - 1})

    # deckende Teile zuerst, transparente danach (Zeichenreihenfolge)
    reihen = sorted(range(len(nodes)), key=lambda i: meshes[i][5])
    gltf = {"asset": {"version": "2.0", "generator": "WoMoHome export_glb.py (FreeCAD)"},
            "scene": 0, "scenes": [{"nodes": reihen}], "nodes": nodes, "meshes": gmeshes,
            "materials": mats, "accessors": accs, "bufferViews": views,
            "buffers": [{"byteLength": len(bin_)}]}
    js = json.dumps(gltf, separators=(",", ":")).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    while len(bin_) % 4:
        bin_.append(0)
    with open(datei, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(bin_)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
        f.write(struct.pack("<II", len(bin_), 0x004E4942) + bytes(bin_))


os.makedirs(OUT, exist_ok=True)
for name, (fc, haupt, nachbarn) in MODELLE.items():
    pfad = os.path.join(REPO, fc)
    doc = FreeCAD.openDocument(pfad)
    col = farben(pfad)
    meshes = []
    for liste, transp in ((haupt, False), (nachbarn, True)):
        for objname in liste:
            for shape, farbname in teile(doc, objname):
                r, g, b, tr = col.get(farbname, (0.7, 0.7, 0.7, 0.0))
                if not transp and name in DRUCKTEILE:
                    r, g, b = DRUCKTEIL_FARBE
                alpha = NACHBAR_ALPHA if transp else 1.0
                pos, nor, idx = dreiecke(shape, TOL_NACHBAR if transp else TOL)
                meshes.append((doc.getObject(farbname).Label, pos, nor, idx, (r, g, b, alpha), transp))
    ziel = os.path.join(OUT, name + ".glb")
    glb_schreiben(ziel, meshes)
    print("GLB", ziel, os.path.getsize(ziel) // 1024, "KB,", sum(len(m[3]) for m in meshes), "Dreiecke")
    FreeCAD.closeDocument(doc.Name)

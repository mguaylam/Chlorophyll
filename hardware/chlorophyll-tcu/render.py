#!/usr/bin/env python3
"""3D picture of the board: writes docs/images/board-3d.png.

KiCad's 3D models: set KICAD10_3DMODEL_DIR, or copy the needed ones to references/3dmodels/.
Hirose's models (references/pdf/, not in the repository) are used when present. The modem card, its
socket, M113 and the fuse have no model: simple shapes stand in for them.
"""
import math, os, subprocess, sys, tempfile
from pathlib import Path
import pcbnew
from generate_board import HERE, PROJ, mm

ROOT = HERE.parent.parent; PDF = ROOT / "references/pdf"
BLACK, GOLD, METAL, BLUE = (.06, .06, .07), (.75, .55, .15), (.42, .43, .45), (.02, .1, .25)
# x1 y1 z1 x2 y2 z2 colour, in mm from the footprint origin, y up
SOCKET = [(-15, -4.2, 0, 15, -1, 5.2, BLACK), (-15, -1, 0, 15, 3.4, 1.6, BLACK), (-15, -1, 1.6, -13.4, 3.4, 5.2, BLACK), (13.4, -1, 1.6, 15, 3.4, 5.2, BLACK)]
CARD = [(-15, -.9, 3.1, 15, 50.8, 4.1, BLUE), (-13.4, 9, 4.1, 13.4, 41, 6.5, METAL), (-14.8, 45.4, 4.1, -9.4, 50.6, 4.14, GOLD), (9.4, 45.4, 4.1, 14.8, 50.6, 4.14, GOLD),
        (-13.6, 46.5, 0, -10.6, 49.6, 3.1, METAL), (10.6, 46.5, 0, 13.6, 49.6, 3.1, METAL), (-13.8, 46.3, 4.1, -10.4, 49.8, 5.3, METAL), (10.4, 46.3, 4.1, 13.8, 49.8, 5.3, METAL),
        (-7, 43, 4.1, -4, 46, 5.3, GOLD), (0, 43, 4.1, 3, 46, 5.3, GOLD), (5, 43, 4.1, 8, 46, 5.3, GOLD)]
FUSE = [(-2.3, -1.6, 0, 2.3, 1.6, .9, (.1, .3, .15)), (-2.35, -1.6, 0, -1.7, 1.6, .95, METAL), (1.7, -1.6, 0, 2.35, 1.6, .95, METAL)]

HOUSING = (.62, .62, .64)
# M113, from the Hirose drawing (GT16 catalogue, page 53): hollow housing, two screw ears, coaxial contact. Inside details are approximate.
M113 = [(-4.8, -14.1, 0, -3.8, -3, 12.2, HOUSING), (3.8, -14.1, 0, 4.8, -3, 12.2, HOUSING), (-4.8, -14.1, 11.2, 4.8, -3, 12.2, HOUSING), (-4.8, -14.1, 0, 4.8, -3, 1, HOUSING),
        (-4.8, -5, 0, 4.8, -3, 12.2, HOUSING), (-4.8, -3, 0, 4.8, 1, 8.65, HOUSING), (-2.4, -13.6, 10, -1.6, -5, 11.2, HOUSING), (1.6, -13.6, 10, 2.4, -5, 11.2, HOUSING),
        (-5.4, -9.075, 0, -4.8, -4.075, 4, HOUSING), (4.8, -9.075, 0, 5.4, -4.075, 4, HOUSING)]
# rings: x y z of the centre, outer radius, inner radius, length, axis, colour
M113_RINGS = [(x, -6.575, 2, 2.5, 1.25, 4, "z", HOUSING) for x in (-6.6, 6.6)] + [(0, -8.5, 4.7, 2.7, 2.3, 7, "y", METAL), (0, -7, 4.7, 2.3, .5, 4, "y", (.8, .78, .7)), (0, -8.2, 4.7, .5, 0, 7, "y", GOLD)]


def wrl(path, boxes, rings=()):
    out = "#VRML V2.0 utf8\n"
    for a, b, c, d, e, f, col in boxes:
        s = [v / 2.54 for v in (d - a, e - b, f - c)]; t = [v / 5.08 for v in (a + d, b + e, c + f)]; rgb = "%g %g %g" % col
        out += f"Transform {{ translation {t[0]:.4f} {t[1]:.4f} {t[2]:.4f} children Shape {{ appearance Appearance {{ material Material {{ diffuseColor {rgb} specularColor .3 .3 .3 shininess .4 }} }} geometry Box {{ size {s[0]:.4f} {s[1]:.4f} {s[2]:.4f} }} }} }}\n"
    n = 40
    for x, y, z, ro, ri, h, axis, col in rings:            # KiCad ignores VRML cylinders: draw the facets
        pts = []
        for r, e in ((ro, -h / 2), (ro, h / 2), (ri, h / 2), (ri, -h / 2)):
            for i in range(n):
                u, v = r * math.cos(2 * math.pi * i / n), r * math.sin(2 * math.pi * i / n)
                pts.append((x + u, y + v, z + e) if axis == "z" else (x - u, y + e, z + v))
        faces = " ".join(f"{k * n + i} {k * n + (i + 1) % n} {(k + 1) % 4 * n + (i + 1) % n} {(k + 1) % 4 * n + i} -1" for k in range(4) for i in range(n))
        out += "Shape { appearance Appearance { material Material { diffuseColor %g %g %g specularColor .3 .3 .3 shininess .4 } } geometry IndexedFaceSet { solid FALSE coord Coordinate { point [ " % col + ", ".join("%.4f %.4f %.4f" % tuple(c / 2.54 for c in p) for p in pts) + " ] } coordIndex [ " + faces + " ] } }\n"
    Path(path).write_text(out)


def main():
    b = pcbnew.LoadBoard(str(HERE / f"{PROJ}.kicad_pcb"))
    env = dict(os.environ); env.setdefault("KICAD10_3DMODEL_DIR", str(ROOT / "references/3dmodels"))
    with tempfile.TemporaryDirectory() as t:
        wrl(f"{t}/modem.wrl", SOCKET + CARD); wrl(f"{t}/fuse.wrl", FUSE); wrl(f"{t}/m113.wrl", M113, M113_RINGS)
        use = {"J3": (f"{t}/modem.wrl", (0, 0, 0), (0, 0, 0)), "F1": (f"{t}/fuse.wrl", (0, 0, 0), (0, 0, 0)), "J7": (f"{t}/m113.wrl", (0, 0, 0), (0, 0, 0)),
               "J1": (PDF / "hirose-gt25h2-40dp-2.2h-10.stp", (0, 0, 0), (0, -10.7, 0)), "J2": (PDF / "hirose-gt17hn-16dp-2h.stp", (-90, 0, 0), (0, -1.6, 6.65))}
        for f in b.GetFootprints():
            r = f.GetReference(); ms = f.Models()
            if r in use and Path(use[r][0]).exists():
                m = pcbnew.FP_3DMODEL(); m.m_Filename = str(use[r][0]); m.m_Rotation = pcbnew.VECTOR3D(*use[r][1]); m.m_Offset = pcbnew.VECTOR3D(*use[r][2]); ms.clear(); ms.push_back(m)
            if f.IsDNP(): ms.clear()
        pcb = f"{t}/{PROJ}.kicad_pcb"; pcbnew.SaveBoard(pcb, b)
        mask = "".join(f'(layer "{l}" (type "{n} Solder Mask") (color "#0A4A2CF2") (thickness 0.01))' for l, n in (("F.Mask", "Top"), ("B.Mask", "Bottom")))
        cu = "".join(f'(layer "{l}" (type "copper") (thickness 0.035))' + (f'(layer "dielectric {i}" (type "core") (thickness 0.91) (material "FR4") (epsilon_r 4.5) (loss_tangent 0.02))' if i < 2 else "") for i, l in enumerate(("F.Cu", "B.Cu"), 1))
        s = Path(pcb).read_text(); assert s.count("(setup") == 1       # board colour, for the picture only
        Path(pcb).write_text(s.replace("(setup", "(setup (stackup " + mask.replace('(layer "B.Mask"', cu + '(layer "B.Mask"') + ")", 1))
        out = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "docs/images/board-3d.png"; out.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(["kicad-cli", "pcb", "render", "--quality", os.environ.get("QUALITY", "high"), "--perspective", "--use-board-stackup-colors", "--rotate", os.environ.get("ROT", "-40,0,12"), "--zoom", os.environ.get("ZOOM", "1.18"),
                        "-w", "1800", "-h", "1100", "--background", "transparent", "-o", str(out), pcb], check=True, env=env)
        subprocess.run(["magick", str(out), "-trim", "+repage", "-bordercolor", "none", "-border", "20", "-strip", "-colors", "256", f"PNG8:{out}"], check=True)      # small file


if __name__ == "__main__":
    main()

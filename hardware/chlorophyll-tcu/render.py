#!/usr/bin/env python3
"""3D picture of the board: writes docs/images/board-3d.png.

KiCad's 3D models: set KICAD10_3DMODEL_DIR, or copy the needed ones to references/3dmodels/.
The makers' models (references/pdf/ and references/3dmodels/makers/, not in the repository) are used when present.
The modem socket (TE) and M113 (from SnapMagic) use the models in MAKERS if present, else shapes drawn here from their datasheets.
Same for the modem card (Quectel, account needed) and the fuse (SnapMagic: a 12 V part of the same 1812 size, for the picture only).
In a second git worktree, set REFERENCES to the references/ folder of the first one. Without the makers' models, the picture
of the documentation is not replaced: give another file name to get a picture with the shapes drawn here.
"""
import math, os, re, subprocess, sys, tempfile
from pathlib import Path
import pcbnew
from generate_board import HERE, PROJ, mm

ROOT = HERE.parent.parent; REFS = Path(os.environ.get("REFERENCES", ROOT / "references")); PDF = REFS / "pdf"; MAKERS = REFS / "3dmodels/makers"
BLACK, GOLD, METAL = (.06, .06, .07), (.75, .55, .15), (.42, .43, .45)
TAN, SILVER = (.45, .33, .22), (.62, .63, .65)
ENGRAVED, PLATED = (.2, .2, .21), (.5, .36, .12)            # laser marking; flat gold pads, which the renderer makes brighter
# x1 y1 z1 x2 y2 z2 colour, in mm from the footprint origin, y up
# mini PCIe socket, from the TE drawing C-1775838
ODD, EVEN = [[x0 + .8 * i for i in range(n)] for x0, n in ((-11.8, 8), (-2.2, 18))], [[x0 + .8 * i for i in range(n)] for x0, n in ((-11.4, 8), (-1.8, 18))]
SOCKET = [(-14.95, -3.76, 4.21, 14.95, 1.8, 5.6, BLACK), (-14.95, -3.76, 0, 14.95, -.3, 4.21, BLACK), (-14.95, -.3, 0, 14.95, 1.8, 3.0, BLACK), (-12.95, 1.8, 0, 12.95, 4.0, 2.2, BLACK),
          (-14.95, 1.8, 0, -12.95, 4.44, 4.4, BLACK), (12.95, 1.8, 0, 14.95, 4.44, 4.4, BLACK), (-14.95, -.3, 3.0, -12.95, 1.8, 4.21, BLACK), (12.95, -.3, 3.0, 14.95, 1.8, 4.21, BLACK)]
SOCKET_BODY = list(SOCKET)
SOCKET += [(x - .11, -4.58, 0, x + .11, -3.7, .25, GOLD) for g in ODD for x in g] + [(x - .11, 3.9, 0, x + .11, 4.6, .25, GOLD) for g in EVEN for x in g]
SOCKET += [(x - .15, 1.7, 4.16, x + .15, 3.1, 4.5, GOLD) for g in ODD for x in g] + [(x - .18, -4.58, 0, x + .18, -3.7, 1.5, METAL) for x in (-14.15, 14.15)]
# Quectel EG916Q-GL Mini PCIe (same card as the EG915Q-NA): outline, holes, fingers and antenna sockets from the Quectel EG2x-GL Mini PCIe drawing (same card format),
# size of the module (23.6 x 19.9 x 2.4 mm) from its datasheet; its place and the small parts are read on Quectel's picture
Z = 4.15; GREEN = (.01, .2, .13); CREAM = (.85, .84, .8); TOP = 50.95
CARD = [(-15, 3.3, Z - 1, 15, 45.05, Z, GREEN), (-9.1, 45.05, Z - 1, 9.1, TOP, Z, GREEN), (-12.85, 0, Z - 1, -4.6, 3.3, Z, GREEN), (-3.1, 0, Z - 1, 12.85, 3.3, Z, GREEN),
        (-9.95, 15.2, Z, 9.95, 38.8, Z + .8, GREEN), (-9.45, 15.7, Z + .8, 9.45, 38.3, Z + 2.4, SILVER),
        (-8.2, 5.2, Z, -6.2, 6.8, Z + .7, BLACK), (.6, 6.6, Z, 3.2, 8.4, Z + .9, BLACK), (11.6, 17.5, Z, 12.9, 19.3, Z + .8, BLACK)]
for s in (-1, 1):                                          # gold corners, left open where the screws go
    CARD += [(min(s * 9.1, s * 10.8), 45.05, Z - 1, max(s * 9.1, s * 10.8), TOP, Z + .02, GOLD), (min(s * 13.4, s * 15), 45.05, Z - 1, max(s * 13.4, s * 15), TOP, Z + .02, GOLD),
             (min(s * 10.8, s * 13.4), 45.05, Z - 1, max(s * 10.8, s * 13.4), 46.75, Z + .02, GOLD), (min(s * 10.8, s * 13.4), 49.35, Z - 1, max(s * 10.8, s * 13.4), TOP, Z + .02, GOLD)]
CARD += [(x - .3, .2, Z, x + .3, 2.5, Z + .03, GOLD) for g in ODD for x in g]
CARD += [(x - .5, y - .28, Z, x + .5, y + .28, Z + .5, TAN) for x, y in [(12.6, 22 + 2.4 * i) for i in range(6)] + [(-3 + 1.6 * i, 43.6) for i in range(5)] + [(9.5, 6 + 1.1 * i) for i in range(4)] + [(11.6, 6 + 1.1 * i) for i in range(4)]]
ANTS = (-6.65, 6.1)                                        # main and GNSS
for x in ANTS: CARD += [(x - 1.3, 47.6, Z, x + 1.3, 50.2, Z + .35, CREAM), (x - 1.5, 47.3, Z, x - 1.1, 50.5, Z + .2, GOLD), (x + 1.1, 47.3, Z, x + 1.5, 50.5, Z + .2, GOLD)]
# rings: x y z of the centre, outer radius, inner radius, length, axis, colour
CARD_RINGS = [(x, 48.9, Z + .8, 1, .8, 1, "z", GOLD) for x in ANTS] + [(x, 48.9, Z + .6, .25, 0, .8, "z", GOLD) for x in ANTS]
# one per hole, from under the board: M2 x 8 screw, spacer of 3.15 mm, card, hexagonal nut
CARD_SCREWS = [r for x in (-12.1, 12.1) for r in ((x, 48.05, -1.8, 1.9, 0, 1.6, "z", SILVER), (x, 48.05, 1.57, 1.9, 1.1, 3.14, "z", SILVER), (x, 48.05, Z + .8, 2.31, 1, 1.6, "z", SILVER, 6))]
CARD_SCREWS += [(x, 48.05, -.9 + .2 * k, .98 if k % 2 else .85, 0, .2, "z", SILVER) for x in (-12.1, 12.1) for k in range(40)]
SLOTS = [(x - a, y - b, z - .02, x + a, y + b, z + .3, BLACK) for x, y, z in ((-12.1, 48.05, -2.6), (12.1, 48.05, -2.6)) for a, b in ((1.1, .2), (.2, 1.1))]
FUSE = [(-2.3, -1.6, 0, 2.3, 1.6, .9, (.1, .3, .15)), (-2.35, -1.6, 0, -1.7, 1.6, .95, METAL), (1.7, -1.6, 0, 2.35, 1.6, .95, METAL)]

# ESP32-S3-WROOM-1U, from figures 10-2 and 10-3 of the Espressif datasheet v1.8; KiCad has no model of it. The footprint is the one of the WROOM-1.
ESP = [(-9, -12.75, 0, 9, 6.45, .8, BLACK), (-7.73, -11.65, .8, 3.02, 5.85, 3.2, SILVER), (3.02, -11.65, .8, 7.92, 1.45, 3.2, SILVER)]
ESP += [(s * 9 - .45, 5.26 - 1.27 * i - .45, -.01, s * 9 + .02 * s + (.45 if s < 0 else 0), 5.26 - 1.27 * i + .45, .82, GOLD) for s in (-1, 1) for i in range(14)]
ESP += [(-6.985 + 1.27 * i - .45, -12.77, -.01, -6.985 + 1.27 * i + .45, -12.3, .82, GOLD) for i in range(12)]
ESP += [(4.7, 2.69, .8, 7.3, 5.29, 1.15, CREAM), (5.1, 2.49, .8, 6.9, 5.49, 1.0, GOLD), (4.45, 3.69, .8, 7.55, 4.29, 1.0, GOLD)]      # its antenna socket
ESP_RINGS = [(6, 3.99, 1.6, 1, .8, .9, "z", GOLD), (6, 3.99, 1.4, .25, 0, 1, "z", GOLD), (-6.9, -10.9, 3.2, .25, 0, .02, "z", BLACK)]

HOUSING = (.62, .62, .64)
# M113, from the Hirose drawing (GT16 catalogue, page 53): hollow housing, two screw ears, coaxial contact. Inside details are approximate.
M113 = [(-4.8, -14.1, 0, -3.8, -3, 12.2, HOUSING), (3.8, -14.1, 0, 4.8, -3, 12.2, HOUSING), (-4.8, -14.1, 11.2, 4.8, -3, 12.2, HOUSING), (-4.8, -14.1, 0, 4.8, -3, 1, HOUSING),
        (-4.8, -5, 0, 4.8, -3, 12.2, HOUSING), (-4.8, -3, 0, 4.8, 1, 8.65, HOUSING), (-2.4, -13.6, 10, -1.6, -5, 11.2, HOUSING), (1.6, -13.6, 10, 2.4, -5, 11.2, HOUSING),
        (-5.4, -9.075, 0, -4.8, -4.075, 4, HOUSING), (4.8, -9.075, 0, 5.4, -4.075, 4, HOUSING)]
M113_RINGS = [(x, -6.575, 2, 2.5, 1.25, 4, "z", HOUSING) for x in (-6.6, 6.6)] + [(0, -8.5, 4.7, 2.7, 2.3, 7, "y", METAL), (0, -7, 4.7, 2.3, .5, 4, "y", (.8, .78, .7)), (0, -8.2, 4.7, .5, 0, 7, "y", GOLD)]
# its two tapping screws ST2.9 x 6.5, from under the 1.0 mm board
M113_SCREWS = [(x, -6.575, -2.2, 2.8, 0, 2.4, "z", SILVER) for x in (-6.6, 6.6)]
M113_SCREWS += [(x, -6.575, -.75 + .5 * k, min(1.45 if k % 2 else 1.1, .35 + .3 * (12 - k)), 0, .5, "z", SILVER) for x in (-6.6, 6.6) for k in range(13)]
M113_SLOTS = [(x - a, -6.575 - b, -3.42, x + a, -6.575 + b, -3.1, BLACK) for x in (-6.6, 6.6) for a, b in ((1.6, .3), (.3, 1.6))]


def wrl(path, boxes, rings=()):
    out = "#VRML V2.0 utf8\n"
    for a, b, c, d, e, f, col in boxes:
        s = [v / 2.54 for v in (d - a, e - b, f - c)]; t = [v / 5.08 for v in (a + d, b + e, c + f)]; rgb = "%g %g %g" % col
        out += f"Transform {{ translation {t[0]:.4f} {t[1]:.4f} {t[2]:.4f} children Shape {{ appearance Appearance {{ material Material {{ diffuseColor {rgb} specularColor .3 .3 .3 shininess .4 }} }} geometry Box {{ size {s[0]:.4f} {s[1]:.4f} {s[2]:.4f} }} }} }}\n"
    for x, y, z, ro, ri, h, axis, col, *sides in rings:    # KiCad ignores VRML cylinders: draw the facets
        pts = []; n = sides[0] if sides else 40
        for r, e in ((ro, -h / 2), (ro, h / 2), (ri, h / 2), (ri, -h / 2)):
            for i in range(n):
                u, v = r * math.cos(2 * math.pi * i / n), r * math.sin(2 * math.pi * i / n)
                pts.append((x + u, y + v, z + e) if axis == "z" else (x - u, y + e, z + v))
        faces = " ".join(f"{k * n + i} {k * n + (i + 1) % n} {(k + 1) % 4 * n + (i + 1) % n} {(k + 1) % 4 * n + i} -1" for k in range(4) for i in range(n))
        out += "Shape { appearance Appearance { material Material { diffuseColor %g %g %g specularColor .3 .3 .3 shininess .4 } } geometry IndexedFaceSet { solid FALSE coord Coordinate { point [ " % col + ", ".join("%.4f %.4f %.4f" % tuple(c / 2.54 for c in p) for p in pts) + " ] } coordIndex [ " + faces + " ] } }\n"
    Path(path).write_text(out)


def paint(src, dst, col):
    """Copy of a STEP file made of one solid, in one colour: TE gives no colour."""
    s = Path(src).read_text(errors="ignore"); solid = re.findall(r"(#\d+)=MANIFOLD_SOLID_BREP", s); ctx = re.search(r"SHAPE_REPRESENTATION\('[^']*',\([^)]*\),(#\d+)\)", s)
    assert len(solid) == 1 and ctx, "unexpected STEP file"
    n = max(int(v) for v in re.findall(r"^#(\d+)=", s, re.M)) + 1; rgb = ",".join(f"{c:.4f}" for c in col)
    new = [f"COLOUR_RGB('',{rgb})", f"FILL_AREA_STYLE_COLOUR('',#{n})", f"FILL_AREA_STYLE('',(#{n + 1}))", f"SURFACE_STYLE_FILL_AREA(#{n + 2})", f"SURFACE_SIDE_STYLE('',(#{n + 3}))", f"SURFACE_STYLE_USAGE(.BOTH.,#{n + 4})",
           f"PRESENTATION_STYLE_ASSIGNMENT((#{n + 5}))", f"STYLED_ITEM('',(#{n + 6}),{solid[0]})", f"MECHANICAL_DESIGN_GEOMETRIC_PRESENTATION_REPRESENTATION('',(#{n + 7}),{ctx.group(1)})"]
    i = s.rindex("ENDSEC;"); Path(dst).write_text(s[:i] + "".join(f"#{n + k}={e};\n" for k, e in enumerate(new)) + s[i:])


def recolour(src, dst):
    """Quectel's CAD colours (bright green, cyan, pink, blue) to those of the real card."""
    new = {(0, .608, 0): GREEN, (0, .608, .608): SILVER, (1, .608, 1): GOLD, (.392, .392, 1): SILVER}
    def f(m):
        c = [float(v) for v in m[1].split(",")]
        return next((f"COLOUR_RGB('',{','.join(f'{v:.4f}' for v in n)})" for o, n in new.items() if all(abs(a - b) < .002 for a, b in zip(o, c))), m[0])
    s = re.sub(r"COLOUR_RGB\('',([^)]*)\)", f, Path(src).read_text(errors="ignore"))
    yellow = "DRAUGHTING_PRE_DEFINED_COLOUR('yellow')"; head, tail = s.rsplit(yellow, 1)      # the last yellow is the engraving on the shield
    s = head + f"COLOUR_RGB('',{','.join(f'{v:.4f}' for v in ENGRAVED)})" + tail
    for name, col in (("cyan", SILVER), ("yellow", PLATED)):   # the shield, and the gold-plated pads and corners, use named colours
        s = s.replace(f"DRAUGHTING_PRE_DEFINED_COLOUR('{name}')", f"COLOUR_RGB('',{','.join(f'{v:.4f}' for v in col)})")
    Path(dst).write_text(s)


def blacken(src, dst):
    """Hirose's model of M67 is light blue; its drawing says black plastic."""
    Path(dst).write_text(re.sub(r"COLOUR_RGB\('',[^)]*\)", f"COLOUR_RGB('',{','.join(f'{v:.4f}' for v in BLACK)})", Path(src).read_text(errors="ignore")))


def main():
    lost = [p.name for p in (MAKERS / "gt16c-1p-ds.step", MAKERS / "eg915q-na-minipcie.stp", MAKERS / "1812l200-12dr.step", MAKERS / "te-1775838-2.stp", PDF / "hirose-gt25h2-40dp-2.2h-10.stp", PDF / "hirose-gt17hn-16dp-2h.stp") if not p.exists()]
    if lost and len(sys.argv) < 2: sys.exit(f"makers' models missing in {REFS}: {', '.join(lost)}. The picture of the documentation is not replaced.")
    b = pcbnew.LoadBoard(str(HERE / f"{PROJ}.kicad_pcb"))
    env = dict(os.environ); env.setdefault("KICAD10_3DMODEL_DIR", str(REFS / "3dmodels"))
    with tempfile.TemporaryDirectory() as t:
        m113 = MAKERS / "gt16c-1p-ds.step"; card = MAKERS / "eg915q-na-minipcie.stp"; fuse = MAKERS / "1812l200-12dr.step"
        te = MAKERS / "te-1775838-2.stp"; real = te.exists()
        m67 = PDF / "hirose-gt25h2-40dp-2.2h-10.stp"
        if m67.exists(): blacken(m67, f"{t}/m67.stp")
        if card.exists(): recolour(card, f"{t}/quectel.stp")
        if real: paint(te, f"{t}/socket.stp", BLACK)
        wrl(f"{t}/socket.wrl", SOCKET[len(SOCKET_BODY):] if real else SOCKET); wrl(f"{t}/card.wrl", SLOTS if card.exists() else CARD + SLOTS, CARD_SCREWS if card.exists() else CARD_RINGS + CARD_SCREWS); wrl(f"{t}/fuse.wrl", FUSE); wrl(f"{t}/esp.wrl", ESP, ESP_RINGS); wrl(f"{t}/m113.wrl", M113, M113_RINGS); wrl(f"{t}/screws.wrl", M113_SLOTS, M113_SCREWS)
        use = {"U3": (f"{t}/esp.wrl", (0, 0, 0), (0, 0, 0)), "J3": [(f"{t}/socket.stp", (-90, 0, 180), (0, 4.5, 2.775)), (f"{t}/socket.wrl", (0, 0, 0), (0, 0, 0)), (f"{t}/card.wrl", (0, 0, 0), (0, 0, 0)), (f"{t}/quectel.stp", (0, 0, 0), (-15, 0, Z - 1))],
               "F1": (fuse, (-90, 0, 0), (0, 0, 0)) if fuse.exists() else (f"{t}/fuse.wrl", (0, 0, 0), (0, 0, 0)), "J7": [(m113, (-90, 0, 0), (-.19, -4.5, 5.71)) if m113.exists() else (f"{t}/m113.wrl", (0, 0, 0), (0, 0, 0)), (f"{t}/screws.wrl", (0, 0, 0), (0, 0, 0))],
               "J1": (f"{t}/m67.stp", (0, 0, 0), (0, -10.7, 0)), "J2": (PDF / "hirose-gt17hn-16dp-2h.stp", (-90, 0, 0), (0, -1.6, 6.65))}
        for f in b.GetFootprints():
            r = f.GetReference(); ms = f.Models()
            for i, (path, rot, off) in enumerate(u for u in ([use[r]] if type(use.get(r)) is tuple else use.get(r, [])) if Path(u[0]).exists()):
                m = pcbnew.FP_3DMODEL(); m.m_Filename = str(path); m.m_Rotation = pcbnew.VECTOR3D(*rot); m.m_Offset = pcbnew.VECTOR3D(*off)
                if i == 0: ms.clear()
                ms.push_back(m)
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

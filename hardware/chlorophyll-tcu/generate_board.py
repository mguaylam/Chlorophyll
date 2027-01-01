#!/usr/bin/env python3
"""Build chlorophyll-tcu.kicad_pcb: outline, holes, zones to avoid and part placement. No tracks.

WARNING: it overwrites the board. Do not run it any more once routing has started in KiCad.
Needs KiCad's pcbnew module and kicad-cli. Origin: top-left corner of the board, component side,
connectors at the bottom. Positions come from docs/tcu-board.md.
"""
import json, math, os, re, subprocess, sys, tempfile
from pathlib import Path
from xml.etree import ElementTree as ET
import pcbnew

HERE = Path(__file__).resolve().parent
PROJ = "chlorophyll-tcu"
W, H, CHAMFER = 149.9, 84.7, 3.0
NOTCH = 136.3, 33.0, 59.5                                 # x, y1, y2: no board under or beside the antenna of a WROOM-1 (Espressif layout guidelines)
OX, OY = 50, 50                                          # board origin on the KiCad sheet
HOLES = [("TL", 4.5, 5.8, 4.3), ("TR", 145.0, 6.1, 4.3), ("BL", 5.0, 67.2, 4.3), ("BR", 145.0, 66.3, 4.3),
         ("CL", 59.4, 61.4, 4.3), ("CR", 99.9, 61.2, 4.3), ("PIN_R", 146.6, 12.3, 3.6), ("PIN_B", 40.0, 81.4, 3.8)]
KEEP = 9.2                                               # no copper, no part: case posts (ring seen on the original)

# ref: x, y, rotation (degrees, counter-clockwise)
PLACE = {
    # connectors: x from the caliper readings, y so that the front overhangs like the original
    "J1": (79.15, 68.2, 0), "J2": (15.6, 72.85, 0), "J7": (139.0, 73.525, 0),
    # modem card lies towards +x; SIM holder under the original door, same way as the original: hinge and contacts at the top
    "J3": (78.0, 20.6, 270), "J5": (39.5, 35.5, 0),
    # 12 V input
    "F1": (69.4, 61.8, 90), "D1": (75.2, 59.3, 90), "D2": (81.0, 61.6, 90), "C2": (86.0, 60.6, 90), "C37": (88.8, 60.6, 90), "R49": (87.4, 57.0, 0),
    "R1": (71.4, 54.0, 0), "R2": (74.9, 54.0, 0), "C1": (133.0, 58.6, 90),
    # 3.3 V buck
    "C3": (85.15, 50.4, 270), "C4": (81.1, 50.4, 270), "C5": (87.15, 50.4, 270),
    "U1": (92.0, 49.0, 0), "C6": (92.0, 45.2, 0), "D3": (98.3, 45.6, 90), "L1": (105.2, 46.4, 0),
    "R3": (88.0, 54.3, 0), "R4": (88.0, 52.7, 180), "R5": (91.2, 52.7, 0),
    "R8": (98.2, 54.6, 0), "C10": (101.6, 54.6, 0), "C11": (101.6, 52.8, 0), "R6": (98.2, 51.0, 0), "R7": (98.2, 52.8, 0),
    "C7": (112.0, 46.4, 90), "C8": (107.6, 54.2, 270), "C9": (110.0, 54.2, 270),
    # modem switch and bulk capacitors
    "Q1": (92.4, 39.6, 0), "Q2": (97.0, 39.6, 0), "C14": (100.9, 39.0, 0), "C39": (100.9, 35.6, 0), "R55": (91.8, 35.4, 0), "R9": (104.2, 37.2, 0), "R10": (104.2, 39.0, 0),
    "Q3": (108.2, 38.0, 0), "R11": (104.2, 35.4, 0),
    "C23": (74.8, 39.4, 90), "C24": (77.8, 39.4, 90), "C25": (80.8, 39.4, 90), "C26": (83.8, 39.4, 90), "C38": (78.5, 45.2, 0),
    "C27": (86.4, 32.0, 90), "C28": (86.4, 9.2, 90), "C29": (88.4, 32.0, 90),
    # CAN
    "D10": (65.3, 57.6, 90), "R16": (62.6, 54.6, 90), "R17": (64.4, 53.6, 90),
    "U4": (62.0, 46.8, 0), "C19": (57.2, 47.4, 90), "R40": (62.0, 42.9, 0),
    "R18": (66.4, 53.6, 90), "JP1": (68.5, 53.6, 90),
    # ACC and IGN
    "R19": (60.8, 39.6, 90), "R20": (62.8, 39.6, 90), "C21": (64.8, 39.6, 90), "Q4": (57.4, 39.6, 90), "R21": (66.8, 39.6, 90),
    "R22": (60.8, 35.4, 90), "R23": (62.8, 35.4, 90), "C22": (64.8, 35.4, 90), "Q5": (57.4, 35.4, 90), "R24": (66.8, 35.4, 90),
    # navi USB
    "U5": (12.4, 66.4, 90), "R25": (15.6, 66.0, 90), "R26": (17.4, 66.0, 90), "R27": (19.2, 66.0, 90), "R28": (21.0, 66.0, 90), "R29": (28.9, 80.0, 90),
    # controller: WROOM-1U (external antenna) or WROOM-1 (its end stays 2.5 mm short of the brass inserts of the case); C16 and C15 beside the supply pin
    "U3": (129.2, 46.6, 270), "C15": (131.4, 34.4, 90), "C16": (133.5, 34.8, 90), "R12": (119.4, 58.4, 90), "C17": (129.6, 34.8, 90), "R13": (121.6, 58.4, 90),
    "J4": (117.0, 63.4, 90), "J9": (111.4, 72.0, 90), "R14": (126.6, 58.4, 0), "D4": (129.8, 58.4, 0),
    # modem signals
    "R41": (67.6, 11.6, 0), "R32": (67.6, 13.6, 0), "R34": (67.6, 15.6, 0), "R35": (67.6, 17.6, 0), "R33": (67.6, 23.0, 0),
    "R54": (67.6, 19.6, 0), "R59": (67.6, 21.3, 0), "R60": (67.6, 24.7, 0),
    # wake-up on CAN, and pull-up of CAN TXD
    "R57": (132.0, 28.6, 0), "D12": (132.4, 30.9, 180), "R56": (132.0, 26.6, 0), "C40": (132.0, 24.6, 0), "R58": (114.6, 54.7, 90),
    "Q6": (90.4, 20.4, 0), "R36": (93.8, 19.4, 90), "C35": (90.4, 17.6, 0),
    # SIM lines
    "D11": (57.4, 28.5, 90), "R37": (61.2, 26.7, 0), "R38": (61.2, 28.5, 0), "R39": (61.2, 30.3, 0), "C36": (57.4, 32.0, 0), "R42": (61.2, 24.9, 0),
    # not fitted: 12 V output for 2011-2012 cars
    "U6": (110.8, 62.0, 90), "R30": (107.0, 60.0, 90), "R31": (107.0, 63.4, 90),
    # roof antenna: U.FL cable from the modem card, next to M113
    "J6": (131.6, 68.9, 180),
    # test points
    "TP1": (81.0, 55.0, 0), "TP2": (112.6, 51.6, 0), "TP4": (88.0, 37.2, 0), "TP5": (116.6, 59.0, 0),
    "TP9": (24.6, 66.0, 0), "TP8": (27.2, 66.0, 0), "TP10": (29.8, 66.0, 0), "TP11": (12.3, 61.5, 0),   # voice and terminal 46 of M68
    # recovery of the modem: top edge, reachable with the card in place, where the case is deep enough for pins
    "J8": (87.0, 2.9, 90),
}
# part heights above the board, mm: maximum values from datasheets or body codes
HEIGHT = {"D_SMB": 2.6, "D_SOD-123": 1.35, "D_SMA": 2.6, "L_Sunlord_SWPA8040S": 4.2, "ESP32-S3-WROOM-1": 3.4, 
          "SOIC-8_3.9x4.9mm_P1.27mm": 1.75, "TI_SO-PowerPAD-8": 1.7, "C_1206_3216Metric": 1.9, "CP_EIA-7343-31_Kemet-D": 3.0, "C_0805_2012Metric": 1.45,
          "Fuse_1812_4532Metric": 1.7, "SOT-23": 1.12, "SOT-23-6": 1.45, "C_0603_1608Metric": 0.95, "R_0603_1608Metric": 0.55,
          "R_1206_3216Metric": 0.65, "LED_0603_1608Metric": 0.9, "nanoSIM_Hinged_CUI_NSIM-2-C": 1.5, "PinHeader_1x06_P2.54mm_Vertical": 11.5, "PinHeader_1x05_P2.54mm_Vertical": 11.5, "PinHeader_1x07_P2.54mm_Vertical": 11.5, "U.FL_Hirose_U.FL-R-SMT-1_Vertical": 1.3}
# name, x1, y1, x2, y2, highest part allowed (caliper readings and 3D scan of the case, 2026-12-31; modem drawing)
LIMITS = [("SIM door side, left of x = 50", 22, 0, 50, 70, 2.0), ("next to the SIM door, x 50 to 70", 50, 0, 70, 66, 3.0), ("under the modem card", 84.5, 5, 128.8, 36.2, 1.2),
          ("left rail of the SIM door", 26.6, 14, 30.6, 52.0, 0), ("right rail of the SIM door", 48.5, 14, 53.8, 52.0, 0), ("beside and below the SIM holder, kept free", 22, 44, 55, 65, 0), ("upper brass insert", 143.5, 16, 150, 28, 0.4), ("lower brass insert", 143.5, 48, 150, 61, 0.4)]

mm = pcbnew.FromMM
P = lambda x, y: pcbnew.VECTOR2I(mm(OX + x), mm(OY + y))


def netlist():
    with tempfile.TemporaryDirectory() as t:
        out = f"{t}/n.net"
        subprocess.run(["kicad-cli", "sch", "export", "netlist", "--format", "kicadsexpr", "-o", out, f"{PROJ}.kicad_sch"], cwd=HERE, check=True, capture_output=True)
        s = Path(out).read_text()
    comps, nets = {}, {}
    for b in re.split(r"\(comp\s+\(ref ", s[:s.index("(libparts")])[1:]:
        g = lambda k: (re.search(k, b) or [None, ""])[1]
        comps[re.match(r'"([^"]*)"', b)[1]] = dict(value=g(r'\(value "([^"]*)"\)'), fp=g(r'\(footprint "([^"]*)"\)'), lcsc=g(r'\(name "LCSC"\)\s+\(value "([^"]*)"'),
            path=g(r'\(tstamps "(/[^"]+/)"\)') + re.findall(r'\(tstamps "([^/"]+)"\)', b)[0], dnp='(name "dnp")' in b)
    for b in re.split(r"\(net\s+\(code", s)[1:]:
        nets[re.search(r'\(name "([^"]*)"', b)[1]] = re.findall(r'\(node\s+\(ref "([^"]*)"\)\s+\(pin "([^"]*)"', b)
    return comps, nets


def logo(b, x, y, width):
    """The project's logo on the front silkscreen, read from brand/svg/logo-mono-black.svg. x, y: top left corner of the drawing, in mm."""
    g = ET.parse(HERE.parent.parent / "brand/svg/logo-mono-black.svg").getroot(); vx, vy, vw, _ = map(float, g.get("viewBox").split())
    k = width / vw; pt = lambda u, v: P(x + (u - vx) * k, y + (v - vy) * k)

    def outlines(d, sc=1, dx=0, dy=0):                   # points of each closed shape; curves in 16 segments
        out = []
        for c, a in re.findall(r"([A-Za-z])([^A-Za-z]*)", d):
            v = [float(n) for n in re.findall(r"-?[\d.]+", a)]; q = [(v[i] * sc + dx, v[i + 1] * sc + dy) for i in range(0, len(v) - 1, 2)]
            if c == "M": out.append(q)
            elif c == "L": out[-1] += q
            elif c == "C":
                for i in range(0, len(q), 3):
                    p0 = out[-1][-1]; p1, p2, p3 = q[i:i + 3]
                    out[-1] += [tuple((1 - t) ** 3 * p0[j] + 3 * t * (1 - t) ** 2 * p1[j] + 3 * t * t * (1 - t) * p2[j] + t ** 3 * p3[j] for j in (0, 1)) for t in (n / 16 for n in range(1, 17))]
            elif c == "A":                                # quarter circles that turn right, as in the waves
                assert v[0] == v[1] and v[3:5] == [0, 1], "arc not handled"
                (ax, ay), (ex, ey), r = out[-1][-1], (v[5] * sc + dx, v[6] * sc + dy), v[0] * sc
                h = math.hypot(ex - ax, ey - ay) / 2; m = math.sqrt(max(r * r - h * h, 0)) / (2 * h); cx, cy = (ax + ex) / 2 - (ey - ay) * m, (ay + ey) / 2 + (ex - ax) * m
                a0 = math.atan2(ay - cy, ax - cx); da = (math.atan2(ey - cy, ex - cx) - a0) % (2 * math.pi)
                out[-1] += [(cx + r * math.cos(a0 + da * n / 16), cy + r * math.sin(a0 + da * n / 16)) for n in range(1, 17)]
            else: assert c == "Z", f"SVG command {c} not handled"
        return out

    def area(shapes):                                     # a shape inside another one is a hole
        s = pcbnew.SHAPE_POLY_SET()
        for o in shapes:
            t = pcbnew.SHAPE_POLY_SET(); t.NewOutline()
            for u in o: t.Append(pt(*u))
            t.Simplify(); s.BooleanXor(t)
        return s

    def stroke(shapes, w):
        s = pcbnew.SHAPE_POLY_SET()
        for o in shapes:
            for q, r in zip(o, o[1:]):
                e = pcbnew.PCB_SHAPE(b); e.SetShape(pcbnew.SHAPE_T_SEGMENT); e.SetStart(pt(*q)); e.SetEnd(pt(*r)); e.SetWidth(mm(w * k)); e.TransformShapeToPolygon(s, pcbnew.F_SilkS, 0, mm(.005), pcbnew.ERROR_INSIDE)
        s.Simplify(); return s

    svg = "{http://www.w3.org/2000/svg}"; done = pcbnew.SHAPE_POLY_SET()
    leaf = g.find(f"{svg}g"); dx, dy, sc = map(float, re.fullmatch(r"translate\((\S+) (\S+)\) scale\((\S+)\)", leaf.get("transform")).groups())
    fold = g.find(f"{svg}mask/{svg}path"); done.Append(area(outlines(leaf.find(f"{svg}path").get("d"), sc, dx, dy)))
    done.BooleanSubtract(stroke(outlines(fold.get("d"), sc, dx, dy), float(fold.get("stroke-width")) * sc))
    for e in g.findall(f"{svg}path"):
        o = outlines(e.get("d")); done.Append(area(o) if e.get("stroke") is None else stroke(o, float(e.get("stroke-width"))))
    done.Fracture()
    c = done.BBox(); print("logo:", done.OutlineCount(), "pieces,", [round(pcbnew.ToMM(v) - o, 1) for v, o in ((c.GetLeft(), OX), (c.GetTop(), OY), (c.GetRight(), OX), (c.GetBottom(), OY))])
    for i in range(done.OutlineCount()):                  # KiCad keeps one outline per shape
        z = pcbnew.PCB_SHAPE(b); z.SetShape(pcbnew.SHAPE_T_POLY); z.SetPolyShape(pcbnew.SHAPE_POLY_SET(done.Outline(i))); z.SetLayer(pcbnew.F_SilkS); z.SetFilled(True); z.SetWidth(0); b.Add(z)


def place_names(b):
    """Put each printed part name beside its part, clear of pads, holes, printed lines and other names."""
    gap = mm(.2); grow = lambda r: pcbnew.BOX2I(pcbnew.VECTOR2I(r.GetLeft() - gap, r.GetTop() - gap), pcbnew.VECTOR2L(r.GetWidth() + 2 * gap, r.GetHeight() + 2 * gap))
    fs = list(b.GetFootprints()); busy = [grow(p.GetBoundingBox()) for f in fs for p in f.Pads()]
    for f in fs: busy += [grow(g.GetBoundingBox()) for g in f.GraphicalItems() if g.GetLayer() == pcbnew.F_SilkS]
    for d in b.GetDrawings():
        if d.GetLayer() == pcbnew.F_SilkS: busy.append(grow(d.GetBoundingBox()))
    for f in sorted(fs, key=lambda f: f.GetReference()):
        t = f.Reference()
        if not t.IsVisible() or t.GetLayer() != pcbnew.F_SilkS: continue
        body = [p.GetBoundingBox() for p in f.Pads() if p.GetAttribute() != pcbnew.PAD_ATTRIB_NPTH] + [g.GetBoundingBox() for g in f.GraphicalItems() if g.GetLayer() == pcbnew.F_SilkS]
        x1, y1, x2, y2 = min(r.GetLeft() for r in body), min(r.GetTop() for r in body), max(r.GetRight() for r in body), max(r.GetBottom() for r in body)
        t.SetTextAngleDegrees(0); t.SetKeepUpright(False); w, h = t.GetBoundingBox().GetWidth() // 2, t.GetBoundingBox().GetHeight() // 2; best = None
        for k in range(0, 31):                               # further and further from the part, by 0.1 mm
            g = mm(.25 + .1 * k); xs = [x1 + (x2 - x1) * i // 8 for i in (4, 3, 5, 2, 6, 1, 7, 0, 8)]; ys = [y1 + (y2 - y1) * i // 8 for i in (4, 3, 5, 2, 6, 1, 7, 0, 8)]
            for x, y in [(x, y1 - g - h) for x in xs] + [(x, y2 + g + h) for x in xs] + [(x1 - g - w, y) for y in ys] + [(x2 + g + w, y) for y in ys]:
                r = pcbnew.BOX2I(pcbnew.VECTOR2I(int(x - w), int(y - h)), pcbnew.VECTOR2L(2 * w, 2 * h))
                if r.GetTop() < mm(OY + .5) or r.GetBottom() > mm(OY + H - .5) or r.GetLeft() < mm(OX + .5) or r.GetRight() > mm(OX + W - .5): continue      # off the board
                if not any(r.Intersects(o) for o in busy): best = (x, y, r); break
            if best: break
        if not best: print("no room for the name of", f.GetReference()); continue
        t.SetPosition(pcbnew.VECTOR2I(int(best[0]), int(best[1]))); busy.append(grow(best[2]))


def main():
    comps, nets = netlist()
    out = HERE / f"{PROJ}.kicad_pcb"
    b = pcbnew.BOARD()
    ds = b.GetDesignSettings(); ds.SetBoardThickness(mm(1.0)); b.SetCopperLayerCount(2)
    netof = {}
    for n, pins in nets.items():
        ni = pcbnew.NETINFO_ITEM(b, n); b.Add(ni)
        for p in pins: netof[p] = ni

    def line(a, c, layer=pcbnew.Edge_Cuts, w=0.1):
        s = pcbnew.PCB_SHAPE(b); s.SetShape(pcbnew.SHAPE_T_SEGMENT); s.SetStart(P(*a)); s.SetEnd(P(*c)); s.SetLayer(layer); s.SetWidth(mm(w)); b.Add(s)

    def text(x, y, t, layer, size=1.2):
        s = pcbnew.PCB_TEXT(b); s.SetText(t); s.SetPosition(P(x, y)); s.SetLayer(layer); s.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size))); s.SetTextThickness(mm(size * .15)); b.Add(s)

    k = CHAMFER; x, y1, y2 = NOTCH
    o = [(k, 0), (W - k, 0), (W, k), (W, y1), (x + 1, y1), (x, y1 + 1), (x, y2 - 1), (x + 1, y2), (W, y2), (W, H - k), (W - k, H), (k, H), (0, H - k), (0, k)]
    for i, p in enumerate(o): line(p, o[(i + 1) % len(o)])

    for name, x, y, d in HOLES:
        f = pcbnew.FOOTPRINT(b); f.SetReference(f"H_{name}"); f.SetValue(f"hole {d} mm"); f.Reference().SetVisible(False); f.Value().SetVisible(False)
        f.SetAttributes(pcbnew.FP_BOARD_ONLY | pcbnew.FP_EXCLUDE_FROM_BOM | pcbnew.FP_EXCLUDE_FROM_POS_FILES)
        p = pcbnew.PAD(f); p.SetAttribute(pcbnew.PAD_ATTRIB_NPTH); p.SetShape(pcbnew.PAD_SHAPE_CIRCLE); v = pcbnew.VECTOR2I(mm(d), mm(d)); p.SetSize(v); p.SetDrillSize(v)
        p.SetLayerSet(p.UnplatedHoleMask()); f.Add(p); f.SetPosition(P(x, y)); b.Add(f)
        r = KEEP / 2 if d == 4.3 else d / 2 + 0.6
        z = pcbnew.ZONE(b); z.SetIsRuleArea(True); z.SetZoneName(f"post {name}"); z.SetLayerSet(pcbnew.LSET.AllCuMask(2))
        z.SetDoNotAllowTracks(True); z.SetDoNotAllowVias(True); z.SetDoNotAllowZoneFills(True); z.SetDoNotAllowPads(False); z.SetDoNotAllowFootprints(False)
        ol = z.Outline(); ol.NewOutline()
        for i in range(48): q = P(x + r * math.cos(i * math.pi / 24), y + r * math.sin(i * math.pi / 24)); ol.Append(q.x, q.y)
        b.Add(z)

    missing = []
    for ref, c in comps.items():
        if not c["fp"]: missing.append(ref); continue
        lib, name = c["fp"].split(":"); d = HERE / "Chlorophyll.pretty" if lib == "Chlorophyll" else Path(f"/usr/share/kicad/footprints/{lib}.pretty")
        f = pcbnew.FootprintLoad(str(d), name); f.SetFPID(pcbnew.LIB_ID(lib, name)); f.SetReference(ref); f.SetValue(c["value"]); f.SetPath(pcbnew.KIID_PATH(c["path"]))
        f.SetDNP(c["dnp"]); f.Reference().SetTextSize(pcbnew.VECTOR2I(mm(1), mm(1))); f.Reference().SetTextThickness(mm(.15))
        if re.match(r"[RC]\d|TP", ref) and "Elec" not in name: f.Reference().SetLayer(pcbnew.F_Fab)      # keeps the silkscreen readable
        if c["lcsc"]: f.SetField("LCSC", c["lcsc"]); f.GetField("LCSC").SetVisible(False)
        b.Add(f); x, y, r = PLACE[ref]; f.SetPosition(P(x, y)); f.SetOrientationDegrees(r)
        if ref == "U3":                                      # thermal vias: 0.2 mm in KiCad's footprint, 0.3 mm is the standard drill
            for p in f.Pads():
                if p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH: p.SetDrillSize(pcbnew.VECTOR2I(mm(.3), mm(.3))); p.SetSize(pcbnew.VECTOR2I(mm(.6), mm(.6)))
            for p in list(f.Pads()):                         # soldered by hand: no solder paste, it would hold the module up
                if not p.IsOnLayer(pcbnew.F_Cu): f.Remove(p)
                else: l = p.GetLayerSet(); l.RemoveLayer(pcbnew.F_Paste); p.SetLayerSet(l)
        for p in f.Pads():
            if (ref, p.GetNumber()) in netof: p.SetNet(netof[ref, p.GetNumber()])
    extra = set(PLACE) - set(comps); assert not extra, extra
    for x1, y1, x2, y2, t in [(a[1], a[2], a[3], a[4], f"max {a[5]} mm") for a in LIMITS]:
        for a, c in (((x1, y1), (x2, y1)), ((x2, y1), (x2, y2)), ((x2, y2), (x1, y2)), ((x1, y2), (x1, y1))): line(a, c, pcbnew.Cmts_User, .15)
        text((x1 + x2) / 2, y2 - 1.2, t, pcbnew.Cmts_User, 1)
    logo(b, 9, 7.5, 52)
    text(19, 4, "TCU rev A - DRAFT", pcbnew.F_SilkS)
    for i, t in enumerate(("3V3", "GND", "39", "40", "41", "42", "6")): text(PLACE["J9"][0] + 2.54 * i, PLACE["J9"][1] - 2.5, t, pcbnew.F_SilkS, .8)      # GPIO numbers of J9
    for i, t in enumerate(("3V3", "GND", "TX", "RX", "EN", "IO0")): text(PLACE["J4"][0] + 2.54 * i, PLACE["J4"][1] + 2.5, t, pcbnew.F_SilkS, .8)
    text(76, PLACE["J8"][1], "GND D- D+ TX RX", pcbnew.F_SilkS, 1); text(109.5, PLACE["J8"][1], "TX RX: 1.8V ONLY", pcbnew.F_SilkS, 1)
    place_names(b)
    pcbnew.SaveBoard(str(out), b)
    pro = HERE / f"{PROJ}.kicad_pro"; j = json.loads(pro.read_text())      # rules: within JLCPCB's standard 2-layer process
    d = j.setdefault("board", {}).setdefault("design_settings", {})
    d.setdefault("rules", {}).update(min_clearance=0.127, min_track_width=0.127, min_through_hole_diameter=0.3, min_via_diameter=0.5, min_via_annular_width=0.1, min_copper_edge_clearance=0.3)
    d.setdefault("rule_severities", {}).update(npth_inside_courtyard="warning")    # corner hole inside the antenna clearance of U3
    j["net_settings"] = {"classes": [{"name": "Default", "clearance": 0.15, "track_width": 0.2, "via_diameter": 0.6, "via_drill": 0.3, "microvia_diameter": 0.3, "microvia_drill": 0.1,
        "diff_pair_gap": 0.2, "diff_pair_width": 0.2, "priority": 2147483647}], "meta": {"version": 4}}
    pro.write_text(json.dumps(j, indent=2, sort_keys=True) + "\n")
    check(b, comps, missing)


def check(b, comps, missing):
    bad = 0; box = {}
    hyp = math.hypot
    for f in b.GetFootprints():
        ref = f.GetReference()
        if ref.startswith("H_"): continue
        f.BuildCourtyardCaches(); c = f.GetCourtyard(pcbnew.F_CrtYd).BBox(); m = pcbnew.ToMM
        bx = [m(c.GetLeft()) - OX, m(c.GetTop()) - OY, m(c.GetRight()) - OX, m(c.GetBottom()) - OY]
        if ref == "U3":                                  # courtyard of the module includes the antenna clearance: use the body
            x, y, _ = PLACE["U3"]; bx = [x - 13.5, y - 9.75, x + 12.8, y + 9.75]
        box[ref] = bx
    for ref, (x1, y1, x2, y2) in box.items():
        fp = comps[ref]["fp"].split(":")[1]; h = HEIGHT.get(fp)
        for n, hx, hy, d in HOLES:
            r = KEEP / 2 if d == 4.3 else d / 2
            for p in b.FindFootprintByReference(ref).Pads():
                q = p.GetBoundingBox(); dx = max(pcbnew.ToMM(q.GetLeft()) - OX - hx, 0, hx - pcbnew.ToMM(q.GetRight()) + OX); dy = max(pcbnew.ToMM(q.GetTop()) - OY - hy, 0, hy - pcbnew.ToMM(q.GetBottom()) + OY)
                if hyp(dx, dy) < r: bad += 1; print("PAD ON POST", ref, p.GetNumber(), n, round(hyp(dx, dy), 2)); break
            if ref not in ("J1", "J2", "J3") and hyp(max(x1 - hx, 0, hx - x2), max(y1 - hy, 0, hy - y2)) < r - .3: bad += 1; print("PART ON POST", ref, n)
        if ref not in ("J1", "J2", "J7") and (x1 < .3 or y1 < .3 or x2 > W + .1 or y2 > H - .3): bad += 1; print("OUTSIDE", ref, [round(v, 1) for v in box[ref]])
        for n, a1, c1, a2, c2, lim in LIMITS:
            if ref not in ("J1", "J2", "J3") and x1 < a2 and x2 > a1 and y1 < c2 and y2 > c1 and not ref.startswith(("TP", "JP")) and (h or 99) > lim: bad += 1; print("TOO HIGH", ref, h, n)
    for s in b.FindFootprintByReference("J3").Pads():       # screws and spacers of the modem card, 2.8 mm around each
        sx, sy = pcbnew.ToMM(s.GetPosition().x) - OX, pcbnew.ToMM(s.GetPosition().y) - OY
        if s.GetAttribute() != pcbnew.PAD_ATTRIB_NPTH or sx < 100: continue
        for ref, (x1, y1, x2, y2) in box.items():
            if ref != "J3" and hyp(max(x1 - sx, 0, sx - x2), max(y1 - sy, 0, sy - y2)) < 2.8: bad += 1; print("UNDER A CARD SCREW", ref)
    r = sorted(box)
    for i, a in enumerate(r):
        for c in r[i + 1:]:
            A, B = box[a], box[c]
            if "J3" in (a, c):                            # only the socket itself blocks other parts, the card is above them
                A, B = [([72.35, 4.3, 84.3, 36.95] if n == "J3" else box[n]) for n in (a, c)]
            if A[0] < B[2] - .01 and A[2] > B[0] + .01 and A[1] < B[3] - .01 and A[3] > B[1] + .01: bad += 1; print("OVERLAP", a, c)
    print(len(box), "parts placed,", bad, "problems; no footprint:", missing)


if __name__ == "__main__":
    os.chdir(HERE); main()

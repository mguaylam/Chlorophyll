#!/usr/bin/env python3
"""Draft routing of chlorophyll-tcu.kicad_pcb. Run generate_board.py first: it starts from a board without tracks.

Power is drawn by hand below (copper areas, rows of vias); the signals are routed by maze.cpp.
WARNING: it overwrites the board. Stop using it once somebody edits the tracks in KiCad.
Two layers: front = parts, signals, power areas / back = ground, some signals, the modem supply.
"""
import hashlib, math, os, subprocess, sys, tempfile
from pathlib import Path
import pcbnew
from generate_board import HERE, PROJ, W, H, OX, OY, HOLES, KEEP, P, mm

F, B = pcbnew.F_Cu, pcbnew.B_Cu
CL, VIA, DRILL = 0.15, 0.6, 0.3
SEED = 1                                                   # order of equal connections; try others (SEED=n) if ground ends up in pieces
G3, VM, V12 = "+3V3", "+3V3_MODEM", "+12V_P"
box = lambda a, b, c, d: [(a, b), (c, b), (c, d), (a, d)]
# front copper areas: net, outline
POURS = [
    ("+12V_IN", [(67.4, 62.9), (73.0, 62.9), (73.0, 65.6), (67.4, 65.6)]),
    ("+12V_F", [(67.4, 58.2), (82.4, 58.2), (82.4, 61.1), (77.2, 61.1), (77.2, 65.6), (73.4, 65.6), (73.4, 61.3), (67.4, 61.3)]),
    (V12, [(79.6, 61.8), (82.6, 61.8), (82.6, 56.6), (79.8, 56.6), (79.8, 53.4), (82.6, 53.4), (82.6, 49.9), (80.0, 49.9), (80.0, 47.0), (87.9, 47.0), (87.9, 47.9), (90.3, 47.9), (90.3, 48.85), (88.0, 48.85), (88.0, 50.2), (84.1, 50.2), (84.1, 60.6), (90.0, 60.6), (90.0, 65.7), (79.6, 65.7)]),
    ("BUCK_SW", [(93.6, 46.5), (96.6, 46.2), (100.8, 46.2), (100.8, 42.5), (103.5, 42.5), (103.5, 50.3), (100.8, 50.3), (100.8, 49.2), (97.0, 49.2), (97.0, 47.7), (93.6, 47.7)]),
    (G3, [(90.4, 40.15), (109.6, 40.15), (109.6, 46.8), (113.2, 46.8), (113.2, 53.5), (106.9, 53.5), (106.9, 42.2), (90.4, 42.2)]),
    (VM, [(73.4, 39.9), (85.4, 39.9), (85.4, 42.4), (77.0, 42.4), (77.0, 46.7), (73.4, 46.7)]), (VM, box(92.5, 37.0, 95.2, 40.0)), (VM, box(97.1, 37.0, 100.6, 40.0)),
]
# heart of the power areas on the front, and the way of the feedback line: no other signal may cut it
WHOLE = [("BUCK_FB", 95.6, 51.2, 97.0, 51.9), (VM, 92.7, 37.1, 95.0, 39.1), (V12, 82.8, 50.4, 83.9, 61.5), (V12, 79.8, 62.0, 89.8, 65.5), (V12, 80.2, 47.2, 87.7, 48.0), (V12, 87.0, 48.1, 90.0, 48.7), ("+12V_F", 67.6, 59.7, 82.2, 60.9), (G3, 97.0, 40.4, 109.4, 41.9), (G3, 107.1, 42.0, 109.4, 50.0), ("BUCK_SW", 97.0, 47.0, 103.3, 49.0)]
VM_BACK = [(75.6, 7), (81.2, 7), (81.2, 37.0), (100.9, 37.0), (100.9, 40.4), (86.0, 40.4), (86.0, 42.7), (72.8, 42.7), (72.8, 39.0), (75.6, 39.0)]      # modem supply on the back
# rows of vias inside those areas: net, area, pitch
STITCH = [("+12V_IN", box(71.4, 63.0, 73.0, 65.6), .85), (VM, box(73.4, 41.55, 85.4, 42.2), 1.2), (VM, box(92.5, 37.0, 95.2, 39.2), .9), (VM, box(97.1, 37.0, 99.3, 39.2), .9),
          ("GND", box(73.6, 52.4, 77, 55.0), 1.0), ("GND", box(94.4, 42.6, 96.9, 45.2), .8), ("GND", box(110.4, 43.0, 114.2, 44.2), 1.0), ("GND", box(106.8, 57.0, 111.4, 57.9), 1.0), ("GND", box(82.7, 43.6, 84.6, 46.7), .8), ("GND", box(82.0, 35.4, 86.4, 36.8), 1.1), ("GND", box(71.8, 36.2, 74.8, 37.6), 1.1),
          ("GND", box(133.6, 66.4, 135.6, 68.4), 1.0), ("GND", box(140.0, 70.0, 142.6, 71.5), 1.0)]
PLANES = {"GND": ([(1, 1, W - 1, H - 1)], [(74.9, 6.3, 81.9, 43.4), (72.1, 38.3, 86.7, 43.4), (81, 36.3, 101.6, 41.1)]), VM: ([(76.1, 7.5, 80.7, 42.2), (81, 37.5, 100.4, 39.9)], [])}
POURED = {V12: "C37 C3 C4 C5 D2 U1 TP1", VM: "C23 C24 C25 C26 C38 Q1 Q2 C14", G3: "L1 C7 Q2 TP2"}       # pads inside a copper area; C2 and C9 start the tracks
SOLID = "U1 C2 C37 C3 C4 C5 C7 C8 C9 C23 C24 C25 C26 C38 D1 D3".split()      # full copper contact with the ground areas: current or heat
PAIRS = [("M_USB_DP", "M_USB_DN"), ("USB_DP", "USB_DN"), ("USB_BUS_DP", "USB_BUS_DN"), ("BUS_CANH", "BUS_CANL"), ("CAN_H", "CAN_L")]
WIDTH = {"DAMP": .5, "ANT": .8, G3: .4, V12: .6, "EV_ACT_12V": .8, "+12V_F": .3, "ACC_12V": .25, "IGN_12V": .25, "USB_SHELL": .5, "BUS_CANH": .25, "BUS_CANL": .25, "SIM_VDD": .5, "BUCK_SW": .5}


# +3V3 in separate branches: the feedback (R6) straight from C8; the modem switch and the CAN side from Q1. The copper area joins C8 and Q1
OWN = {G3: (("R6", "C8"), ("R9", "C39", "U4", "C19", "R21", "R24", "R40", "Q1"))}
SHARED = ("C8",)


def main():
    path = str(HERE / f"{PROJ}.kicad_pcb"); b = pcbnew.LoadBoard(path)
    if b.GetTracks(): sys.exit("this board already has tracks: run generate_board.py first")
    code = lambda n: b.FindNet(n).GetNetCode()
    pads = []                                              # x1 y1 x2 y2 mask net ref number name
    for f in b.GetFootprints():
        for p in f.Pads():
            q = p.GetBoundingBox(); t = pcbnew.ToMM; npth = p.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH; g = .1 if npth else 0
            m = 3 if p.GetAttribute() in (pcbnew.PAD_ATTRIB_PTH, pcbnew.PAD_ATTRIB_NPTH) else 1 if p.IsOnLayer(F) else 0
            if m: pads.append((t(q.GetLeft()) - OX - g, t(q.GetTop()) - OY - g, t(q.GetRight()) - OX + g, t(q.GetBottom()) - OY + g, m, -1 if npth or not p.GetNetname() else p.GetNetCode(), f.GetReference(), p.GetNumber(), p.GetNetname()))
    for r in SOLID:
        for p in b.FindFootprintByReference(r).Pads(): p.SetLocalZoneConnection(pcbnew.ZONE_CONNECTION_FULL)
    vias, tracks = [], []

    def track(x1, y1, x2, y2, w, layer, net):
        s = pcbnew.PCB_TRACK(b); s.SetStart(P(x1, y1)); s.SetEnd(P(x2, y2)); s.SetWidth(mm(w)); s.SetLayer(layer); s.SetNetCode(code(net)); b.Add(s); tracks.append((x1, y1, x2, y2, w, layer, net))

    def via(x, y, net):
        v = pcbnew.PCB_VIA(b); v.SetPosition(P(x, y)); v.SetWidth(mm(VIA)); v.SetDrill(mm(DRILL)); v.SetNetCode(code(net)); b.Add(v); vias.append((x, y, net))

    def zone(net, pts, layers, prio, solid=False):
        z = pcbnew.ZONE(b); s = pcbnew.LSET()
        for l in layers: s.AddLayer(l)
        z.SetLayerSet(s); z.SetNetCode(code(net)); z.SetAssignedPriority(prio); z.SetLocalClearance(mm(.2)); z.SetMinThickness(mm(.2)); z.SetThermalReliefGap(mm(.25)); z.SetThermalReliefSpokeWidth(mm(.35))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL if solid else pcbnew.ZONE_CONNECTION_THERMAL); z.SetZoneName(f"{net} area"); z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
        o = z.Outline(); o.NewOutline()
        for x, y in pts: q = P(x, y); o.Append(q.x, q.y)
        b.Add(z)

    pads.sort(key=lambda p: (p[6], p[7], p[0], p[1]))        # KiCad saves the parts in random order: same input, same board

    def free(x, y, net):
        r = VIA / 2
        for x1, y1, x2, y2, m, n, *_ in pads:
            if math.hypot(max(x1 - x, 0, x - x2), max(y1 - y, 0, y - y2)) < r + (.05 if n == code(net) else .2): return False
        return all(math.hypot(x - a, y - c) > .78 for a, c, _ in vias) and all(math.hypot(x - hx, y - hy) > KEEP / 2 + r for _, hx, hy, d in HOLES if d == 4.3)

    for i, (net, pts) in enumerate(POURS): zone(net, pts, [F], 20 + i, True)
    edge = box(.5, .5, W - .5, H - .5)
    zone("GND", edge, [F, B], 0); zone(VM, VM_BACK, [B], 6, True)
    # 12 V from the M67 lead to the fuse, on the back, under the connector
    track(58.8, 69.5, 58.8, 74.4, .75, F, "+12V_IN")
    for y in (70.8, 71.7, 72.6, 73.5, 74.4): via(58.8, y, "+12V_IN")
    for a, c in (((58.8, 70.8), (58.8, 74.4)), ((58.8, 72.6), (70.6, 72.6)), ((70.6, 72.6), (72.2, 71.0)), ((72.2, 71.0), (72.2, 63.6))): track(*a, *c, 1.5, B, "+12V_IN")
    # ground of D11: left to the router, its via can end up in a pocket between the SIM lines
    for a, c in (((57.4, 29.6), (57.4, 30.2)), ((57.4, 30.2), (58.0, 30.8)), ((58.0, 30.8), (58.6, 30.8))): track(*a, *c, .2, F, "GND")
    via(58.6, 30.8, "GND")
    track(112.0, 43.6, 105.5, 43.6, 1.0, B, "GND")         # ground of C7 to the ground plane under the converter: signals could cut it off
    for x in (91.4, 92.6):                                 # under the exposed pad of the buck converter
        for y in (47.8, 49.0, 50.2): via(x, y, "GND")
    assert free(86.3, 50.9, "GND"); via(86.3, 50.9, "GND")     # between the ground pads of C3 and C5, the input capacitors
    for net, a, pitch in STITCH:
        (x1, y1), (x2, y2) = a[0], a[2]; y = y1 + .35; n = len(vias)
        while y <= y2 - .25:
            x = x1 + .35
            while x <= x2 - .3:
                if free(x, y, net): via(round(x, 1), round(y, 1), net)
                x += pitch
            y += pitch
        print(f"{len(vias) - n:3d} vias  {net} {a[0]}")

    # input of the maze router
    u = lambda v: f"{v * 10:.2f}"; out = [f"{round(W * 10) + 1} {round(H * 10) + 1} {CL * 10} {VIA * 5}"]; names = []
    for p in pads:
        g = .06 if p[6] == "U1" else 0                     # this footprint asks for 0.2 mm around its pads
        out.append(f"R {u(p[0] - g)} {u(p[1] - g)} {u(p[2] + g)} {u(p[3] + g)} {p[4]} {p[5]}")
    for f in b.GetFootprints():
        for z in f.Zones():
            if z.GetIsRuleArea() and z.GetDoNotAllowTracks() and f.GetReference() != "U3":
                q = z.GetBoundingBox(); t = pcbnew.ToMM; out.append(f"R {u(t(q.GetLeft()) - OX + .1)} {u(t(q.GetTop()) - OY + .1)} {u(t(q.GetRight()) - OX - .1)} {u(t(q.GetBottom()) - OY - .1)} 1 -1")
    for _, x, y, d in HOLES: out.append(f"K {u(x)} {u(y)} {u(KEEP / 2 if d == 4.3 else d / 2 + .6)}")
    j3 = [p for p in pads if p[6] == "J3" and abs(p[2] - p[0] - 2.4) < .05]
    for p in j3: out.append(f"K {u((p[0] + p[2]) / 2)} {u((p[1] + p[3]) / 2)} 28")      # screws of the modem card
    for p in pads:
        if p[6] == "J7" and p[5] == -1: out.append(f"K {u((p[0] + p[2]) / 2)} {u((p[1] + p[3]) / 2)} 32")      # screw heads under M113
    for x, y, n in vias: out.append(f"R {u(x - .27)} {u(y - .27)} {u(x + .27)} {u(y + .27)} 3 {code(n)}")
    for x1, y1, x2, y2, w, l, n in tracks:
        k = max(1, int(math.hypot(x2 - x1, y2 - y1) / .3))
        for i in range(k + 1): x, y = x1 + (x2 - x1) * i / k, y1 + (y2 - y1) * i / k; out.append(f"R {u(x - w / 2)} {u(y - w / 2)} {u(x + w / 2)} {u(y + w / 2)} {1 if l == F else 2} {code(n)}")
    u3 = [p for p in pads if p[6] == "U3"]; ax = max(p[2] for p in u3 if p[7] in ("1", "40")) + .3
    out.append(f"R {u(ax)} {u(22.4)} {u(W)} {u(70.8)} 3 -1")                            # antenna of a WROOM-1, 15 mm around it
    for x1, y1, x2, y2 in [(80, 47, 90.3, 50.2), (82.5, 50, 84.2, 62), (79.6, 61.8, 90, 65.7), (67.4, 58.2, 82.4, 65.6), (93.6, 42.5, 103.5, 50.3), (106.9, 42.5, 113.2, 53.5), (73.4, 39.9, 85.4, 42.2), (73.4, 42.2, 77.0, 46.7), (90.4, 37, 100.6, 42.2)]: out.append(f"S {u(x1)} {u(y1)} {u(x2)} {u(y2)} 1")
    out.append(f"R {u(85.4)} {u(46.5)} {u(91.0)} {u(51.8)} 2 {code('GND')}")      # back of the converter's input loop: ground only
    for n, *r in WHOLE: out.append("R " + " ".join(u(v) for v in r) + f" 1 {code(n)}")
    for x1, y1, x2, y2 in PLANES["GND"][1] + [(80, 42.3, 110, 56.5)]: out.append(f"S {u(x1)} {u(y1)} {u(x2)} {u(y2)} 2")
    for n, (inc, exc) in PLANES.items():
        for k, l in (("P", inc), ("X", exc)):
            for r in l: out.append(f"{k} {code(n)} " + " ".join(u(v) for v in r))
    for n, k in PAIRS: out.append(f"G {code(n)} {code(k)}")
    nets = {}
    for p in pads:
        if p[5] > 0: nets.setdefault(p[8], []).append(p)
    conns = []
    for n, ps in nets.items():
        rec = lambda p: f"{u(p[0])} {u(p[1])} {u(p[2])} {u(p[3])} {p[4]}"
        if n in PLANES:
            for p in ps:
                if p[4] == 3 or p[6] in POURED.get(n, "").split() or (p[6], p[7]) in (("U1", "9"), ("U3", "41"), ("D11", "2")): continue
                side = min(p[2] - p[0], p[3] - p[1]); area = (p[2] - p[0]) * (p[3] - p[1]); w = .2 if side < .45 else .3 if side < .8 else .5
                for _ in range(4 if area > 6 else 2 if p[6] in ("J3", "J1") and n in (VM, "GND") and p[6] == "J1" or n == VM and p[6] == "J3" or area > 1.8 else 1): conns.append((side, f"V {code(n)} {u(w)} {rec(p)}", n, w, p[6] + "." + p[7]))
        elif n not in ("+12V_IN",) and len(ps) > 1 and not n.startswith("unconnected"):
            skip = {"BUCK_SW": ("D3", "L1"), "+12V_F": ("D1", "D2")}.get(n, ()); ps = [p for p in ps if p[6] not in skip]; w = WIDTH.get(n, .2)
            ps = [p for p in ps if p[6] not in POURED.get(n, "").split()]; ps.sort(key=lambda p: (p[0], p[1])); d = math.hypot(ps[0][0] - ps[-1][0], ps[0][1] - ps[-1][1])
            own = [[p for p in ps if p[6] in g] for g in OWN.get(n, ())]; taken = [p for g in own for p in g if p[6] not in SHARED]
            for k, g in enumerate([[p for p in ps if p not in taken]] + own): conns.append((10 + d, f"C {code(n)} {u(w)} {len(g)} " + " ".join(rec(p) for p in g), n, w, "all" if not k else g[0][6]))
    seed = int(os.environ.get("SEED", SEED)); mix = lambda c: hashlib.md5(f"{seed} {c[2]} {c[4]} {c[1]}".encode()).hexdigest()
    conns.sort(key=lambda c: (c[0], mix(c))); out += [c[1] for c in conns]
    with tempfile.TemporaryDirectory() as t:
        exe = f"{t}/maze"; subprocess.run(["g++", "-O2", "-std=c++20", "-o", exe, str(HERE / "maze.cpp")], check=True)
        res = subprocess.run([exe], input="\n".join(out), text=True, stdout=subprocess.PIPE, check=True).stdout
    fail = []
    for line in res.splitlines():
        k, i, *v = line.split(); c = conns[int(i)]; v = [int(x) for x in v]
        if k == "F": fail.append(f"{c[2]} {c[4]}")
        elif k == "T": track(v[1] / 10, v[2] / 10, v[3] / 10, v[4] / 10, c[3], (F, B)[v[0]], c[2])
        else: via(v[0] / 10, v[1] / 10, c[2])
    print(len(conns), "connections,", len(fail), "not routed:", fail)
    def clear(x, y):                                       # ground vias everywhere there is room: the back is the only ground plane
        r = VIA / 2
        for x1, y1, x2, y2, w, _, n in tracks:
            if n == "GND": continue
            q = (x2 - x1) ** 2 + (y2 - y1) ** 2; t = max(0, min(1, ((x - x1) * (x2 - x1) + (y - y1) * (y2 - y1)) / q)) if q else 0
            if math.hypot(x - x1 - t * (x2 - x1), y - y1 - t * (y2 - y1)) < r + w / 2 + .22: return False
        return free(x, y, "GND") and 1 < x < W - 1 and 1 < y < H - 1 and not (x > ax - .5 and 22 < y < 71)
    areas = [z for z in b.Zones() if not z.GetIsRuleArea() and z.GetNetname() != "GND"]; n = len(vias)
    screws = [((p[0] + p[2]) / 2, (p[1] + p[3]) / 2, 3.2) for p in pads if p[5] == -1 and p[6] in ("J3", "J7")] + [(x, y, d / 2 + .6) for _, x, y, d in HOLES]
    for i in range(int(W / 5)):
        for k in range(int(H / 5)):
            x, y = 2.5 + 5 * i, 2.5 + 5 * k
            if clear(x, y) and all(math.hypot(x - c, y - d) > r + .3 for c, d, r in screws) and not any(z.Outline().Collide(P(x, y), mm(.55)) for z in areas): via(x, y, "GND")
    print(len(vias) - n, "ground vias added")
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    fills = [z.GetFilledPolysList(l) for z in b.Zones() if not z.GetIsRuleArea() and z.GetNetname() == "GND" for l in (F, B)]
    for v in [t for t in b.GetTracks() if t.Type() == pcbnew.PCB_VIA_T and t.GetNetname() == "GND"]:      # a ground via that no ground area reaches is useless
        if not any(s.Collide(v.GetPosition(), mm(VIA / 2)) for s in fills): print("removed, alone:", [round(pcbnew.ToMM(c) - 50, 1) for c in v.GetPosition()]); b.Delete(v)
    for z in b.Zones():                                    # a power area cut in two still passes KiCad's checks, through a few vias
        if not z.GetIsRuleArea() and z.GetNetname() != "GND":
            for l in z.GetLayerSet().Seq():
                if z.GetFilledPolysList(l).OutlineCount() != 1: print("SPLIT AREA", z.GetNetname(), b.GetLayerName(l), z.GetFilledPolysList(l).OutlineCount())
    b.BuildConnectivity(); print("seed", seed, "- pieces of ground or nets left apart:", b.GetConnectivity().GetUnconnectedCount(False))
    pcbnew.SaveBoard(path, b)


if __name__ == "__main__":
    main()

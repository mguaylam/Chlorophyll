#!/usr/bin/env python3
"""Reference 3D model of the original TCU case: writes case-cover.step and case-bottom.step (no dependency).

A clean model drawn from the owner's caliper readings, completed by a 3D scan. It shows where the case is,
to check the board against it. It is NOT precise enough to make a replacement case.
Coordinates as in docs/tcu-board.md: X from the left edge of the board, Y from its top edge, connectors at the bottom,
Z = 0 on the component side of the board. The files use Y upwards (Y = -Y), like KiCad's 3D models.
Each half is a set of simple blocks that touch or overlap, not one single solid. The walls hidden from view are drawn full.
"""
import math
from pathlib import Path

# caliper readings (docs/tcu-board.md)
DEEP, LOW, BRASS_MID, BRASS_EDGE, RAIL, FRAME = 20.5, 14.0, 10.5, 1.1, 0.4, 3.0      # height above the board
BOARD, UNDER = 1.0, 3.1                                    # thickness of the board, free height under it
# 3D scan, about 0.5 mm: outside of the case, 155 (caliper) x 90 x 30 mm
X1, X2, Y1, Y2, HEIGHT = -2.5, 152.5, -3.2, 87.0, 30.0
WALL = 1.2                                                 # assumed, from the inside and outside widths
FLOOR = -BOARD - UNDER; SKIN = (HEIGHT - DEEP + FLOOR) / 2 # floor and ceiling: what is left of the height, shared equally (assumed)
JOINT = -0.6                                               # rim of the cover: 21.1 mm under the ceiling (caliper)
POSTS = [(4.5, 5.8), (145.0, 6.1), (5.0, 67.2), (145.0, 66.3), (59.4, 61.4), (99.9, 61.2)]
PINS = [(146.6, 12.3), (40.0, 81.4)]                       # locating pins, 3.0 mm; their length is assumed
# openings of the connector side: name, x1, x2, height above the board (widths: caliper for M67 and M113, scan for M68; heights: scan, M68 caliper)
OPENINGS = [("M68", 4.5, 28.75, 14.0 + JOINT), ("M67", 54.1, 104.2, 13.4), ("M113", 134.0, 145.2, 12.7)]
DOOR = 30.1, 49.8, 19.9, 54.8                              # SIM door, closed: x1, x2 (19.7 mm wide, caliper), y1, y2 (scan)
PLASTIC, FRAME_C, RAIL_C, BRASS_C, DOOR_C = (.25, .27, .3), (.36, .5, .62), (.85, .4, .2), (.8, .62, .25), (.5, .62, .4)      # colours, only to tell the parts apart


def shape(points, z1, z2, col=PLASTIC): return points, z1, z2, col


def block(x1, y1, z1, x2, y2, z2, col=PLASTIC): return shape([(x1, y1), (x2, y1), (x2, y2), (x1, y2)], z1, z2, col)


def round_post(x, y, d, z1, z2, col=PLASTIC, n=32): return shape([(x + d / 2 * math.cos(2 * math.pi * i / n), y + d / 2 * math.sin(2 * math.pi * i / n)) for i in range(n)], z1, z2, col)


def ring(z1, z2, front):
    """The four walls between two heights; front: pieces of the connector side."""
    return [block(X1, Y1, z1, X2, Y1 + WALL, z2), block(X1, Y1 + WALL, z1, X1 + WALL, Y2 - WALL, z2), block(X2 - WALL, Y1 + WALL, z1, X2, Y2 - WALL, z2)] + front


def cover():
    top = DEEP + SKIN; a, b, c, d = DOOR; y1, y2 = Y1 + WALL, Y2 - WALL
    front = []; x = X1
    for _, o1, o2, h in OPENINGS:
        front += [block(x, y2, JOINT, o1, Y2, DEEP), block(o1, y2, h, o2, Y2, DEEP)]; x = o2
    front.append(block(x, y2, JOINT, X2, Y2, DEEP))
    out = ring(JOINT, DEEP, front)
    # ceiling, and the SIM door
    out += [block(X1, Y1, DEEP, a, Y2, top), block(b, Y1, DEEP, X2, Y2, top), block(a, Y1, DEEP, b, c, top), block(a, d, DEEP, b, Y2, top), block(a, c, DEEP, b, d, top, DOOR_C)]
    # lower ceiling, X 20 to 70.5: a ledge all around, with hollows (scan) beside the door and behind the connectors
    x1, x2, h = 27.2, 65.5, 70.0                           # x1 to x2: door frame and hollows; from y = h: hollow behind the connectors
    out += [block(20, y1, LOW, x1, y2, DEEP), block(x2, y1, LOW, 70.5, y2, DEEP), block(x1, 80, LOW, x2, y2, DEEP), block(x1, h, 17.8, x2, 80, DEEP)]
    out += [block(62.5, 25.2, 16, x2, h, DEEP), block(52.7, 25.2, 16, 62.5, 36.5, DEEP), block(52.7, 48, 17, 62.5, h, DEEP), block(52.7, 36.5, LOW, 62.5, 48, DEEP)]
    # walls around the SIM card: two rails that almost touch the board, and the flat parts above and below the opening
    out += [block(x1, 14.5, RAIL, a, 52, DEEP, RAIL_C), block(b, 14.5, RAIL, 52.7, 52, DEEP, RAIL_C)]
    out += [block(x1, y1, FRAME, 64.2, 14.5, DEEP, FRAME_C), block(a, 14.5, FRAME, b, c, DEEP, FRAME_C), shape([(52.7, 14.5), (64.2, 14.5), (64.2, 22.5), (61.5, 25.2), (52.7, 25.2)], FRAME, DEEP, FRAME_C)]
    out += [block(a, d, FRAME, b, 56, DEEP, FRAME_C), block(x1, 52, FRAME, a, 56, DEEP, FRAME_C), block(b, 52, FRAME, 52.7, 56, DEEP, FRAME_C)]
    out.append(shape([(x1, 56), (52.7, 56), (55.5, 59), (55.5, 64), (50, 69.7), (30, 69.7), (x1, 67)], FRAME, DEEP, FRAME_C))
    out.append(round_post(57.5, 42.2, 10.4, BRASS_MID, LOW, BRASS_C))      # insert in the middle
    # brass inserts of the end walls; the right ones reach 5.9 mm from the inside of the wall (caliper), X 144.5 on the scan
    for u, v in ((16.5, 25), (49.5, 61.5)): out += [block(X1 + WALL, u, BRASS_EDGE, 5.0, v, DEEP, BRASS_C), block(144.5, u, BRASS_EDGE, X2 - WALL, v, DEEP, BRASS_C)]
    out += [block(X1 + WALL, 25, 6.7, 5.5, 49.5, DEEP), block(144.5, 25, 4.0, X2 - WALL, 49.5, DEEP)]      # wall between them, scan only
    # bosses that rest on the board around the two locating pins
    out += [round_post(PINS[1][0], PINS[1][1], 6.3, 0, DEEP), block(38, 83.5, 0, 42, y2, DEEP), block(143, 9, 0, X2 - WALL, 15.5, DEEP)]
    return out + [round_post(x, y, 9, 0, DEEP) for x, y in POSTS]


def bottom():
    y2 = Y2 - WALL; z = FLOOR
    return [block(X1, Y1, z - SKIN, X2, Y2, z)] + ring(z, JOINT, [block(X1, y2, z, X2, Y2, JOINT)]) + [round_post(x, y, 9, z, -BOARD) for x, y in POSTS] + [round_post(x, y, 3, z, 1.5) for x, y in PINS]


def step(path, name, prisms):
    """Writes the blocks as solids in a STEP file (AP214)."""
    rows = []

    def e(s): rows.append(s); return f"#{len(rows)}"
    f = lambda v: f"{v:.4f}"; many = lambda v: "(" + ",".join(v) + ")"
    point = lambda p: e(f"CARTESIAN_POINT('',{many(map(f, p))})"); direction = lambda p: e(f"DIRECTION('',{many(f'{v:.9f}' for v in p)})")
    app = e("APPLICATION_CONTEXT('automotive design')"); e(f"APPLICATION_PROTOCOL_DEFINITION('international standard','automotive_design',2000,{app})")
    product = e(f"PRODUCT('{name}','{name}','',({e(f'PRODUCT_CONTEXT({chr(39)*2},{app},{chr(39)}mechanical{chr(39)})')}))"); e(f"PRODUCT_RELATED_PRODUCT_CATEGORY('part','',({product}))")
    shape = e(f"PRODUCT_DEFINITION_SHAPE('','',{e(f'PRODUCT_DEFINITION({chr(39)*2},{chr(39)*2},{e(f'PRODUCT_DEFINITION_FORMATION({chr(39)*2},{chr(39)*2},{product})')},{e(f'PRODUCT_DEFINITION_CONTEXT({chr(39)}part definition{chr(39)},{app},{chr(39)}design{chr(39)})')})')})")
    length = e("(LENGTH_UNIT() NAMED_UNIT(*) SI_UNIT(.MILLI.,.METRE.))"); angle = e("(NAMED_UNIT(*) PLANE_ANGLE_UNIT() SI_UNIT($,.RADIAN.))"); solid = e("(NAMED_UNIT(*) SI_UNIT($,.STERADIAN.) SOLID_ANGLE_UNIT())")
    err = e(f"UNCERTAINTY_MEASURE_WITH_UNIT(LENGTH_MEASURE(1.E-04),{length},'distance_accuracy_value','')")
    ctx = e(f"(GEOMETRIC_REPRESENTATION_CONTEXT(3) GLOBAL_UNCERTAINTY_ASSIGNED_CONTEXT(({err})) GLOBAL_UNIT_ASSIGNED_CONTEXT(({length},{angle},{solid})) REPRESENTATION_CONTEXT('','3D'))")
    styles = {}

    def look(col):
        if col not in styles:
            style = e(f"FILL_AREA_STYLE('',({e(f'FILL_AREA_STYLE_COLOUR({chr(39)*2},{e(f"COLOUR_RGB({chr(39)*2},{f(col[0])},{f(col[1])},{f(col[2])})")})')}))")
            styles[col] = e(f"PRESENTATION_STYLE_ASSIGNMENT(({e(f'SURFACE_STYLE_USAGE(.BOTH.,{e(f'SURFACE_SIDE_STYLE({chr(39)*2},({e(f'SURFACE_STYLE_FILL_AREA({style})')}))')})')}))")
        return styles[col]
    solids, styled = [], []
    for outline, z1, z2, col in prisms:
        assert z2 > z1, (outline[0], z1, z2)
        o = [(x, -y) for x, y in outline]
        if sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(o, o[1:] + o[:1])) < 0: o.reverse()
        n = len(o); P = [(x, y, z) for z in (z1, z2) for x, y in o]; ids = [point(p) for p in P]; V = [e(f"VERTEX_POINT('',{i})") for i in ids]; edges = {}

        def edge(a, b):
            k = min(a, b), max(a, b)
            if k not in edges:
                d = [P[k[1]][i] - P[k[0]][i] for i in range(3)]; l = math.hypot(*d)
                edges[k] = e(f"EDGE_CURVE('',{V[k[0]]},{V[k[1]]},{e(f'LINE({chr(39)*2},{ids[k[0]]},{e(f'VECTOR({chr(39)*2},{direction([c / l for c in d])},1.)')})')},.T.)")
            return e(f"ORIENTED_EDGE('',*,*,{edges[k]},{'.T.' if a < b else '.F.'})")
        faces = []
        for loop in [list(range(n))[::-1], list(range(n, 2 * n))] + [[i, (i + 1) % n, (i + 1) % n + n, i + n] for i in range(n)]:
            u = [P[loop[1]][i] - P[loop[0]][i] for i in range(3)]; lu = math.hypot(*u); u = [c / lu for c in u]
            m = (0, 0, -1) if loop[0] == n - 1 and len(loop) == n and loop[-1] == 0 else (0, 0, 1) if loop[0] == n else (u[1], -u[0], 0)
            axis = e(f"AXIS2_PLACEMENT_3D('',{ids[loop[0]]},{direction(m)},{direction(u)})")
            bound = e(f"EDGE_LOOP('',{many([edge(a, b) for a, b in zip(loop, loop[1:] + loop[:1])])})")
            faces.append(e(f"ADVANCED_FACE('',({e(f'FACE_OUTER_BOUND({chr(39)*2},{bound},.T.)')}),{e(f'PLANE({chr(39)*2},{axis})')},.T.)"))
        s = e(f"MANIFOLD_SOLID_BREP('',{e(f'CLOSED_SHELL({chr(39)*2},{many(faces)})')})"); solids.append(s); styled.append(e(f"STYLED_ITEM('',({look(col)}),{s})"))
    origin = e(f"AXIS2_PLACEMENT_3D('',{point((0, 0, 0))},{direction((0, 0, 1))},{direction((1, 0, 0))})")
    e(f"SHAPE_DEFINITION_REPRESENTATION({shape},{e(f'ADVANCED_BREP_SHAPE_REPRESENTATION({chr(39)}{name}{chr(39)},{many([origin] + solids)},{ctx})')})")
    e(f"MECHANICAL_DESIGN_GEOMETRIC_PRESENTATION_REPRESENTATION('',{many(styled)},{ctx})")
    path.write_text("ISO-10303-21;\nHEADER;\nFILE_DESCRIPTION(('Reference model, not for manufacturing'),'2;1');\n"
        f"FILE_NAME('{path.name}','2026-12-31T00:00:00',(''),(''),'generate_case.py','','');\nFILE_SCHEMA(('AUTOMOTIVE_DESIGN {{ 1 0 10303 214 1 1 1 1 }}'));\nENDSEC;\nDATA;\n"
        + "".join(f"#{i + 1}={r};\n" for i, r in enumerate(rows)) + "ENDSEC;\nEND-ISO-10303-21;\n")
    print(path.name, len(prisms), "blocks,", path.stat().st_size // 1024, "kB")


if __name__ == "__main__":
    here = Path(__file__).resolve().parent
    step(here / "case-cover.step", "TCU case, cover", cover()); step(here / "case-bottom.step", "TCU case, bottom", bottom())

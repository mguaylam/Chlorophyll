#!/usr/bin/env python3
"""Write the project footprints in Chlorophyll.pretty. Dimensions come from the maker drawings.

Connectors: origin = centre of the lead row, vehicle side towards +y, seen from the component side.
Modem socket: KiCad's own footprint plus the two card screw holes. The card itself is drawn on
F.Fab but is not a courtyard: low parts may sit under it.
"""
from pathlib import Path

OUT = Path(__file__).parent / "Chlorophyll.pretty"
OUT.mkdir(exist_ok=True)


def write(name, descr, body, ref_y, val_y):
    head = [f'(footprint "{name}" (version 20240108) (generator "generate_footprints.py") (layer "F.Cu")',
            f' (descr "{descr}") (attr smd)',
            f' (property "Reference" "REF**" (at 0 {ref_y} 0) (layer "F.SilkS") (effects (font (size 1 1) (thickness 0.15))))',
            f' (property "Value" "{name}" (at 0 {val_y} 0) (layer "F.Fab") (effects (font (size 1 1) (thickness 0.15))))']
    (OUT / f"{name}.kicad_mod").write_text("\n".join(head + body + [")"]) + "\n")


def smd(n, x, y, w, h):
    """Only used by M67 and M68, soldered by hand: no solder paste."""
    return f' (pad "{n}" smd rect (at {x:.3f} {y:.3f}) (size {w} {h}) (layers "F.Cu" "F.Mask"))'


def tht(n, x, y, w, h, drill):
    shape = "circle" if w == h else "oval"
    return f' (pad "{n}" thru_hole {shape} (at {x:.3f} {y:.3f}) (size {w} {h}) (drill {drill}) (layers "*.Cu" "*.Mask"))'


def hole(x, y, d):
    return f' (pad "" np_thru_hole circle (at {x:.3f} {y:.3f}) (size {d} {d}) (drill {d}) (layers "*.Cu" "*.Mask"))'


def rect(x1, y1, x2, y2, layer, w):
    return f' (fp_rect (start {x1:.3f} {y1:.3f}) (end {x2:.3f} {y2:.3f}) (stroke (width {w}) (type solid)) (fill none) (layer "{layer}"))'


def edge(half, y):
    return [f' (fp_line (start {-half} {y:.3f}) (end {half} {y:.3f}) (stroke (width 0.1) (type dash)) (layer "Dwgs.User"))',
            f' (fp_text user "Hirose board edge" (at 0 {y + 1:.3f} 0) (layer "Dwgs.User") (effects (font (size 0.8 0.8) (thickness 0.1))))']


def dot(x, y):
    return f' (fp_circle (center {x:.3f} {y}) (end {x + 0.15:.3f} {y}) (stroke (width 0.2) (type solid)) (fill none) (layer "F.SilkS"))'


# M68: Hirose CL0767-0153-7. Pads 0.7 x 2.7, pitch 1.0; shell legs 4.5 and 6.65 behind the pads.
order = [n for k in range(8, 0, -1) for n in (k, k + 8)]
x = {n: -7.5 + i for i, n in enumerate(order)}
write("Hirose_GT17HN-16DP-2H", "Hirose GT17HN-16DP-2H, 16-pin right-angle, drawing CL0767-0153-7. Hirose recommends a 1.6 mm PCB.",
      [smd(n, x[n], 0, 0.7, 2.7) for n in order]
      + [tht("SH", sx, y, 2, 2, 1.2) for sx in (-11.1, 11.1) for y in (5.85, 8.0)]
      + [hole(sx, 8.0, 1.1) for sx in (-7.5, 7.5)]
      + [rect(-11.3, 1.65, 11.3, 13.95, "F.Fab", 0.1), rect(-12.4, -1.6, 12.4, 14.2, "F.CrtYd", 0.05), dot(x[1], -1.9)]
      + edge(13, 10.95), -3, 9.5)

# M67: Hirose CL0775-0090-3-10. Pads 0.75 x 3.6, pitch 1.1; retention legs 8.9 behind the pads.
order = [n for k in range(20, 0, -1) for n in (k, k + 20)]
x = {n: -21.45 + 1.1 * i for i, n in enumerate(order)}
write("Hirose_GT25H2-40DP-2.2H", "Hirose GT25H2-40DP-2.2H(10), 40-pin right-angle, drawing EDC-361742-10-00. Hirose recommends a 1.6 mm PCB.",
      [smd(n, x[n], 0, 0.75, 3.6) for n in order]
      + [p for sx in (-25.765, 25.765) for p in (tht("MP", sx, 10.7, 2, 7.4, 1.2), tht("MP", sx, 8.55, 2, 2, 1.2), tht("MP", sx, 12.85, 2, 2, 1.2))]
      + [rect(-25.05, 2.35, 25.05, 18.7, "F.Fab", 0.1), rect(-27.6, -2.05, 27.6, 18.95, "F.CrtYd", 0.05), dot(x[1], -2.4)]
      + edge(28.5, 15.525), -3.5, 6)

# M113: Hirose GT16 catalogue, page 53. Two M3 screws (diameter 2.5 mm in the plastic) come from under the board.
write("Hirose_GT16C-1P-DS", "Hirose GT16C-1P-DS, antenna connector, right-angle, GT16 catalogue p. 53. Origin = centre pin. Two M3 screws from below. Hirose shows a 1.6 mm PCB.",
      [tht("1", 0, 0, 1.7, 1.7, 1)] + [tht("2", sx, -0.9, 1.7, 1.7, 1) for sx in (-2.05, 2.05)] + [hole(sx, 6.575, 3.5) for sx in (-6.6, 6.6)]
      + [rect(-4.8, -1.0, 4.8, 14.075, "F.Fab", 0.1), rect(-9.1, 4.075, 9.1, 9.075, "F.Fab", 0.1), rect(-9.35, -1.95, 9.35, 14.3, "F.CrtYd", 0.05)]
      + [rect(sx - 3, 3.575, sx + 3, 9.575, "B.CrtYd", 0.05) for sx in (-6.6, 6.6)]
      + edge(9, 11.175), -3, 5)

# Modem: TE 1775838-2 pads as in KiCad (checked against C-1775838 rev H), plus the full-card screw holes.
s = Path("/usr/share/kicad/footprints/Connector_PCBEdge.pretty/BUS_PCI_Express_Mini.kicad_mod").read_text().rstrip()
assert s.endswith(")")
s = s.replace('"BUS_PCI_Express_Mini"', '"MiniPCIe_TE_1775838-2_FullCard"')
extra = [hole(sx, -48.05, 2.2) for sx in (-12.1, 12.1)]
extra += [rect(-15.5, -50.8, 15.5, -4, "F.Fab", 0.1), rect(-15.75, -51.05, 15.75, -5.4, "Dwgs.User", 0.1)]
(OUT / "MiniPCIe_TE_1775838-2_FullCard.kicad_mod").write_text(s[:-1] + "\n".join(extra) + "\n)\n")

#!/usr/bin/env python3
"""Draw the roadmap arrow of the README: roadmap-light.svg and roadmap-dark.svg.

To move the project forward, change STEPS or NOW below, then run:
    python3 docs/images/roadmap.py
Needs the same tools as brand/build.py (pycairo, Pango, Montserrat).
"""
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "brand"))
sys.dont_write_bytecode = True
from build import FOREST, INK, LEAF, MIST, outline  # noqa: E402

# Title, then two short lines. The first is the starting point. NOW is the step in progress: those before it are done.
STEPS = [
    ("Car offline", "2G and Nissan's", "service are gone"),
    ("Original studied", "Firmware, connectors,", "messages of the car"),
    ("Board designed", "Circuit, layout, 3D,", "on paper only"),
    ("Firmware logic", "Tested with a", "simulated car"),
    ("Parts and checks", "Modem, connectors,", "last review"),
    ("First board", "Built, then tested", "on a desk"),
    ("Version 1", "Climate, charging and", "battery over LTE"),
    ("Radio online", "Its services are back,", "over HTTPS"),
    ("Version 2", "Live video,", "Wi-Fi 6"),
]
NOW = 4

WIDTH, HEIGHT, MID, FIRST, PITCH = 1200, 440, 232, 92, 126
LOOKS = {  # text, soft text, accent, empty part of the arrow, page
    "light": (INK, "#4b6b5e", FOREST, "#d5e5dc", "#ffffff"),
    "dark": (MIST, "#a9c6b8", LEAF, "#2b4439", "#0d1117"),
}


def text(string, size, center, baseline, color, font):
    path, right = outline(string, size, 0, baseline, font)
    x = min(max(center - right / 2, 8), WIDTH - 8 - right)
    return f'<path transform="translate({x:.1f} 0)" fill="{color}" d="{path}"/>'


def draw(look):
    ink, soft, accent, empty, page = LOOKS[look]
    bold, medium = "Montserrat Bold", "Montserrat Medium"
    xs = [FIRST + i * PITCH for i in range(len(STEPS))]
    now = xs[NOW]
    top, bottom = MID - 17, MID + 17
    out = [
        f'<defs><linearGradient id="done" x1="0" x2="1"><stop stop-color="{LEAF}"/>'
        f'<stop offset="1" stop-color="{FOREST}"/></linearGradient></defs>',
        f'<path fill="{empty}" d="M{now} {top}H1150V{MID - 36}L1194 {MID}L1150 {MID + 36}V{bottom}H{now}Z"/>',
        f'<path fill="url(#done)" d="M{now} {top}H29A17 17 0 0 0 29 {bottom}H{now}Z"/>',
    ]
    for label, center, color in (("START", xs[0], soft), ("DONE", (xs[1] + xs[NOW - 1]) / 2, accent), ("NOW", now, ink),
                                 ("NEXT", (xs[NOW + 1] + xs[-1]) / 2, soft)):
        out.append(text(label, 19, center, 26, color, bold))
    half = PITCH / 2 - 8
    for a, b, color in ((xs[0] - 60, xs[0] + half, soft), (xs[1] - half + 2, now - half, accent), (now - half + 10, now + half - 10, ink),
                        (now + half, xs[-1] + 60, soft)):
        out.append(f'<path stroke="{color}" stroke-width="3" stroke-linecap="round" d="M{a} 40H{b}"/>')
    for i, (x, (title, one, two)) in enumerate(zip(xs, STEPS)):
        above = i % 2 == 0
        color = ink if i <= NOW else soft
        base = 88 if above else 348
        line = (MID - 64, MID - 28) if above else (MID + 28, MID + 88)
        out.append(f'<path stroke="{accent if i <= NOW else empty}" stroke-width="2.5" d="M{x} {line[0]}V{line[1]}"/>')
        out.append(text(title, 22, x, base, color, bold))
        out.append(text(one, 17, x, base + 27, color if i == NOW else soft, medium))
        out.append(text(two, 17, x, base + 50, color if i == NOW else soft, medium))
        if i == 0:
            out.append(f'<circle cx="{x}" cy="{MID}" r="21" fill="{page}" stroke="{FOREST}" stroke-width="5"/>')
        elif i < NOW:
            out.append(f'<circle cx="{x}" cy="{MID}" r="25" fill="{FOREST}" stroke="{page}" stroke-width="4"/>'
                       f'<path fill="none" stroke="#fff" stroke-width="5" stroke-linecap="round" '
                       f'stroke-linejoin="round" d="M{x - 10} {MID + 1}l7 8l14 -17"/>')
        elif i == NOW:
            out.append(f'<circle cx="{x}" cy="{MID}" r="31" fill="{page}" stroke="{accent}" stroke-width="6"/>'
                       f'<circle cx="{x}" cy="{MID}" r="15" fill="{accent}"/>')
        else:
            out.append(f'<circle cx="{x}" cy="{MID}" r="21" fill="{page}" stroke="{soft}" stroke-width="4"/>')
    done = ", ".join(s[0] for s in STEPS[1:NOW])
    todo = ", ".join(s[0] for s in STEPS[NOW + 1:])
    label = f"Roadmap. Start: {STEPS[0][0]}. Done: {done}. Now: {STEPS[NOW][0]}. Next: {todo}."
    (HERE / f"roadmap-{look}.svg").write_text(
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}" height="{HEIGHT}" '
        f'viewBox="0 0 {WIDTH} {HEIGHT}" role="img" aria-label="{label}"><title>{label}</title>'
        + "".join(out) + "</svg>\n")


for name in LOOKS:
    draw(name)

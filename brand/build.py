#!/usr/bin/env python3
"""Generate every Chlorophyll logo file in brand/svg and brand/png.

Needs pycairo, PyGObject with Pango, the Montserrat font (Medium) and
ImageMagick with librsvg. Usage: python3 brand/build.py
"""
import pathlib
import subprocess

import cairo
import gi

gi.require_version("Pango", "1.0")
gi.require_version("PangoCairo", "1.0")
from gi.repository import Pango, PangoCairo  # noqa: E402

HERE = pathlib.Path(__file__).resolve().parent
LEAF, FOREST, INK, MIST = "#34d17f", "#0f9d63", "#12372a", "#f0fdf4"
FONT = "Montserrat Medium"

UPPER = "M432 80C250 72 84 130 84 300C84 350 100 392 128 420C190 290 290 180 432 80Z"
LOWER = "M432 80C440 262 382 428 212 428C180 428 152 424 128 420C190 290 290 180 432 80Z"
FOLD = "M128 420C190 290 290 180 432 80"
WAVES = "M332 106A64 64 0 0 1 392 166M340 46A124 124 0 0 1 452 158"
PLACE = 'transform="translate(-16 100.8) scale(.8)"'


def mark(upper=LEAF, lower=FOREST):
    return (
        f'<g {PLACE}><path fill="{upper}" d="{UPPER}"/><path fill="{lower}" d="{LOWER}"/></g>'
        f'<path fill="none" stroke="{upper}" stroke-width="29" stroke-linecap="round" d="{WAVES}"/>'
    )


def mark_mono(color):
    """One colour: a gap replaces the change of tone along the fold."""
    return (
        '<mask id="fold" maskUnits="userSpaceOnUse" x="0" y="0" width="512" height="512">'
        '<rect width="512" height="512" fill="#fff"/>'
        f'<path fill="none" stroke="#000" stroke-width="20" stroke-linecap="square" d="{FOLD}"/></mask>'
        f'<g {PLACE}><path mask="url(#fold)" fill="{color}" d="{UPPER}{LOWER}"/></g>'
        f'<path fill="none" stroke="{color}" stroke-width="29" stroke-linecap="round" d="{WAVES}"/>'
    )


def outline(string, size, x, baseline, font=FONT):
    """Text as an SVG path starting at x. Returns (path, right edge)."""
    ctx = cairo.Context(cairo.RecordingSurface(cairo.CONTENT_ALPHA, None))
    layout = PangoCairo.create_layout(ctx)
    desc = Pango.FontDescription(font)
    desc.set_absolute_size(size * Pango.SCALE)
    layout.set_font_description(desc)
    layout.set_text(string, -1)
    PangoCairo.layout_path(ctx, layout)
    left, _, right, _ = ctx.path_extents()
    dx, dy = x - left, baseline - layout.get_baseline() / Pango.SCALE
    out = []
    for kind, pts in ctx.copy_path():
        out.append("MLCZ"[kind] + " ".join(
            f"{v + (dy if i % 2 else dx):.1f}" for i, v in enumerate(pts)))
    return "".join(out), right + dx


def name(first, second, size, x, baseline):
    a, right = outline("chloro", size, x, baseline)
    b, right = outline("phyll", size, right + size * 18 / 195, baseline)
    return f'<path fill="{first}" d="{a}"/><path fill="{second}" d="{b}"/>', right


def svg(file, box, body):
    x, y, w, h = box
    path = HERE / "svg" / f"{file}.svg"
    path.parent.mkdir(exist_ok=True)
    path.write_text(
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" '
        f'viewBox="{x} {y} {w} {h}" role="img" aria-label="Chlorophyll">'
        f"<title>Chlorophyll</title>{body}</svg>\n")
    return path, w


def png(source, out, width):
    path, w = source
    target = HERE / "png" / f"{out}.png"
    target.parent.mkdir(exist_ok=True)
    subprocess.run(["magick", "-background", "none", "-density", str(96 * width / w),
                    str(path), "-resize", f"{width}x", "-strip", str(target)], check=True)


def main():
    square = (29, 7, 460, 460)
    icon = svg("mark", square, mark())
    for size in (32, 64, 256, 1024):
        png(icon, f"mark-{size}", size)
    for label, color in (("black", "#000"), ("white", "#fff")):
        png(svg(f"mark-mono-{label}", square, mark_mono(color)), f"mark-mono-{label}-1024", 1024)

    avatar = (f'<rect width="512" height="512" fill="{INK}"/>'
              f'<g transform="translate(256 256) scale(.72) translate(-259 -237)">{mark()}</g>')
    png(svg("avatar", (0, 0, 512, 512), avatar), "avatar-512", 512)

    looks = {
        "light": (mark(), INK, FOREST),
        "dark": (mark(), MIST, LEAF),
        "mono-black": (mark_mono("#000"), "#000", "#000"),
        "mono-white": (mark_mono("#fff"), "#fff", "#fff"),
    }
    for look, (symbol, first, second) in looks.items():
        text, right = name(first, second, 195, 500, 350)
        png(svg(f"logo-{look}", (27, 7, round(right) + 24 - 27, 460), symbol + text),
            f"logo-{look}-1600", 1600)
        text, right = name(first, second, 150, 40, 610)
        width = round(right) + 40
        shifted = f'<g transform="translate({width / 2 - 259:.1f} 0)">{symbol}</g>'
        png(svg(f"logo-stacked-{look}", (0, 7, width, 670), shifted + text),
            f"logo-stacked-{look}-1024", 1024)

    text, right = name(MIST, LEAF, 195, 500, 350)
    scale = 960 / (right - 51)
    tagline, end = outline("Open-source telematics for the Nissan Leaf", 38, 0, 0)
    social = (f'<rect width="1280" height="640" fill="{INK}"/>'
              f'<g transform="translate(160 {270 - 237 * scale:.1f}) scale({scale:.4f}) translate(-51 0)">'
              f"{mark()}{text}</g>"
              f'<path transform="translate({640 - end / 2:.1f} 500)" fill="{MIST}" d="{tagline}"/>')
    png(svg("social-preview", (0, 0, 1280, 640), social), "social-preview", 1280)

    swatches = "".join(
        f'<rect x="{i * 200}" width="200" height="120" fill="{c}"/>'
        for i, c in enumerate((LEAF, FOREST, INK, MIST)))
    svg("palette", (0, 0, 800, 120), swatches)


if __name__ == "__main__":
    main()

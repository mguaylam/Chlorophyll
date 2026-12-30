#!/usr/bin/env python3
"""Check that JLCPCB will put every part on its pads, the right way round.

For each factory part it downloads JLCPCB's own footprint (EasyEDA library, by LCSC number), places it with
our cpl.csv and measures the distance to our pads. Run fabrication.py first.
Usage: check_placement.py [fabrication folder]
"""
import csv, json, math, subprocess, sys, tempfile
from pathlib import Path
import pcbnew
from generate_board import HERE, PROJ

# their pad -> our pad, where the numbers differ. Polarity read on the pin names of their symbols.
AK = {"1": "2", "2": "1"}                                  # they count the anode first, KiCad the cathode
SAME = {"D2": AK, "D3": AK, "D4": AK, "J6": {"3": "2"}, "J3": {"53": "MP", "54": "MP"},
        "J5": {"C1": "1", "C2": "2", "C3": "3", "C5": "5", "C6": "6", "C7": "7", "SW": "CD", "1": "SH", "2": "SH", "3": "SH"}}
LIMIT, SHIFT = .5, .15                                     # mm: one pad (their pads may be longer), whole part
CACHE = Path(tempfile.gettempdir()) / "jlcpcb-footprints"


def fetch(code):
    f = CACHE / f"{code}.json"
    if not f.exists():
        CACHE.mkdir(parents=True, exist_ok=True)
        url = f"https://easyeda.com/api/products/{code}/components?version=6.4.19.5"
        r = subprocess.run(["curl", "-sf", "--compressed", "-m", "30", url], capture_output=True)
        if r.returncode or not r.stdout.startswith(b"{"): sys.exit(f"{code}: no answer. The site limits the number of requests: try later, or save {url} as {f}")
        f.write_bytes(r.stdout)
    return json.loads(f.read_text())["result"]["packageDetail"]["dataStr"]


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else HERE.parent / "fabrication"); mm = pcbnew.ToMM
    b = pcbnew.LoadBoard(str(HERE / f"{PROJ}.kicad_pcb")); cpl = {r["Designator"]: r for r in csv.DictReader(open(out / "cpl.csv"))}
    parts = [r for r in csv.DictReader(open(HERE / "bom.csv")) if r["Fitted by"] == "factory"]; n = bad = 0
    for r in parts:
        d = fetch(r["LCSC"])
        ox, oy = float(d["head"]["x"]), float(d["head"]["y"])
        theirs = [(q[8], (float(q[2]) - ox) * .254, (float(q[3]) - oy) * .254) for q in (s.split("~") for s in d["shape"] if s.startswith("PAD~"))]
        for ref in r["Designator"].split(","):
            c = cpl[ref]; a = math.radians(float(c["Rotation"])); X, Y = float(c["Mid X"]), -float(c["Mid Y"]); n += 1; gaps = []
            ours = [(p.GetNumber(), mm(p.GetPosition().x), mm(p.GetPosition().y)) for p in b.FindFootprintByReference(ref).Pads()]
            either = ref[0] in "RLF" or ref == "D1" or (ref[0] == "C" and not r["Footprint"].startswith("CP"))      # no polarity
            for num, x, y in theirs:
                if ref == "U1" and num == "9": continue    # exposed pad: drawn in several pieces
                px, py = X + x * math.cos(a) + y * math.sin(a), Y - x * math.sin(a) + y * math.cos(a)
                gaps.append(min(((math.hypot(px - u, py - v), px - u, py - v) for k, u, v in ours if either or k == SAME.get(ref, {}).get(num, num)), default=(99, 99, 99)))
            worst = max(gaps)[0]; shift = math.hypot(sum(g[1] for g in gaps), sum(g[2] for g in gaps)) / len(gaps)
            if worst > LIMIT or shift > SHIFT: bad += 1; print(f"WRONG {ref} {r['Comment']}: worst pad {worst:.2f} mm, whole part {shift:.2f} mm")
    print(n, "parts checked,", bad, "wrong"); sys.exit(bad > 0)


if __name__ == "__main__":
    main()

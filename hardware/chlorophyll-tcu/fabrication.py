#!/usr/bin/env python3
"""Write the files JLCPCB asks for: gerbers.zip, bom.csv and cpl.csv (parts fitted by the factory only).

Usage: fabrication.py [folder]     default: ../fabrication, not in the repository
"""
import csv, math, re, subprocess, sys, tempfile, zipfile
from pathlib import Path
from generate_board import HERE, PROJ

LAYERS = "F.Cu,B.Cu,F.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts"
# KiCad and JLCPCB do not count the rotation of these packages from the same position, nor always their centre.
# check_placement.py compares the result with JLCPCB's own footprints: run it after any change.
TURN = {r"SO-PowerPAD-8|SOIC-8|SOT-23-6|U\.FL": 270, r"SOT-23$|D_SMA|CP_EIA-7343": 180}
SHIFT = {r"U\.FL": (-.76, 0), r"NSIM-2-C": (0, .35)}        # mm, before rotation, y upwards


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else HERE.parent / "fabrication"); out.mkdir(parents=True, exist_ok=True)
    pcb = str(HERE / f"{PROJ}.kicad_pcb"); run = lambda *a: subprocess.run(["kicad-cli", "pcb", "export", *a, pcb], check=True, capture_output=True)
    with tempfile.TemporaryDirectory() as t:
        run("gerbers", "--layers", LAYERS, "--subtract-soldermask", "--no-x2", "-o", f"{t}/"); run("drill", "--excellon-separate-th", "-o", f"{t}/")
        with zipfile.ZipFile(out / "gerbers.zip", "w", zipfile.ZIP_DEFLATED) as z:
            for f in sorted(Path(t).iterdir()): z.write(f, f.name)
        run("pos", "--format", "csv", "--units", "mm", "--side", "front", "--exclude-dnp", "-o", f"{t}/pos.csv"); pos = {p["Ref"]: p for p in csv.DictReader(open(f"{t}/pos.csv"))}
    parts = [r for r in csv.DictReader(open(HERE / "bom.csv")) if r["Fitted by"] == "factory"]; n = 0
    with open(out / "bom.csv", "w", newline="") as f, open(out / "cpl.csv", "w", newline="") as g:
        b, c = csv.writer(f), csv.writer(g); b.writerow(["Comment", "Designator", "Footprint", "JLCPCB Part #"]); c.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        for r in parts:
            b.writerow([r["Comment"], r["Designator"], r["Footprint"], r["LCSC"]]); turn = next((a for k, a in TURN.items() if re.search(k, r["Footprint"])), 0)
            dx, dy = next((v for k, v in SHIFT.items() if re.search(k, r["Footprint"])), (0, 0))
            for ref in r["Designator"].split(","):
                p = pos[ref]; a = math.radians(float(p["Rot"])); x, y = float(p["PosX"]) + dx * math.cos(a) - dy * math.sin(a), float(p["PosY"]) + dx * math.sin(a) + dy * math.cos(a)
                c.writerow([ref, f"{x:.4f}", f"{y:.4f}", "Top", (float(p["Rot"]) + turn) % 360]); n += 1
    print(n, "parts,", len(parts), "types ->", out)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Profile a raw flash dump in fixed chunks (FF/00 ratio, strings) to delineate regions.
Read-only. Usage: fw_regions.py FILE [chunk_hex]"""
import sys, re, collections
p = sys.argv[1]; cs = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x10000
b = open(p, 'rb').read(); L = len(b)
print(f"size {L:#x}; chunk {cs:#x}")
print(f"{'chunk':>9} {'FF%':>5} {'00%':>5} {'strs':>5} {'uniq':>5}  first strings / notes")
runs = []
for off in range(0, L, cs):
    c = b[off:off+cs]; n = len(c)
    ff = c.count(b'\xff')/n; z = c.count(b'\x00')/n
    strs = [m.group().decode('latin1') for m in re.finditer(rb'[\x20-\x7e]{6,}', c)]
    uniq = len(set(c[0::97]))  # crude byte diversity
    tag = 'ERASED' if ff > 0.98 else ('ZERO' if z > 0.98 else '')
    print(f"{off:#9x} {ff:5.0%} {z:5.0%} {len(strs):5d} {uniq:5d}  {tag} {' | '.join(s[:40] for s in strs[:3])}")

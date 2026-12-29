#!/usr/bin/env python3
"""List absolute 0xA0xxxxxx-looking words in a raw image with their file offset,
plus printable strings. Read-only. Usage: fw_absrefs.py FILE [maxwords]"""
import sys, struct, re
p = sys.argv[1]; mx = int(sys.argv[2]) if len(sys.argv) > 2 else 60
b = open(p, 'rb').read(); L = len(b)
print(f"== {p.split('/')[-1]} size={L:#x}")
words = [(o, struct.unpack_from('<I', b, o)[0]) for o in range(0, L-4, 4)]
a0 = [(o, w) for o, w in words if 0xA0000000 <= w < 0xA0100000]
print(f"words in 0xA0000000..0xA00FFFFF: {len(a0)}")
for o, w in a0[:mx]: print(f"  +{o:#08x}: {w:#010x}   (w-o={w-o:#x}, w-o-8={w-o-8:#x})")
lo = sorted(set(w for _, w in a0)); hi = max(lo) if lo else 0
print(f"  min={min(lo) if lo else 0:#x} max={hi:#x}")
print("strings (>=5 chars):")
for m in re.finditer(rb'[\x20-\x7e]{5,}', b):
    print(f"  +{m.start():#08x}: {m.group().decode('latin1')[:110]}")

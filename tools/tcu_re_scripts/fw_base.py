#!/usr/bin/env python3
"""Infer the load base of a raw ARM image: the mode of (32-bit word - file offset)
over all aligned words that look like flash addresses. Takes paths as arguments."""
import sys, struct, collections
def u32(b, o): return struct.unpack_from('<I', b, o)[0]
for p in sys.argv[1:]:
    b = open(p, 'rb').read(); L = len(b)
    c = collections.Counter()
    for o in range(0, L - 4, 4):
        w = u32(b, o)
        if 0xA0000000 <= w < 0xB0000000:
            d = w - o
            if 0xA0000000 - L <= d <= 0xB0000000:
                c[d] += 1
    top = c.most_common(5)
    print(f"{p.split('/')[-1]:24s} size={L:#x}  " + " | ".join(f"base {k:#010x}: {v} hits" for k, v in top))

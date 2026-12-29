#!/usr/bin/env python3
"""Find project/version banner blocks in each slot. Read-only. Usage: fw_versions.py FILE"""
import sys, re
b = open(sys.argv[1], 'rb').read()
def find_all(hay, needle):
    out, i = [], 0
    while True:
        i = hay.find(needle, i)
        if i < 0: break
        out.append(i); i += 1
    return out
for s in [b'NISSAN_EV', b'NISSAN', b'_DCM', b'May 10 2012', b'__DATE__', b'Jun ', b'Jul ', b'Apr ', b'Mar ', b'Feb ', b'Jan ', b'SW_V', b'SwVer', b'sw_version', b'SW version', b'SW-Version', b'SWVersion']:
    hs = find_all(b, s)
    print(f"{s.decode():14s} {len(hs):3d}: {[hex(h) for h in hs[:14]]}")
print()
# dump the 0x140 bytes around each NISSAN_EV hit and each 'May 10 2012' hit
for s, before, after in [(b'NISSAN_EV', 0x60, 0x180), (b'May 10 2012', 0x80, 0x60)]:
    for h in find_all(b, s):
        ctx = b[max(0,h-before):h+after]
        print(f"-- {s.decode()} @ {h:#x}")
        print("   " + re.sub(rb'[^\x20-\x7e]+', b' | ', ctx).decode('latin1'))

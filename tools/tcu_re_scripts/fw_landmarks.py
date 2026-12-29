#!/usr/bin/env python3
"""Precise landmark search + slot comparison in the flash dump. Read-only.
Usage: fw_landmarks.py FILE"""
import sys, re, hashlib, struct
p = sys.argv[1]; b = open(p, 'rb').read(); L = len(b)
def find_all(hay, needle):
    out, i = [], 0
    while True:
        i = hay.find(needle, i)
        if i < 0: break
        out.append(i); i += 1
    return out
print("== landmark offsets ==")
for s in [b'eep_con', b'eep_cod', b'VIN45678901234567', b'DRV_CASNAD2', b'config_spec.txt', b'May 10 2012',
          b'SMARTI', b'emcppSem', b'POOL1000', b'USBL', b'CJKT', b'Novanto', b'NOVANTO', b'novanto']:
    hits = find_all(b, s)
    print(f"  {s.decode():20s} {len(hits):3d} hits: {[hex(h) for h in hits[:10]]}")

print("\n== context around landmarks ==")
for s in [b'DRV_CASNAD2', b'eep_con', b'config_spec.txt']:
    for h in find_all(b, s)[:2]:
        ctx = b[max(0,h-64):h+200]
        print(f"  -- {s.decode()} @ {h:#x}:")
        print("     " + re.sub(rb'[^\x20-\x7e]+', b' | ', ctx).decode('latin1')[:420])

print("\n== version-like strings (dd.dd[R] / Vxx.xx) ==")
seen = set()
for m in re.finditer(rb'(?<![0-9A-Za-z])(0[0-9]\.[0-9]{2}[A-Za-z]?|V[0-9]{2}\.[0-9]{2}\.[0-9]{2}|[vV]\d+\.\d+\.\d+)(?![0-9A-Za-z])', b):
    k = m.group()
    if k not in seen:
        seen.add(k); print(f"  {m.start():#9x}: {k.decode()}  ctx={re.sub(rb'[^\x20-\x7e]+', b'|', b[m.start()-24:m.end()+24]).decode('latin1')}")
    if len(seen) > 40: break

print("\n== slot1 vs slot2 comparison (64K chunks), slot2 base = first 'USBL' after 0x100000 ==")
s2 = [h for h in find_all(b, b'USBL') if h > 0x100000][0] - 4
print(f"slot2 base {s2:#x}; slot1 extent assumed {s2:#x}")
cs = 0x10000
same = diff = 0
for off in range(0, s2 - cs, cs):
    h1 = hashlib.sha1(b[off:off+cs]).hexdigest(); h2 = hashlib.sha1(b[off+s2:off+s2+cs]).hexdigest()
    e1 = b[off:off+cs].count(b'\xff')/cs; e2 = b[off+s2:off+s2+cs].count(b'\xff')/cs
    tag = 'SAME' if h1 == h2 else 'DIFF'
    if h1 == h2: same += 1
    else: diff += 1
    print(f"  rel {off:#9x}: {tag}  FF% s1={e1:4.0%} s2={e2:4.0%}")
print(f"same={same} diff={diff}")

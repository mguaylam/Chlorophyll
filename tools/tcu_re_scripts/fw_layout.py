#!/usr/bin/env python3
"""Locate each firmware image inside the full flash dump and parse CJKT headers.
Read-only; takes paths as arguments."""
import sys, struct, hashlib, re

def u32(b, o): return struct.unpack_from('<I', b, o)[0]

def sha(b): return hashlib.sha256(b).hexdigest()

def find_all(hay, needle):
    out, i = [], 0
    while True:
        i = hay.find(needle, i)
        if i < 0: break
        out.append(i); i += 1
    return out

def main(d):
    names = ['bootloader.bin', 'program1.bin', 'program2.bin', 'program3.bin',
             'application.bin', 'fulldump_0xA1000000-0xA2010000.bin']
    f = {n: open(f'{d}/{n}', 'rb').read() for n in names}
    full = f[names[-1]]
    print(f"fulldump: {len(full):#x} bytes, sha256 {sha(full)[:16]}")
    print("\n== CJKT headers in fulldump (offset : w0 w1 ~w0==w1? w2 entry) ==")
    for off in find_all(full, b'CJKT'):
        if off < 12: continue
        w0, w1, w2 = u32(full, off-12), u32(full, off-8), u32(full, off-4)
        print(f"  +{off-12:#010x}  w0={w0:#010x} w1={w1:#010x} (~w0:{w1 == (~w0) & 0xffffffff})  w2={w2:#010x}")
    print("\n== 'USBL' / other magics in fulldump ==")
    for m in [b'USBL', b'SIEMENS_BOOTCODE', b'CJKX', b'ELF', b'\x7fELF']:
        hits = find_all(full, m)
        print(f"  {m!r}: {len(hits)} hits, first {[hex(h) for h in hits[:8]]}")
    print("\n== per-image header + location in fulldump ==")
    for n in names[:-1]:
        b = f[n]
        w0, w1, w2 = u32(b, 0), u32(b, 4), u32(b, 8)
        # locate by a 64-byte probe taken at offset 0x20 (skips header) and at 0x100
        probes = {0x20: b[0x20:0x60], 0x100: b[0x100:0x180], len(b)//2: b[len(b)//2: len(b)//2+64]}
        locs = {}
        for po, pr in probes.items():
            if pr.strip(b'\x00\xff') == b'': continue
            hits = find_all(full, pr)
            locs[po] = [hex(h - po) for h in hits[:6]]
        # tail (last 64 non-padded bytes) to get the true size
        stripped = b.rstrip(b'\xff\x00')
        print(f"  {n:22s} size={len(b):#x} ({len(b)})  w0={w0:#x} w1={w1:#x} (~w0:{w1==(~w0)&0xffffffff}) w2={w2:#010x}")
        print(f"  {'':22s}   probe hits (file offset -> fulldump base offset): {locs}")
        print(f"  {'':22s}   last non-FF/00 byte at {hex(len(stripped))}, sha256 {sha(b)[:16]}")
    print("\n== load-base detection: mode of (literal word - file offset) for words in 0xA0000000..0xB0000000 pointing inside the image ==")
    import collections
    for n in names[:-1]:
        b = f[n]; L = len(b)
        c = collections.Counter()
        for o in range(0, L-4, 4):
            w = u32(b, o)
            if 0xA0000000 <= w < 0xB0000000:
                d = w - o
                if 0 <= d and d + L <= 0xB0000000 and (d & 0xFFF) == 0:
                    c[d] += 1
        top = c.most_common(4)
        print(f"  {n:22s} size={L:#x} candidates: " + ", ".join(f"base={hex(k)} hits={v}" for k,v in top))
    # is application.bin == program1 + program2 ?
    p12 = f['program1.bin'] + f['program2.bin']
    print("\n== application.bin == program1+program2 ?", p12 == f['application.bin'])
    # program1 content profile: how much is FF/00?
    for n in names[:-1]:
        b = f[n]
        ff = b.count(b'\xff'); z = b.count(b'\x00')
        print(f"  {n:22s} FF={ff/len(b):6.1%} 00={z/len(b):6.1%}")

if __name__ == '__main__':
    main(sys.argv[1])

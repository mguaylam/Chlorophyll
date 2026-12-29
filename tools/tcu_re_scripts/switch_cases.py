#!/usr/bin/env python3
"""Summarise an ARM switch dispatcher whose jump table is a list of `b` instructions (add pc,pc,rX,lsl 2).
Prints each case: target, block size, strings referenced (ADR / literal), calls (named where known), compares.
Usage: switch_cases.py ASM IMAGE BASE TABLE_ADDR COUNT OUT_TSV"""
import sys, re, struct, bisect
asm, img, base, tbl, cnt, outp = sys.argv[1:7]; base = int(base, 16); tbl = int(tbl, 16); cnt = int(cnt)
b = open(img, 'rb').read()
def u32(a): return struct.unpack_from('<I', b, a - base)[0]
def cstr(a, n=110):
    if not base <= a < base + len(b): return None
    s = b[a - base:a - base + n].split(b'\0')[0]
    return s.decode('latin1') if len(s) >= 4 and all(0x20 <= c < 0x7f for c in s) else None
name = {}
for l in open('out/names.tsv').read().splitlines()[1:]:
    p = l.split('\t'); name[int(p[0], 16)] = p[2]
import os
src = open('scripts/build_package.py').read(); ns = {}
exec(src[src.index('CURATED = {'):src.index('REGION = [')], ns)
for a, n in ns['CURATED'].items(): name[a] = n
cases = []
for k in range(cnt):
    w = u32(tbl + 4 * k); off = w & 0xFFFFFF; off = off - (1 << 24) if off & 0x800000 else off
    cases.append(tbl + 4 * k + 8 + off * 4)
LINE = re.compile(r'0x([0-9a-f]{8})\s+[0-9a-f]{8}\s+(\S+)\s*(.*?)(?:\s+; (.*))?$')
ins = []
for ln in open(asm, errors='replace'):
    m = LINE.search(ln)
    if m: ins.append((int(m.group(1), 16), m.group(2), m.group(3).strip(), m.group(4) or ''))
lines = {}
for a, mn, ops, cmt in ins: lines[a] = (mn, ops, cmt)
out = open(outp, 'w'); out.write('case\tid\ttarget\tsize\tstrings\tcalls\tcompares\n')
uniq = sorted(set(cases))
for k, t in enumerate(cases):
    nxt = min([u for u in uniq if u > t] + [tbl + 0x3800])
    strs, calls, cmps = [], [], []
    for a, mn, ops, cmt in ins:
        if not (t <= a < nxt): continue
        o = [x.strip() for x in ops.split(',')] if ops else []
        if mn in ('add', 'sub') and len(o) == 3 and o[1] == 'pc' and re.match(r'^-?(0x[0-9a-f]+|\d+)$', o[2]):
            s = cstr(a + 8 + (int(o[2], 0) if mn == 'add' else -int(o[2], 0)))
            if s and not re.match(r'^[\w./\\-]+\.(c|cpp|h)$', s): strs.append(s[:80])
        elif mn == 'ldr' and len(o) == 2 and o[1].startswith('[0x'):
            cm = re.search(r'=(0x[0-9a-f]+|\d+)', cmt)
            if cm:
                s = cstr(int(cm.group(1), 0)) or cstr(u32(int(cm.group(1), 0)) if base <= int(cm.group(1), 0) < base + len(b) else 0)
                if s and not re.match(r'^[\w./\\-]+\.(c|cpp|h)$', s): strs.append(s[:80])
        elif mn in ('bl', 'blx', 'b', 'b.w') and o and re.match(r'^0x[0-9a-f]+$', o[0]) and int(o[0], 16) != a:
            tg = int(o[0], 16) & ~1
            if mn in ('bl', 'blx'): calls.append(f'{name.get(tg, "sub_%x" % tg)}@{tg:#x}')
        elif mn == 'cmp': cmps.append(f'{o[0]},{o[1]}' if len(o) > 1 else ops)
        elif mn == 'mov' and len(o) == 2 and o[0] in ('r0', 'r1', 'r2', 'r3') and re.match(r'^0x[0-9a-f]+$', o[1]) and mn:
            pass
    seen = []; [seen.append(x) for x in strs if x not in seen]
    out.write(f'{k}\t{3 + k}\t{t:#x}\t{nxt - t:#x}\t{" | ".join(seen)}\t{" ".join(dict.fromkeys(calls))}\t{" ".join(cmps)}\n')
    print(f'case id={3 + k:<2} @ {t:#x} size {nxt - t:#6x}  calls={len(calls):3}  | {" / ".join(dict.fromkeys(s[:48] for s in seen))[:150]}')

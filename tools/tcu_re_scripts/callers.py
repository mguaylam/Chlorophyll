#!/usr/bin/env python3
"""Callers / callees from the reference index.
Usage: callers.py OUTDIR to ADDR...     (who calls these)
       callers.py OUTDIR from ADDR...   (what these call)"""
import sys, bisect, collections
d = sys.argv[1]; mode = sys.argv[2]; addrs = [int(a, 16) for a in sys.argv[3:]]
starts = []; names = {}; modes = {}
for l in open(f'{d}/funcs.tsv').read().splitlines()[1:]:
    a, m, e, r = l.split('\t'); starts.append(int(a, 16)); modes[int(a, 16)] = m
for l in open(f'{d}/names.tsv').read().splitlines()[1:]:
    p = l.split('\t'); names[int(p[0], 16)] = p[2]
starts.sort()
def encl(a):
    i = bisect.bisect_right(starts, a) - 1
    return starts[i] if i >= 0 else None
def label(f):
    return f'{names.get(f, "sub_" + f"{f:x}")} @{f:#x}' if f else '?'
want = set(addrs) | {a | 1 for a in addrs} | {a & ~1 for a in addrs}
inc = collections.defaultdict(list); outg = collections.defaultdict(list)
for l in open(f'{d}/refs.tsv'):
    ia, k, ta = l.split('\t'); ia = int(ia, 16); ta = int(ta, 16)
    if k in ('bl', 'blx', 'tbl', 'tblx'):
        if mode == 'to' and ta in want: inc[ta].append((ia, k))
        if mode == 'from' and encl(ia) in want: outg[encl(ia)].append((ia, k, ta))
for a in addrs:
    if mode == 'to':
        print(f'-> callers of {label(a)} ({modes.get(a,"?")}):')
        for ta in (a, a | 1):
            for ia, k in sorted(inc.get(ta, [])):
                f = encl(ia); print(f'     {k:4s} @ {ia:#010x} from {label(f)} ({modes.get(f,"?")})')
    else:
        print(f'<- callees of {label(a)}:')
        for ia, k, ta in sorted(outg.get(a, [])):
            f = ta & ~1; print(f'     {k:4s} @ {ia:#010x} -> {label(f)} ({modes.get(f,"?")})')

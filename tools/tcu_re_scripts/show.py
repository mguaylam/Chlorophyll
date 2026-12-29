#!/usr/bin/env python3
"""Print pseudocode of functions from out/all.c. Usage: show.py ALL_C IDX_TSV KEY...  (KEY = 0xADDR prefix, exact name, or name substring)"""
import sys, re
allc, idx = sys.argv[1], sys.argv[2]; keys = sys.argv[3:]
rows = [l.rstrip('\n').split('\t') for l in open(idx).read().splitlines()[1:]]
want = []
for k in keys:
    hit = False
    for r in rows:
        a, st, m, n = r[0], r[1], r[2], r[3]
        if (k.startswith('0x') and a.startswith(k.lower())) or n == k or (not k.startswith('0x') and k in n):
            want.append(a); hit = True
    if not hit: print(f'!! no function matches {k!r}')
want = list(dict.fromkeys(want))
data = open(allc).read()
for a in want:
    m = re.search(r'// ===== FUNC ' + a + r'\b.*?(?=\n// ===== FUNC |\Z)', data, re.S)
    if m: print(m.group(0).rstrip() + '\n')
    else: print(f'!! {a} not in listing (use zword decompile)')

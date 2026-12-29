#!/usr/bin/env python3
"""Map class/subsystem names to address ranges using trace strings (they sit next to their code).
Usage: fw_classmap.py IMAGE BASE OUT"""
import sys, re, collections
b = open(sys.argv[1], 'rb').read(); base = int(sys.argv[2], 16)
rows = collections.defaultdict(list)
pat = re.compile(rb'(?<![A-Za-z0-9_:/\\])([A-Za-z_][A-Za-z0-9_]{2,})(::[~A-Za-z_][A-Za-z0-9_]*|:\s)')
for m in re.finditer(rb'[\x20-\x7e]{8,}', b):
    t = m.group()
    for k in pat.finditer(t):
        rows[k.group(1).decode()].append(base + m.start())
out = open(sys.argv[3], 'w')
out.write('class\tn_strings\tmin_addr\tmax_addr\tspan_KB\n')
for c, lst in sorted(rows.items(), key=lambda kv: min(kv[1])):
    if len(lst) < 3: continue
    lo, hi = min(lst), max(lst)
    out.write(f'{c}\t{len(lst)}\t{lo:#010x}\t{hi:#010x}\t{(hi-lo)/1024:.0f}\n')
out.close()
print('classes with >=3 strings:', sum(1 for c, l in rows.items() if len(l) >= 3), 'of', len(rows))

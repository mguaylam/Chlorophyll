#!/usr/bin/env python3
"""Decode a zword sweep-export TSV into one annotated pseudocode listing + index.
Usage: sweep_to_c.py SWEEP_TSV FUNCS_TSV NAMES_TSV OUT_PREFIX"""
import sys, base64, collections, csv

sw, ftsv, ntsv, outp = sys.argv[1:5]
mode = {}
for l in open(ftsv).read().splitlines()[1:]:
    a, m, e, r = l.split('\t'); mode[int(a, 16)] = (m, e, r)
name = {}
for l in open(ntsv).read().splitlines()[1:]:
    p = l.split('\t'); name[int(p[0], 16)] = p[2]
st = collections.Counter(); sizes = []
with open(outp + '.idx', 'w') as idx, open(outp + '.c', 'w') as out, open(sw, newline='') as sf:
    idx.write('address\tstatus\tmode\tname\tbytes\tlines\n')
    for line in sf:
        f = line.rstrip('\n').split('\t')
        if len(f) < 3: continue
        a = int(f[0], 16); status = f[1]
        try: code = base64.b64decode(f[2]).decode('utf-8', 'replace')
        except Exception: code = '/* decode error */'
        m, e, r = mode.get(a, ('?', '?', '?'))
        n = name.get(a, '')
        st[status] += 1; sizes.append(len(code))
        hdr = f'// ===== FUNC {a:#010x} {m} {status} ev={e} region={r}' + (f' name={n}' if n else '') + ' =====\n'
        out.write(hdr); out.write(code); out.write('\n')
        idx.write(f'{a:#010x}\t{status}\t{m}\t{n}\t{len(code)}\t{code.count(chr(10))}\n')
print('functions:', sum(st.values()), dict(st))
sizes.sort(); n = len(sizes)
print(f'pseudocode bytes total {sum(sizes)/1e6:.1f} MB; median {sizes[n//2]}, p90 {sizes[int(n*.9)]}, max {sizes[-1]}')

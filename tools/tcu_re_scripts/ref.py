#!/usr/bin/env python3
"""Who references strings matching a regex? Usage: ref.py OUTDIR 'regex' [max]
Prints string, referencing instructions, enclosing function (address, mode, name)."""
import sys, re, bisect, collections
d = sys.argv[1]; pat = re.compile(sys.argv[2]); mx = int(sys.argv[3]) if len(sys.argv) > 3 else 60
starts = []; modes = {}; names = {}
for l in open(f'{d}/funcs.tsv').read().splitlines()[1:]:
    a, m, e, r = l.split('\t'); starts.append(int(a, 16)); modes[int(a, 16)] = m
for l in open(f'{d}/names.tsv').read().splitlines()[1:]:
    p = l.split('\t'); names[int(p[0], 16)] = p[2]
starts.sort()
def encl(a):
    i = bisect.bisect_right(starts, a) - 1
    return (starts[i], a - starts[i]) if i >= 0 else (None, -1)
saddr = {}
for l in open(f'{d}/app_strings.txt').read().splitlines() + open(f'{d}/platform_strings.txt').read().splitlines():
    a, t = l.split('  ', 1); saddr[int(a, 16)] = t
want = {a: t for a, t in saddr.items() if pat.search(t)}
refs = collections.defaultdict(list)
for l in open(f'{d}/refs.tsv'):
    ia, k, ta = l.split('\t'); ta = int(ta, 16)
    if ta in want: refs[ta].append((int(ia, 16), k))
shown = 0
for sa in sorted(want):
    if sa not in refs and not pat.search(''):
        pass
    print(f'"{want[sa]}"  @ {sa:#010x}')
    for ia, k in sorted(refs.get(sa, []))[:6]:
        f, dist = encl(ia)
        fs = f'{f:#010x}({modes.get(f,"?")},{"+".join(sorted(set(x[1] for x in refs[sa] if encl(x[0])[0]==f)))})' if f else '?'
        print(f'      <- {k:4s} @ {ia:#010x}  in {fs} dist={dist:<5} {names.get(f, "")}')
    shown += 1
    if shown >= mx: print('...'); break

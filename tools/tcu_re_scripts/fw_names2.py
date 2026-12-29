#!/usr/bin/env python3
"""Second naming pass over the Zword pseudocode (all.c):
  (1) tiny functions that only return a pointer to an identifier-like string  -> <Ident>__name   (Rhapsody name())
  (2) source-file attribution: a function referencing a ".../file.c" string inherits it [D]; otherwise the nearest
      attributed function above/below inside the same string block gives it [I]
  (3) library functions given as NAME=ADDR pairs on the command line
Usage: fw_names2.py IMAGE BASE ALL_C FUNCS_TSV NAMES_TSV OUT_DEFINE OUT_TSV [NAME=0xADDR ...]"""
import sys, re, struct, collections, bisect
img, base, allc, ftsv, ntsv, outdef, outtsv = sys.argv[1:8]; base = int(base, 16)
libs = dict(kv.split('=') for kv in sys.argv[8:]); libs = {int(v, 16): k for k, v in libs.items()}
b = open(img, 'rb').read()
def u32(a): return struct.unpack_from('<I', b, a - base)[0] if base <= a < base + len(b) - 4 else None
def cstr(a, n=120):
    if not base <= a < base + len(b): return None
    s = b[a - base:a - base + n].split(b'\0')[0]
    return s.decode('latin1') if len(s) >= 1 and all(0x20 <= c < 0x7f for c in s) else None
mode = {}
for l in open(ftsv).read().splitlines()[1:]:
    a, m, e, r = l.split('\t'); mode[int(a, 16)] = m
old = {}
for l in open(ntsv).read().splitlines()[1:]:
    p = l.split('\t'); old[int(p[0], 16)] = p[2]
txt = open(allc, errors='replace').read()
parts = re.split(r'(?m)^// ===== FUNC (0x[0-9a-f]+) (\S+) (\S+) ev=(\S+) region=(\S+)(?: name=(\S+))? =====\n', txt)
funcs = []                               # (addr, body)
for i in range(1, len(parts), 7): funcs.append((int(parts[i], 16), parts[i + 6]))
IDENT = re.compile(r'^[A-Za-z_][A-Za-z0-9_]{2,48}$')
FILE = re.compile(r'^[\w./\\-]+\.(c|cpp|h|hpp|s|asm|inc)$')
new = {}
fileof = {}; fileev = {}
strings_used = collections.defaultdict(list)
for a, body in funcs:
    lines = [l for l in body.split('\n') if l.strip() and not l.startswith('//')]
    # (1) name(): <= 4 statements, no calls, returns a string pointer to an identifier
    if 0 < len(lines) <= 6 and 'sub_' not in body and '(' not in ''.join(l.split('(')[0] for l in lines if 'return' not in l):
        m = re.search(r'return (0xa0[0-9a-f]{6}|g_a0[0-9a-f]{6});', body)
        if m:
            tok = m.group(1); v = int(tok[2:], 16) if tok.startswith('0x') else u32(int(tok[4:], 16))
            s = cstr(v) if v else None
            if s and IDENT.match(s) and not s.startswith(('%', '_')): new[a] = s + '__name'
    # (2) source files + string usage
    toks = set(re.findall(r'\b(?:g_a0[0-9a-f]{6}|0xa0[0-9a-f]{6})\b', body))
    for tok in toks:
        v = u32(int(tok[2:], 16)) if tok.startswith('g_') else int(tok, 16)
        if v is None: continue
        s = cstr(v)
        if s is None and tok.startswith('g_'): s = cstr(int(tok[4:], 16))
        if s:
            strings_used[a].append(s)
            if FILE.match(s): fileev.setdefault(a, collections.Counter())[s] += 1
    if a in fileev: fileof[a] = fileev[a].most_common(1)[0][0]
# inference: propagate to neighbours by address (functions between two attributed functions with the same file)
attrib = sorted(fileof)
for a, body in funcs:
    if a in fileof: continue
    i = bisect.bisect_left(attrib, a)
    lo = fileof[attrib[i - 1]] if i > 0 else None; hi = fileof[attrib[i]] if i < len(attrib) else None
    if lo and lo == hi and (a - attrib[i - 1]) < 0x4000: fileof[a] = lo + ' [I]'
# (3) library names
for a, n in libs.items():
    if a in dict(funcs) or True: new[a] = n
final = {a: n for a, n in new.items() if a not in old}
with open(outdef, 'w') as fd, open(outtsv, 'w') as ft:
    ft.write('address\tmode\tname\tsource_file\tkind\n')
    for a in sorted(final):
        fd.write(f'0x{a | (1 if mode.get(a) == "thumb" else 0):x}\t{final[a]}\n')
        ft.write(f'0x{a:08x}\t{mode.get(a, "?")}\t{final[a]}\t{fileof.get(a, "")}\t{"lib" if a in libs else "name()"}\n')
    for a in sorted(old):
        ft.write(f'0x{a:08x}\t{mode.get(a, "?")}\t{old[a]}\t{fileof.get(a, "")}\ttrace\n')
    for a in sorted(fileof):                   # source-file attribution for every function that has one
        if a in final or a in old: continue
        ft.write(f'0x{a:08x}\t{mode.get(a, "?")}\t\t{fileof[a]}\tfile\n')
print(f'functions {len(funcs)}; name() +s {sum(1 for n in new.values() if n.endswith("__name"))}; lib {len(libs)}; '
      f'source file: direct {len(fileev)}, inferred {sum(1 for v in fileof.values() if v.endswith("[I]"))}')
files = collections.Counter(v.replace(" [I]", "") for v in fileof.values())
print('top source files:', ', '.join(f'{k.split("/")[-1]}={v}' for k, v in files.most_common(25)))

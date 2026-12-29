#!/usr/bin/env python3
"""Name functions from their own trace strings ("Class::method: ...").

References to a string address are collected three ways:
  (a) a 32-bit word equal to the address (literal pool / pointer table)
  (b) ARM  ADD/SUB Rd, PC, #imm8ror   (ADR, 0xE28Fxxxx / 0xE24Fxxxx, any condition)
  (c) Thumb ADR  add Rd, PC, #imm8*4  (0xA0xx)
Each reference instruction is attributed to the enclosing discovered function; a function is named after
the most common `Class::method` prefix of the strings it references within its first bytes.
Usage: fw_names.py IMAGE BASE FUNCS_TSV OUT_DEFINE OUT_TSV [MAXDIST_hex]"""
import sys, re, struct, bisect, collections

src, base, ftsv, outdef, outtsv = sys.argv[1:6]
base = int(base, 16)
MAXD = int(sys.argv[6], 16) if len(sys.argv) > 6 else 0x800
b = open(src, 'rb').read(); L = len(b)
u32 = lambda o: struct.unpack_from('<I', b, o)[0]
u16 = lambda o: struct.unpack_from('<H', b, o)[0]

starts, modes = [], {}
for line in open(ftsv).read().splitlines()[1:]:
    a, m, e, r = line.split('\t')
    starts.append(int(a, 16)); modes[int(a, 16)] = m
starts.sort()
def enclosing(addr):
    i = bisect.bisect_right(starts, addr) - 1
    return starts[i] if i >= 0 else None

strs = {base + m.start(): m.group().decode('latin1') for m in re.finditer(rb'[\x20-\x7e]{6,}', b)}
is_str = set(strs)

refs = []                       # (instruction addr, target addr)
for o in range(0, L - 4, 4):
    w = u32(o)
    if base <= w < base + L and w in is_str: refs.append((base + o, w))          # (a)
    if (w & 0x0F1F0000) == 0x020F0000:                                            # (b)
        imm8 = w & 0xFF; rot = ((w >> 8) & 0xF) * 2
        imm = ((imm8 >> rot) | (imm8 << (32 - rot))) & 0xFFFFFFFF if rot else imm8
        cmd = (w >> 21) & 0xF
        t = (o + 8 + imm) if cmd == 4 else (o + 8 - imm) if cmd == 2 else None
        if t is not None and base + t in is_str: refs.append((base + o, base + t))
for o in range(0, L - 2, 2):
    h = u16(o)
    if (h & 0xF800) == 0xA000:                                                    # (c)
        t = (o & ~2) + 4 + (h & 0xFF) * 4
        if base + t in is_str: refs.append((base + o, base + t))

RE_CM = re.compile(r'^\s*([A-Za-z_][A-Za-z0-9_]*)::(~?[A-Za-z_][A-Za-z0-9_]*)(?![A-Za-z0-9_])')
RE_C = re.compile(r'^([A-Za-z_][A-Za-z0-9_]*):\s\S')          # "Class: text" (fallback)
per = collections.defaultdict(collections.Counter)     # func -> Counter of Class__method
per2 = collections.defaultdict(collections.Counter)    # func -> Counter of Class (single colon)
per_str = collections.defaultdict(list)
for ia, ta in refs:
    f = enclosing(ia)
    if f is None: continue
    d = ia - f
    per_str[f].append((d, ta))
    if d <= MAXD:
        m = RE_CM.match(strs[ta])
        if m: per[f][f'{m.group(1)}__{m.group(2)}'] += 1
        else:
            m2 = RE_C.match(strs[ta])
            if m2 and not strs[ta].startswith('%'): per2[f][m2.group(1)] += 1
for f, c in per2.items():
    if f not in per and c: per[f][c.most_common(1)[0][0] + '__x'] += 1

named = {}
for f, c in per.items():
    n, k = c.most_common(1)[0]
    named[f] = n
cnt = collections.Counter()
final = {}
for f in sorted(named):
    n = named[f]; cnt[n] += 1
    final[f] = n if cnt[n] == 1 else f'{n}_{cnt[n]}'
with open(outdef, 'w') as fd, open(outtsv, 'w') as ft:
    ft.write('address\tmode\tname\tvotes\tfirst_string\n')
    for f in sorted(final):
        fd.write(f'0x{(f | (1 if modes.get(f) == "thumb" else 0)):x}\t{final[f]}\n')
        first = sorted(per_str[f])[0][1] if per_str[f] else 0
        ft.write(f'0x{f:08x}\t{modes.get(f, "?")}\t{final[f]}\t{sum(per[f].values())}\t{strs.get(first, "")[:90]}\n')
app = [f for f in starts if 0xA0240000 <= f < 0xA0580000]
print(f'functions: {len(starts)}; string refs: {len(refs)}; named: {len(final)} ({len(final)/len(starts):.1%}); app-layer (>=0xA0240000): {sum(f in final for f in app)}/{len(app)} named')
cls = collections.Counter(n.split("__")[0] for n in final.values())
print(f'distinct classes: {len(cls)}; top:', ', '.join(f'{c}={k}' for c, k in cls.most_common(60)))

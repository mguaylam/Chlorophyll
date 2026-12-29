#!/usr/bin/env python3
"""Map numeric coding IDs to their CODING_ID_* enum names (Nissan Leaf TCU 06.42R).

getCodingItem() is sub_a03bec0c(codingSvc, idHolder, out).  Call sites build the `out` object with a
CodingId ctor (sub_a036dc18 / sub_a03d6b84 / sub_a03ea0b4 / sub_a03d6bd4) whose source is the ID
literal (direct hex, a literal-pool word shown as `g_aXXXXXXXX`, a local, or a stack slot), and the
first trace printed after the lookup (`sub_a038b1e0` error / `sub_a03656f0` info) names the enum
constant: "Class::method: ... CODING_ID_X ...".
Usage: coding_id_names.py IMAGE BASE ALL_C OUT_TSV [CODING_TABLE_TSV]"""
import sys, re, struct, collections

img, base, allc, outp = sys.argv[1:5]; base = int(base, 16)
b = open(img, 'rb').read()
def u32(a): return struct.unpack_from('<I', b, a - base)[0]
def cstr(a, n=200):
    if not base <= a < base + len(b): return None
    s = b[a - base:a - base + n].split(b'\0')[0]
    return s.decode('latin1') if len(s) >= 4 and all(0x20 <= c < 0x7f or c in (9, 10) for c in s) else None
def lit(tok):
    """'g_aXXXXXXXX' (literal-pool slot) or '0x...' -> (slot, value)"""
    tok = tok.strip()
    m = re.match(r'^g_(a[0-9a-f]{7})$', tok)
    if m:
        try: return int(m.group(1), 16), u32(int(m.group(1), 16))
        except Exception: return int(m.group(1), 16), None
    if re.match(r'^0x[0-9a-f]+$', tok): return int(tok, 16), int(tok, 16)
    return None, None
def string_at(v):
    s = cstr(v)
    if s is None and v is not None and base <= v < base + len(b): s = cstr(u32(v))
    return s

idset = None
if len(sys.argv) > 5:
    idset = {int(l.split('\t')[1], 16) for l in open(sys.argv[5]).read().splitlines()[1:] if l.split('\t')[1]}
CTORS = ('sub_a036dc18', 'sub_a03d6b84', 'sub_a03ea0b4', 'sub_a03d6bd4')
TRACE = ('sub_a038b1e0', 'sub_a03656f0', 'sub_a03656d0', 'sub_a038b200')
def ok(v): return v is not None and (v in idset if idset is not None else 1 <= v <= 0x300)
def args_of(line, fn):
    """arguments of the first call to fn, with balanced parentheses"""
    p = line.find(fn + '(')
    if p < 0: return None
    p += len(fn) + 1; depth, cur, out = 1, '', []
    for ch in line[p:]:
        if ch == '(': depth += 1
        elif ch == ')':
            depth -= 1
            if depth == 0: break
        if ch == ',' and depth == 1: out.append(cur.strip()); cur = ''
        else: cur += ch
    out.append(cur.strip())
    return out

txt = open(allc, errors='replace').read()
parts = re.split(r'(?m)^// ===== FUNC (0x[0-9a-f]+) (\S+) (\S+) ev=(\S+) region=(\S+)(?: name=(\S+))? =====\n', txt)
sites = []
for i in range(1, len(parts), 7):
    a, st, nm, body = int(parts[i], 16), parts[i + 2], parts[i + 5] or '', parts[i + 6]
    lines = body.split('\n')
    vals = {}                       # expression -> literal value
    lookups = []                    # (line index, out expr)
    for k, l in enumerate(lines):
        m = re.match(r'\s*(?:uint32_t )?(\w+) = ([^;]+);', l)
        if m:
            _, v = lit(m.group(2))
            if v is not None: vals[m.group(1)] = v; vals['&' + m.group(1)] = v
        m = re.match(r'\s*(\w+)\.field_0 = ([^;]+);', l)
        if m:
            _, v = lit(m.group(2))
            if v is not None: vals['&' + m.group(1)] = v
        m = re.search(r'\*\(uint32_t\*\)\((arm_r13 - 0x[0-9a-f]+)\) = ([^;]+);', l)
        if m:
            _, v = lit(m.group(2))
            if v is None: v = vals.get(m.group(2))
            if v is not None: vals[m.group(1)] = v
        for c in CTORS:
            if c + '(' in l:
                ar = args_of(l, c)
                if ar and len(ar) >= 2:
                    v = vals.get(ar[1])
                    if v is None:
                        _, v = lit(ar[1])
                    if v is not None: vals[ar[0]] = v
                m = re.match(r'\s*(?:uint32_t )?(\w+) = ' + re.escape(c) + r'\(', l)
                if m and ar and vals.get(ar[0]) is not None: vals[m.group(1)] = vals[ar[0]]
        if 'sub_a03ab6b0(' in l:                       # copy-ctor: (dst, src)
            ar = args_of(l, 'sub_a03ab6b0')
            if ar and len(ar) >= 2 and vals.get(ar[1]) is not None: vals[ar[0]] = vals[ar[1]]
        if 'sub_a03bec0c(' in l:
            ar = args_of(l, 'sub_a03bec0c')
            if ar and len(ar) >= 3: lookups.append((k, ar[2]))
    for n, (k, out) in enumerate(lookups):
        idv = vals.get(out) if ok(vals.get(out)) else None
        if idv is None:                      # fallback: last literal-pool word / assigned constant before the call
            lo = lookups[n - 1][0] + 1 if n else 0
            cand = []
            for j in range(lo, k):
                l = lines[j]
                toks = re.findall(r'\bg_a[0-9a-f]{7}\b', l)
                if re.search(r'= 0x[0-9a-f]+;', l) or any(c + '(' in l for c in CTORS):
                    toks += re.findall(r'\b0x[0-9a-f]+\b', l)
                for tok in toks:
                    _, v = lit(tok)
                    if ok(v) and not (v < 0x100 and not tok.startswith('g_')): cand.append(v)
            idv = cand[-1] if cand else None
        hi = lookups[n + 1][0] if n + 1 < len(lookups) else len(lines)
        names, trace = [], ''
        for j in range(k + 1, min(hi, k + 30)):          # the FIRST trace printed after the lookup belongs to it
            if any(t + '(' in lines[j] for t in TRACE):
                for tok in re.findall(r'\b(?:g_a[0-9a-f]{7}|0xa0[0-9a-f]{6})\b', lines[j]):
                    s = string_at(lit(tok)[1])
                    if s and len(s) > len(trace): trace = s
                names = re.findall(r'CODING_ID_[A-Za-z0-9_]+', trace)
                break
        sites.append((idv, names[:1], nm, a, st, trace))

byid = collections.defaultdict(collections.Counter)
for idv, names, nm, a, st, tr in sites:
    if idv is None: continue
    for x in names: byid[idv][x] += 1
name2id = {c.most_common(1)[0][0]: iv for iv, c in byid.items() if len(c) == 1}
extra = []                                   # generic storeCodingParam(id) sites: name known, id taken from other sites
for s in sites:
    if s[0] is None and s[1] and s[1][0] in name2id: extra.append((name2id[s[1][0]], s[1][0], s[2]))
with open(outp, 'w') as f:
    f.write('id\tname\tvotes\tother_names\tfunctions\n')
    for idv in sorted(byid):
        c = byid[idv]; best, k = c.most_common(1)[0]
        fns = sorted({nm or hex(a) for iv, nms, nm, a, st, tr in sites if iv == idv and nms})
        f.write(f'0x{idv:x}\t{best}\t{k}\t{"|".join(x for x in c if x != best)}\t{"|".join(fns)[:200]}\n')
resolved = [s for s in sites if s[0] is not None]
with open(outp.replace('.tsv', '_sites.tsv'), 'w') as f:      # per-site evidence for manual review
    f.write('func\tid\tname\tfunction\ttrace\n')
    for idv, names, nm, a, st, tr in sites:
        f.write(f'0x{a:x}\t{"" if idv is None else f"0x{idv:x}"}\t{names[0] if names else ""}\t{nm}\t{tr[:150]}\n')
print(f'lookup sites {len(sites)}; id resolved {len(resolved)}; with a name {sum(1 for s in resolved if s[1])}; '
      f'distinct ids {len(set(s[0] for s in resolved))}; named ids {len(byid)}')
print('conflicting names:', [(hex(iv), dict(c)) for iv, c in byid.items() if len(c) > 1])
print('unresolved:', sorted({(nm or hex(a)) for iv, _, nm, a, _, _ in sites if iv is None}))
print('generic sites named via other sites:', len(extra), '; names without any id:', sorted({s[1][0] for s in sites if s[0] is None and s[1] and s[1][0] not in name2id}))

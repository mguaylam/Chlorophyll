#!/usr/bin/env python3
"""Resolve the numeric coding ID passed at every getCodingItem() call site from a radare2 listing.

The out object (r2) is built by a CodingId ctor (dst = sp+M, src = pointer to the id word), so the
value is tracked through the stack: literal-pool loads / immediates -> str/stm to [sp+K] -> ctor ->
S[M]. Fallback: the last literal in the window whose value is a known descriptor id.
Usage: coding_site_ids.py SITES_ASM CODING_TABLE_TSV OUT_TSV IMAGE"""
import sys, re, struct
asm, tbl, outp, img = sys.argv[1:5]
IMG = open(img, 'rb').read(); BASE = 0xA0000000
def u32(a): return struct.unpack_from('<I', IMG, a - BASE)[0]
def cstr(a, n=160):
    if not BASE <= a < BASE + len(IMG): return None
    s = IMG[a - BASE:a - BASE + n].split(b'\0')[0]
    return s.decode('latin1') if len(s) >= 6 and all(0x20 <= c < 0x7f for c in s) else None
ids = {int(l.split('\t')[1], 16) for l in open(tbl).read().splitlines()[1:] if l.split('\t')[1]}
CTORS = ('0xa036dc18', '0xa03d6b84', '0xa03ea0b4', '0xa03d6bd4')
LINE = re.compile(r'0x([0-9a-f]{8})\s+[0-9a-f]{8}\s+(\S+)\s*(.*?)(?:\s+; (.*))?$')
ALIAS = {'sb': 'r9', 'sl': 'r10', 'fp': 'r11', 'ip': 'r12'}
def rn(r): return ALIAS.get(r, r)
def num(s):
    s = s.strip().lstrip('#')
    return int(s, 0) if re.match(r'^-?(0x[0-9a-f]+|\d+)$', s) else None
sites = open(asm).read().split('=== SITE ')[1:]
rows = []
for blk in sites:
    site = int(blk.split('\n', 1)[0].strip(), 16)
    R, S, cands = {}, {}, []
    trace = ''; after = False; trace_placeholder = ''
    for ln in blk.splitlines()[1:]:
        m = LINE.search(ln)
        if not m: continue
        addr, mn, ops, cmt = int(m.group(1), 16), m.group(2), m.group(3).strip(), m.group(4) or ''
        if after and not trace:                       # first trace string loaded after the lookup
            cm = re.search(r'=(0x[0-9a-f]+|\d+)', cmt)
            if mn == 'ldr' and cm:
                s = cstr(int(cm.group(1), 0)) or cstr(u32(int(cm.group(1), 0)) if BASE <= int(cm.group(1), 0) < BASE + len(IMG) else 0)
                if s: trace = s
            elif mn == 'add' and len(o := [x.strip() for x in ops.split(',')]) == 3 and o[1] == 'pc' and num(o[2]) is not None:
                s = cstr(addr + 8 + num(o[2]))
                if s: trace = s
        if mn.endswith(('eq', 'ne', 'cs', 'hs', 'cc', 'lo', 'mi', 'pl', 'vs', 'vc', 'hi', 'ls', 'ge', 'lt', 'gt', 'le')): continue
        o = [x.strip() for x in ops.split(',')] if ops else []
        spoff = lambda r: R[r][1] if isinstance(R.get(r), tuple) and R[r][0] == 'sp' else None
        def val(r):
            v = R.get(rn(r)); return v if isinstance(v, int) else None
        if mn == 'ldr' and len(o) == 2 and o[1].startswith('[0x'):
            cm = re.search(r'=(-?(?:0x[0-9a-f]+|\d+))', cmt)
            v = int(cm.group(1), 0) if cm else None
            R[rn(o[0])] = v
            if v in ids: cands.append((addr, v, 'lit'))
        elif mn == 'ldr' and len(o) == 2 and re.match(r'^\[r4(, \d+)?\]$', o[1]):       # PART[k] base pointer
            k = num(o[1][4:-1].strip(' ,')) if ',' in o[1] else 0
            R[rn(o[0])] = ('part', k)
        elif mn == 'ldr': R[rn(o[0])] = None
        elif mn == 'mov' and len(o) == 2:
            v = num(o[1]); R[rn(o[0])] = v
            if v in ids: cands.append((addr, v, 'imm'))
        elif mn == 'mvn' and len(o) == 2:
            v = num(o[1]); v = (~v) & 0xffffffff if v is not None else None; R[rn(o[0])] = v
            if v is not None and (v & 0xffff) in ids: cands.append((addr, v & 0xffff, 'mvn'))
        elif mn in ('add', 'sub') and len(o) == 3 and o[1] == 'sp' and num(o[2]) is not None:
            k = num(o[2]); R[rn(o[0])] = ('sp', k if mn == 'add' else -k)
        elif mn in ('add', 'sub') and len(o) == 3 and spoff(o[1]) is not None and num(o[2]) is not None:
            k = num(o[2]); R[rn(o[0])] = ('sp', spoff(o[1]) + (k if mn == 'add' else -k))
        elif mn in ('add', 'sub', 'eor', 'orr', 'and', 'bic', 'lsl', 'lsr', 'asr') and len(o) >= 3 and num(o[2]) is not None and val(o[1]) is not None:
            a, b = val(o[1]), num(o[2])
            R[rn(o[0])] = {'add': a + b, 'sub': a - b, 'eor': a ^ b, 'orr': a | b, 'and': a & b, 'bic': a & ~b,
                           'lsl': a << b, 'lsr': a >> b, 'asr': a >> b}[mn] & 0xffffffff
        elif mn == 'str' and len(o) == 2 and o[1].startswith('[sp'):
            k = num(o[1][4:-1].strip(' ,')) or 0
            if isinstance(val(o[0]), int): S[k] = val(o[0]) & 0xffff
        elif mn == 'stm' and o[0] == 'sp':
            for i, r in enumerate(','.join(o[1:]).strip('{}').replace(' ', '').split(',')):
                if isinstance(val(r), int): S[4 * i] = val(r) & 0xffff
        elif mn == 'bl':
            t = o[0]
            if t in CTORS and len(o) == 0: pass
            if t in CTORS:
                d, s = spoff('r0'), spoff('r1')
                if d is not None and s is not None: S[d] = S.get(s)
                elif d is not None and val('r1') is not None: S[d] = val('r1') & 0xffff
            elif t == '0xa03bec0c':
                if addr != site: 
                    for r in ('r0', 'r1', 'r2', 'r3', 'r12'): R.pop(r, None)
                    continue
                m2 = spoff('r2')
                v = S.get(m2) if m2 is not None else None
                if v is None and m2 is None and val('r2') is not None: v = val('r2')
                how = 'stack'
                if v is None and cands: _, v, how = cands[-1]
                rows.append([site, v, how, '']); after = True
            for r in ('r0', 'r1', 'r2', 'r3', 'r12'): R.pop(r, None)
        elif mn not in ('cmp', 'tst', 'b', 'bx', 'push', 'stm', 'str', 'strb', 'strh', 'nop', 'mrs', 'msr'):
            if o: R.pop(rn(o[0]), None)
    if rows and rows[-1][0] == site: rows[-1][3] = trace
with open(outp, 'w') as f:
    f.write('site\tid\thow\ttrace\n')
    for site, v, how, tr in rows: f.write(f'0x{site:x}\t{"" if v is None else f"0x{v:x}"}\t{"" if v is None else how}\t{tr[:150]}\n')
import collections
print(f'sites {len(rows)}; resolved {sum(1 for r in rows if r[1] is not None)}; by how {dict(collections.Counter(r[2] for r in rows if r[1] is not None))}')

#!/usr/bin/env python3
"""Extract the CodingItemInfo descriptor array built by the static initializer (0xA017AD88..0xA0180598).

Linear symbolic pass over a radare2 disassembly. Every `bl 0xa0180598` is
    CodingItemInfo(this=&arr[i], &id, offset, length, valuePtr, d, e, f)
with args in r0,r1,r2,r3 and stack[0,4,8,0xC]. valuePtr is `PART[k] + off` where PART[k] is
`*(r4 + k)` and r4 = 0xB0013080 (EEP RAM partition table).
Note: radare2 prints small literal-pool values in decimal and large ones as 0x...; both are accepted.
Usage: parse_coding_init.py R2_DISASM OUT_TSV"""
import sys, re

lines = open(sys.argv[1]).read().splitlines()
ARR = 0xB03B2660
R, S = {}, {}
LIT = re.compile(r'; \[(0x[0-9a-f]+):4\]=(0x[0-9a-f]+|\d+)')
rows, errors = [], []

def ev(v):
    """symbolic -> int or None"""
    if isinstance(v, int): return v
    if isinstance(v, tuple):
        if v[0] in ('add', 'sub', 'eor', 'orr', 'and'):
            a, b = ev(v[1]), ev(v[2])
            if a is None or b is None: return None
            return {'add': a + b, 'sub': a - b, 'eor': a ^ b, 'orr': a | b, 'and': a & b}[v[0]]
        if v[0] == 'spref': return ev(S.get(v[1]))
    return None

def part(v):
    """symbolic -> (partIndex, offset) or (None, None)"""
    if isinstance(v, tuple) and v[0] == 'part': return v[1], ev(v[2])
    return None, None

def arith(mn, a, b):
    x, y = ev(a), ev(b)
    if x is not None and y is not None:
        return {'add': lambda: x + y, 'sub': lambda: x - y, 'eor': lambda: x ^ y, 'orr': lambda: x | y,
                'and': lambda: x & y, 'bic': lambda: x & ~y}[mn]() & 0xffffffff
    if isinstance(a, tuple) and a[0] == 'part' and y is not None and mn in ('add', 'sub'):
        return ('part', a[1], ('add' if mn == 'add' else 'sub', a[2], y))
    if mn == 'add' and isinstance(b, tuple) and b[0] == 'part' and x is not None:
        return ('part', b[1], ('add', x, b[2]))
    if mn == 'add' and isinstance(b, tuple) and b[0] == 'spref' and x == 0:
        return ('spref', b[1])
    return (mn, a, b)

ALIAS = {'sb': 'r9', 'sl': 'r10', 'fp': 'r11', 'ip': 'r12'}
COND = ('eq', 'ne', 'cs', 'hs', 'cc', 'lo', 'mi', 'pl', 'vs', 'vc', 'hi', 'ls', 'ge', 'lt', 'gt', 'le', 'al')
def rn(r): return ALIAS.get(r, r)
def val(op):
    if op.startswith('#'): return int(op[1:], 0)
    if re.match(r'^(0x[0-9a-f]+|\d+)$', op): return int(op, 0)
    return R.get(rn(op), rn(op))

for ln in lines:
    m = re.match(r'\s+0x([0-9a-f]+)\s+[0-9a-f]{8}\s+(\S+)\s*(.*?)\s*(;.*)?$', ln)
    if not m: continue
    addr, mn, ops, cmt = m.group(1), m.group(2), m.group(3).strip(), m.group(4) or ''
    lit = LIT.search(cmt)
    litv = int(lit.group(2), 0) if lit else None
    o = []
    for x in ops.split(','):
        x = x.strip()
        if o and ((o[-1].startswith('[') and not o[-1].endswith(']')) or (o[-1].startswith('{') and not o[-1].endswith('}'))):
            o[-1] += ', ' + x
        else:
            o.append(x)
    try:
        if mn == 'ldr' and len(o) == 2 and o[1].startswith('[0x'):
            R[rn(o[0])] = litv if litv is not None else None
        elif mn == 'ldr' and len(o) == 2 and re.match(r'\[r4(, \w+)?\]$', o[1]):
            k = o[1][4:-1].strip(' ,')
            R[rn(o[0])] = ('part', int(k, 0) if k else 0, 0)
        elif mn == 'ldr' and len(o) == 2 and o[1].startswith('[sp'):
            k = o[1][4:-1].strip(' ,'); R[rn(o[0])] = S.get(int(k, 0) if k else 0)
        elif mn == 'mov' and len(o) == 2:
            R[rn(o[0])] = val(o[1])
        elif mn == 'mvn' and len(o) == 2:
            v = val(o[1]); R[rn(o[0])] = (~v) & 0xffffffff if isinstance(v, int) else None
        elif mn.endswith(COND):               # conditional-execution lines are literal-pool data in this listing
            continue
        elif mn == 'add' and len(o) == 3 and o[1] == 'sp':
            R[rn(o[0])] = ('spref', val(o[2]))
        elif mn in ('add', 'sub') and len(o) == 2 and o[0] == 'sp':
            pass
        elif mn in ('add', 'sub', 'eor', 'orr', 'and', 'bic') and len(o) >= 3:
            a, b = val(o[1]), val(o[2])
            if len(o) == 4 and re.match(r'^(lsl|lsr|asr|ror)\s', o[3]):
                o = o[:3] + o[3].split(); x, y = ev(a), ev(b)
                if y is None: b = None
                else:
                    n = int(o[4], 0) if re.match(r'^\d+$', o[4]) else ev(val(o[4]))
                    n = n or 0
                    b = {'lsl': lambda: y << n, 'lsr': lambda: (y & 0xffffffff) >> n, 'asr': lambda: y >> n,
                         'ror': lambda: ((y >> n) | (y << (32 - n))) & 0xffffffff}[o[3]]() & 0xffffffff
            R[rn(o[0])] = arith(mn, a, b)
        elif mn == 'str' and len(o) == 2 and o[1].startswith('[sp'):
            k = o[1][4:-1].strip(' ,'); S[int(k, 0) if k else 0] = val(o[0])
        elif mn == 'stm' and o[0] == 'sp':
            for i, rr in enumerate(','.join(o[1:]).strip().strip('{}').split(',')):
                S[4 * i] = val(rr.strip())
        elif mn == 'bl' and o[0] == '0xa0180598':
            rows.append((addr, R.get('r0'), R.get('r1'), R.get('r2'), R.get('r3'), S.get(0), S.get(4), S.get(8), S.get(0xc)))
        elif mn == 'bl':
            for rr in ('r0', 'r1', 'r2', 'r3', 'r12'): R.pop(rr, None)
    except Exception as e:
        errors.append((addr, mn, ops, str(e)))

with open(sys.argv[2], 'w') as f:
    f.write('idx\tid\toffset\tlength\tpart\tpartoff\td\te\tf\tobj\tcall\n')
    for r in rows:
        obj = ev(r[1])
        idx = (obj - ARR) // 24 if obj is not None and obj >= ARR else None
        p, poff = part(r[5])
        idv = ev(r[2]); idv = idv & 0xffff if isinstance(idv, int) else None      # id is stored as u16
        cells = [idx, idv, ev(r[3]), ev(r[4]), p, poff, ev(r[6]), ev(r[7]), ev(r[8]), obj, '0x' + r[0]]
        f.write('\t'.join('' if c is None else (f'{c:#x}' if isinstance(c, int) else str(c)) for c in cells) + '\n')
print(f'{len(rows)} constructor calls, {len(errors)} parse errors')
for e in errors[:5]: print('  ', e)

#!/usr/bin/env python3
"""Symbolic walk over the IPC 'getRequestMessage' switch cases (ARM listing out/specs/ipc_read_asm.txt, table 0xa040708c).
Resolves: virtual reads (id/len/dest), coding ids (direct, literal-loaded, or built by add; stack-slotted),
masks (and/bic/orr), stores to the response header (sp+0x10d status, sp+0x10e len, sp+0x10f.. data),
trace strings, SET-number factory calls. Usage: ipc_read_trace.py   (run from _work)"""
import re, struct
import os
b = open(os.environ.get('TCU_IMAGE', 'slot1_code.bin'), 'rb').read(); base = 0xA0000000   # raw image, base 0xA0000000
def u32(a): return struct.unpack_from('<I', b, a - base)[0] if 0 <= a - base <= len(b) - 4 else 0
def cstr(a, n=90):
    if not 0xA0000000 <= a < 0xA0800000: return None
    s = b[a - base:a - base + n].split(b'\0')[0]
    return s.decode('latin1') if len(s) >= 3 and all(32 <= c < 127 for c in s) else None
LINE = re.compile(r'0x([0-9a-f]{8})\s+[0-9a-f]{8}\s+(\S+)\s*(.*?)(?:\s+; (.*))?$')
ins = []
for ln in open('out/specs/ipc_read_asm.txt', errors='replace'):
    m = LINE.search(ln)
    if m: ins.append((int(m.group(1), 16), m.group(2), m.group(3).strip(), m.group(4) or ''))
TRACE = '0xa03656f0'
ctors_direct = {'0xa03d6b84'}   # CodingId(this, id)
ctors_indirect = {'0xa036dc18', '0xa03ea0b4'} # CodingId(this, &id)
cases = [l.split('\t') for l in open('out/specs/ipc_read_cases.tsv').read().splitlines()[1:]]
starts = sorted(set(int(c[1], 16) for c in cases))
def stoff(v):
    if isinstance(v, tuple):
        if len(v) == 2 and v[0] == 'sp' and isinstance(v[1], int): return v[1]
        if isinstance(v[0], int): return v[0]
    return None
def fmt(v):
    if isinstance(v, int): return f'{v:#x}'
    if isinstance(v, tuple):
        off = stoff(v)
        return f'sp+{off:#x}' if off is not None else str(v)
    return str(v)
for c in cases:
    cid, t = int(c[0]), int(c[1], 16)
    nxt = [s for s in starts if s > t]; nxt = nxt[0] if nxt else t + 0x600
    R, M, ev = {}, {}, []
    def setr(r, v):
        if r in ('r0', 'r1', 'r2', 'r3', 'r4', 'r5', 'r6', 'r7', 'r8', 'sl', 'fp', 'ip'): R[r] = v
    for a, mn0, ops, cm in ins:
        if not (t <= a < nxt): continue
        mn = re.sub(r'(eq|ne|cs|hs|cc|lo|mi|pl|vs|vc|hi|ls|ge|lt|gt|le|al)$', '', mn0)
        cond = mn != mn0
        o = []
        if ops:
            for tok in ops.split(','):
                tok = tok.strip()
                if o and tok.startswith('[') is False and o[-1].startswith('[') and not o[-1].endswith(']'):
                    o[-1] = o[-1] + ', ' + tok
                else:
                    o.append(tok)
        def val(x):
            if re.match(r'^0x[0-9a-f]+$', x or ''): return int(x, 16)
            if re.match(r'^\d+$', x or ''): return int(x)
            if x and x.startswith('0x') and x[2] == '': return None
            return R.get(x)
        if mn == 'cmp' and len(o) == 2:
            v = val(o[1])
            if isinstance(v, int): ev.append(('cmp', f'{o[0]}=={v:#x}'))
        elif mn == 'mov' and len(o) == 2:
            v = val(o[1])
            if isinstance(v, int): setr(o[0], v)
            elif o[1] == 'sp': setr(o[0], ('sp', 0))
            elif o[1] in R: setr(o[0], R[o[1]])
            else: setr(o[0], None)
        elif mn in ('add', 'sub') and len(o) == 3:
            if o[1] == 'sp' and re.match(r'^0x', o[2]): setr(o[0], ('sp', int(o[2], 16)))
            elif o[1] in R and isinstance(R[o[1]], tuple): setr(o[0], (R[o[1]][1] + int(o[2], 16) * (1 if mn == 'add' else -1),))
            elif o[1] in R and isinstance(R[o[1]], int) and re.match(r'^0x', o[2]):
                setr(o[0], R[o[1]] + int(o[2], 16) * (1 if mn == 'add' else -1))
            else: setr(o[0], None)
        elif mn == 'ldr' and len(o) == 2:
            m2 = re.search(r'=(0x[0-9a-f]+|\d+)', cm or '')
            if o[1].startswith('[0x') and m2: setr(o[0], int(m2.group(1), 0))
            elif o[1] in ('[sp]', '[sp, 4]', '[sp, 8]'):
                off = {'[sp]': 0, '[sp, 4]': 4, '[sp, 8]': 8}[o[1]]
                setr(o[0], M.get(off))
            else: setr(o[0], None)
        elif mn == 'ldrb' and len(o) == 2:
            if o[1] == '[sp, 0x10e]': setr(o[0], 'LENBYTE'); ev.append(('ldrb', f'{o[0]}=LENBYTE'))
            else: setr(o[0], None)
        elif mn == 'str' and len(o) == 2:
            m2 = re.match(r'\[sp(?:, (0x[0-9a-f]+|\d+))?\]$', o[1])
            if m2 and isinstance(R.get(o[0]), int):
                off = int(m2.group(1), 0) if m2.group(1) else 0
                M[off] = R[o[0]]
        elif mn == 'strb' and len(o) == 2:
            m2 = re.match(r'\[sp, (0x[0-9a-f]+)\]$', o[1])
            v = R.get(o[0])
            if m2 and isinstance(v, int):
                off = int(m2.group(1), 16)
                if off in (0x10d, 0x10e, 0x10f, 0x110, 0x111, 0x112, 0x113): ev.append(('hdr', f'[{off:#x}]={v:#x}'))
            if m2: M[int(m2.group(1), 16)] = v if isinstance(v, int) else None
        elif mn in ('and', 'bic', 'orr', 'eor') and len(o) == 3:
            v = val(o[2])
            if isinstance(v, int):
                ev.append(('mask', f'{mn} {o[0]},{o[1]},{v:#x}'))
                if o[0] == o[1]: R[o[0]] = None
            else: R[o[0]] = None
        elif mn == 'bl' and o:
            tg = o[0]
            if tg == TRACE:
                s1 = R.get('r1'); s = cstr(s1) if isinstance(s1, int) else (cstr(u32(s1)) if isinstance(s1, tuple) else None)
                ev.append(('trace', (s or '?')[:58]))
            elif tg in ctors_direct:
                v = R.get('r1'); ev.append(('CodingId', fmt(v) if isinstance(v, int) else '?'))
            elif tg in ctors_indirect:
                src = R.get('r1'); off = stoff(src); v = M.get(off) if off is not None else None
                ev.append(('CodingId', fmt(v) if isinstance(v, int) else '?'))
            elif tg == '0xa03bec0c': ev.append(('call', 'getCodingItem'))
            elif tg == '0xa03ea1e0': ev.append(('call', 'itemValuePtr'))
            elif tg == '0xa0419e50': ev.append(('call', f'connSetIdFactory(set={fmt(R.get("r1"))})'))
            elif tg == '0xa0162f44': ev.append(('memcpy', f'dst={fmt(R.get("r0"))},src={fmt(R.get("r1"))},n={fmt(R.get("r2"))}'))
            elif tg == '0xa0162c14': ev.append(('memzero', f'dst={fmt(R.get("r0"))},n={fmt(R.get("r1"))}'))
            elif tg == '0xa016394c': ev.append(('memset', f'dst={fmt(R.get("r0"))},n={fmt(R.get("r1"))},v={fmt(R.get("r2"))}'))
            elif tg == '0xa041a274': ev.append(('call', 'readMSN(dst, [r4+0x160]+0x592, 0xdc)'))
            elif tg == '0xa03f7590': ev.append(('call', 'readSIM_ID(out=sp+0xec)'))
            elif tg == '0xa03458d0': ev.append(('call', 'ctor_acc(sp+0xe0)'))
            elif tg == '0xa0390ed8': ev.append(('call', 'ctor_acc(sp+0xd4)'))
            elif tg in ('0xa03c070c', '0xa03d69ec', '0xa0390ef0', '0xa0390ef4', '0xa03d6ba0', '0xa03d6bd4', '0xa03ab6b0', '0xa03e720c', '0xa03e7230', '0xa04388d8'):
                ev.append(('call', tg))
            for r in ('r0', 'r1', 'r2', 'r3'): R.pop(r, None)
        elif mn == 'blx' and o and o[0] in ('ip', 'r7'):
            vid, dlen, dst = R.get('r1'), R.get('r3'), R.get('r2')
            ev.append(('vread', f'id={fmt(vid)},len={fmt(dlen)},dst={fmt(dst)}'))
            for r in ('r0', 'r1', 'r2', 'r3'): R.pop(r, None)
    print(f'== id {cid:>2} @ {t:#x}')
    for k, v in ev[:40]:
        print(f'   {k:8} {v}')

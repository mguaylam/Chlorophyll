#!/usr/bin/env python3
"""Symbolic walk over the IPC 'setRequestMessage' switch cases (ARM listing out/ipc_set_asm.txt): per case, the
coding ids built (CodingId ctor), value lengths, coding-session calls and result trace strings.
Usage: ipc_set_trace.py"""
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
for ln in open('out/ipc_set_asm.txt', errors='replace'):
    m = LINE.search(ln)
    if m: ins.append((int(m.group(1), 16), m.group(2), m.group(3).strip(), m.group(4) or ''))
CTOR = {'0xa03ea0b4', '0xa03d6b84', '0xa036dc18'}
cases = [l.split('\t') for l in open('out/ipc_set_cases.tsv').read().splitlines()[1:]]
starts = sorted(set(int(c[2], 16) for c in cases))
for c in cases:
    cid, t = int(c[1]), int(c[2], 16)
    if cid in (3, 21, 23, 24, 25, 26): continue
    nxt = [s for s in starts if s > t]; nxt = nxt[0] if nxt else t + 0x400
    R, S, ev, cond = {}, {}, [], []
    for a, mn, ops, cm in ins:
        if not (t <= a < nxt): continue
        o = [x.strip() for x in ops.split(',')] if ops else []
        if mn == 'cmp' and len(o) == 2 and re.match(r'^0x', o[1] or ''): cond.append(f'{o[0]}=={o[1]}')
        if mn == 'mov' and len(o) == 2 and o[0] in ('r0', 'r1', 'r2', 'r3', 'r7', 'r6', 'r8', 'sl', 'fp'):
            R[o[0]] = int(o[1], 0) if re.match(r'^0x[0-9a-f]+$', o[1]) else None
        elif mn == 'ldr' and len(o) == 2 and o[1].startswith('[0x') and o[0] in R:
            m2 = re.search(r'=(0x[0-9a-f]+|\d+)', cm or ''); R[o[0]] = int(m2.group(1), 0) if m2 else None
        elif mn == 'str' and len(o) == 2 and o[0] in R and o[1].startswith('[sp'):
            S[o[1][4:-1].strip(' ,') or '0'] = R[o[0]]
        elif mn == 'add' and len(o) == 3 and o[0] == 'r1' and o[1] == 'sp' and re.match(r'^0x', o[2]): R['r1'] = ('sp', o[2])
        elif mn == 'bl' and o:
            tg = o[0]; src = R.get('r1')
            if tg in CTOR:
                v = S.get(src[1]) if isinstance(src, tuple) else src if isinstance(src, int) else None
                ev.append(('id', v))
            elif tg == '0xa04388d8': ev.append(('len', R.get('r1')))
            elif tg == '0xa03d4f28': ev.append(('startCodingSession', ''))
            elif tg == '0xa03d4d3c': ev.append(('abortSession', ''))
            elif tg == '0xa03d4dcc': ev.append(('commitSession', ''))
            elif tg in ('0xa038b1e0', '0xa03656f0', '0xa03656d0', '0xa038b200') and isinstance(src, int):
                s = cstr(src) or cstr(u32(src))
                if s and re.search(r'failed|invalid|Succeed|succeed|Not Programmed|Written|write', s): ev.append(('msg', s[:46]))
            if tg not in ('0xa0162f44', '0xa0162c14'):
                for r in ('r0', 'r1', 'r2', 'r3'): R.pop(r, None)
    txt = ' ; '.join(f'{k}={v:#x}' if isinstance(v, int) else (k if v in ('', None) else f'{k}:{v}') for k, v in ev)
    print(f'id {cid:>2} @ {t:#x}: {txt[:520]}')

#!/usr/bin/env python3
"""Function-start discovery for a mixed ARM/Thumb-1 (ARMv5T) image without symbols.

Evidence gathered per candidate start:
  bl    : target of an ARM BL / Thumb BL (same mode as caller)
  blx   : target of an ARM BLX-imm / Thumb BLX (other mode)
  ptr   : target of a 32-bit function pointer found in the image (even=ARM, odd=Thumb)
  pro   : starts with a register-saving prologue (ARM stmfd {..,lr} / str lr,[sp,#-4]! ;
          Thumb push {..,lr})
A prologue-only hit is kept when the code unit before it looks like a function end or padding.
Output: TSV (addr, mode, evidence, name) and a define-function list.
Usage: fw_funcs.py IMAGE BASE OUT_PREFIX"""
import sys, struct, collections

src, base, outp = sys.argv[1], int(sys.argv[2], 16), sys.argv[3]
b = open(src, 'rb').read(); L = len(b)
u32 = lambda o: struct.unpack_from('<I', b, o)[0]
u16 = lambda o: struct.unpack_from('<H', b, o)[0]
# file-offset ranges of code (see fw_layout / fw_landmarks)
REGIONS = [(0x50, 0x11BAE, 'bootloader'), (0x20020, 0x161CAC, 'app1'), (0x161CC0, 0x576D63, 'app2'),
           (0x67D538, 0x684600, 'program3')]
def region_of(o):
    for lo, hi, n in REGIONS:
        if lo <= o < hi: return n
    return None

ev = collections.defaultdict(lambda: collections.defaultdict(set))   # addr -> mode -> evidences
def add(addr, mode, e):
    if addr & 1: return
    ev[addr][mode].add(e)

# ---- 1. call targets -----------------------------------------------------------------------------
t_arm, t_thumb = set(), set()
for lo, hi, n in REGIONS:
    for o in range(lo & ~3, hi - 4, 4):
        w = u32(o); cond = w >> 28
        if cond == 0xE and (w & 0x0E000000) == 0x0A000000 and (w & 0x01000000):   # ARM BL -> ARM
            off = w & 0xFFFFFF; off = off - (1 << 24) if off & 0x800000 else off
            t = o + 8 + off * 4
            if region_of(t): add(t, 'arm', 'bl')
        elif cond == 0xF and (w & 0xFE000000) == 0xFA000000:                       # ARM BLX imm -> Thumb
            off = w & 0xFFFFFF; off = off - (1 << 24) if off & 0x800000 else off
            t = ((o + 8) & ~3) + off * 4 + ((w >> 24) & 1) * 2
            if region_of(t): add(t, 'thumb', 'blx')
    o = lo & ~1
    while o < hi - 3:                                                               # Thumb BL / BLX
        h1 = u16(o)
        if 0xF000 <= h1 <= 0xF7FF:
            h2 = u16(o + 2)
            if (h2 & 0xD000) == 0xD000 or (h2 & 0xD001) == 0xC000:
                S = (h1 >> 10) & 1; J1 = (h2 >> 13) & 1; J2 = (h2 >> 11) & 1
                I1 = 1 - (J1 ^ S); I2 = 1 - (J2 ^ S)
                off = (S << 24) | (I1 << 23) | (I2 << 22) | ((h1 & 0x3FF) << 12) | ((h2 & 0x7FF) << 1)
                off = off - (1 << 25) if off & (1 << 24) else off
                if (h2 & 0xD000) == 0xD000:
                    t = o + 4 + off
                    if region_of(t): add(t, 'thumb', 'bl')
                else:
                    t = ((o + 4) & ~3) + off + 4
                    if region_of(t): add(t, 'arm', 'blx')
                o += 4; continue
        o += 2

# ---- 2. function pointers -------------------------------------------------------------------------
# odd pointers are certainly Thumb function addresses; even ones may also point at string/table data,
# so those need a code-like target and a function boundary before it (checked in step 3b).
PREFILTER = True
for o in range(0, L - 4, 4):
    w = u32(o)
    if base <= w < base + L:
        t = w - base
        if w & 1:
            if region_of(t - 1): add(t - 1, 'thumb', 'ptr')
        elif region_of(t):
            add(t, 'arm', 'ptr?')

# ---- 3. prologues ---------------------------------------------------------------------------------
ARM_END = (0xE12FFF1E, 0xE1B0F00E)          # bx lr ; mov pc,lr
def arm_pro(o):
    w = u32(o)
    if (w & 0xFFFF0000) == 0xE92D0000 and (w & 0x4000): return 'stmfd'
    if w == 0xE52DE004: return 'strlr'
    if w == 0xE1A0C00D: return 'movip'
    return None
def thumb_pro(o):
    h = u16(o)
    if (h & 0xFF00) == 0xB500 and (h & 0x100): return 'push'
    return None
def arm_before_ok(o):                       # word before an ARM prologue
    if o < 4: return True
    w = u32(o - 4)
    if w in ARM_END or w in (0, 0xFFFFFFFF, 0xE1A00000, 0xE320F000): return True      # ret / pad / nop
    if (w & 0xFF000000) == 0xEA000000: return True                                    # unconditional b (tail call / over literal pool)
    if (w & 0xFFFF8000) == 0xE8BD8000: return True                                    # ldmfd sp!, {.., pc}
    if (w & 0x0F000000) == 0x0A000000 and (w & 0x01000000): return True               # bl (noreturn callee)
    if (w & 0x0E000000) in (0x04000000, 0x06000000): return True                      # ldr/str: literal-pool data before
    if w < 0x01000000: return True                                                     # small constant / andeq (pool)
    return False
def thumb_before_ok(o):                     # halfwords before a Thumb prologue
    if o < 2: return True
    h = u16(o - 2)
    if h == 0x4770 or h in (0x0000, 0x46C0, 0xBF00) or (h & 0xFF00) == 0xBD00: return True   # bx lr / pad / nop / pop pc
    if (h & 0xF800) == 0xE000 or (h & 0xF800) == 0xF000: return True     # b / bl-ish end (bl to noreturn)
    if (h & 0xF000) == 0xD000 and (h & 0x0F00) == 0x0F00 and (h & 0x00FF) in (0xE, 0xF): return True  # condition-true branch (b .N, 'bx lr' forms)
    if o >= 4 and arm_before_ok(o - 2): return True   # an ARM word boundary ends just before
    return False
for lo, hi, n in REGIONS:
    for o in range(lo & ~3, hi - 4, 4):
        if arm_pro(o): add(o, 'arm', 'pro')
    for o in range(lo & ~1, hi - 1, 2):
        if thumb_pro(o) and thumb_before_ok(o): add(o, 'thumb', 'pro')

# ---- 3b. validate even pointers -------------------------------------------------------------------
def arm_code_like(o):
    ok = 0
    for k in range(3):
        if o + 4 * k + 4 > L: return False
        w = u32(o + 4 * k)
        if w in (0, 0xFFFFFFFF) or w < 0x01000000: return False           # padding / data / andeq
        top = w >> 24
        if top >= 0xF0 and not (w & 0xFE000000) == 0xFA000000: return False  # ARMv5 has no other 0xF-space
        if (w & 0x0FFFFFF0) in (0x00000090, 0x000000A0): return False       # mul/mla with odd fields is unusual here
        ok += 1
    return ok == 3
def thumb_code_like(o):
    for k in range(2):
        if o + 2 * k + 2 > L: return False
        h = u16(o + 2 * k)
        if h in (0x0000, 0xBF00, 0x46C0) or (h & 0xFF00) == 0xBE00: return False  # nop / padding / bkpt
        if h >= 0xE800: return False                                           # BL/BLX second half / undefined
    return True
stats = collections.Counter()
for addr, modes in list(ev.items()):
    for mode in list(modes):
        if 'ptr?' in modes[mode]:
            modes[mode].discard('ptr?')
            o = addr
            good = (arm_code_like(o) and arm_before_ok(o)) if mode == 'arm' else (thumb_code_like(o) and thumb_before_ok(o))
            stats[mode + ('_ptr_ok' if good else '_ptr_drop')] += 1
            if good: modes[mode].add('ptr')
            if not modes[mode]: del modes[mode]
    if not ev[addr]: del ev[addr]
print('even-pointer validation:', dict(stats))

# ---- 4. resolve -----------------------------------------------------------------------------------
rows = []
for addr, modes in sorted(ev.items()):
    arm, th = modes.get('arm', set()), modes.get('thumb', set())
    def strength(s): return (2 if s & {'bl', 'blx'} else 0) + (2 if 'ptr' in s else 0) + (1 if 'pro' in s else 0)
    sa, st = strength(arm), strength(th)
    if sa == 0 and st == 0: continue
    if sa >= st: mode, e = 'arm', arm
    else: mode, e = 'thumb', th
    # a call-mode conflict is rare; prefer the call evidence of the mode that has bl/blx
    if (arm & {'bl', 'blx'}) and (th & {'bl', 'blx'}) and sa == st: mode, e = 'arm', arm
    rows.append((addr, mode, ''.join(sorted(e)), region_of(addr)))

calls = [r for r in rows if 'bl' in r[2] or 'blx' in r[2]]
print(f"candidates: {len(rows)}  (ARM {sum(r[1]=='arm' for r in rows)}, Thumb {sum(r[1]=='thumb' for r in rows)})")
c = collections.Counter(r[2] for r in rows)
for k, v in c.most_common(): print(f"  evidence {k:8s} {v}")
c = collections.Counter(r[3] for r in rows); print("  by region:", dict(c))
al = collections.Counter((r[0] & 3) for r in rows if r[1] == 'thumb' and ('bl' in r[2]))
print(f"  Thumb call-target alignment: {dict(al)}")
with open(outp + '.tsv', 'w') as f:
    f.write('address\tmode\tevidence\tregion\n')
    for a, m, e, r in rows: f.write(f'0x{base + a:08x}\t{m}\t{e}\t{r}\n')
# define-function list: bit 0 set for Thumb
with open(outp + '_define.txt', 'w') as f:
    for a, m, e, r in rows:
        f.write(f'0x{(base + a) | (1 if m == "thumb" else 0):x}\n')
print('wrote', outp + '.tsv', outp + '_define.txt')

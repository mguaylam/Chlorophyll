#!/usr/bin/env python3
"""Statistics to design a function-start scanner for the ARMv5T image. Read-only.
Usage: fw_stats.py IMAGE BASE"""
import sys, struct, collections
b = open(sys.argv[1], 'rb').read(); base = int(sys.argv[2], 16)
u32 = lambda o: struct.unpack_from('<I', b, o)[0]
u16 = lambda o: struct.unpack_from('<H', b, o)[0]
L = len(b)
R = [(0x50, 0x11BAE, 'bootloader'), (0x20020, 0x161CAC, 'app-seg1'), (0x161CC0, 0x576D63, 'app-seg2'), (0x67D538, 0x684600, 'program3')]
regions = R   # file offsets
def in_code(a):
    o = a - base
    return any(lo <= o < hi for lo, hi, _ in regions)
print("== ARM-mode words by top byte (aligned), code regions only ==")
c = collections.Counter()
for lo, hi, _ in regions:
    for o in range(lo & ~3, hi - 4, 4):
        c[b[o+3]] += 1
tot = sum(c.values())
for k in sorted(c, key=lambda k: -c[k])[:22]:
    print(f"  {k:#04x}: {c[k]:8d} {c[k]/tot:6.1%}")
print("\n== specific prologue candidates ==")
cnt = collections.Counter()
for lo, hi, _ in regions:
    for o in range(lo & ~3, hi - 4, 4):
        w = u32(o)
        if (w & 0xFFFF0000) == 0xE92D0000 and (w & 0x4000): cnt['ARM stmfd sp!,{..,lr}'] += 1
        elif (w & 0xFFFF0000) == 0xE92D0000: cnt['ARM stmfd sp!,{..} (no lr)'] += 1
        elif (w & 0xFFFF0000) == 0xE24DD000: cnt['ARM sub sp,sp,#imm'] += 1
        elif w == 0xE1A0C00D: cnt['ARM mov ip,sp'] += 1
        elif w == 0xE52DE004: cnt['ARM str lr,[sp,#-4]!'] += 1
        if (w & 0x0F000000) == 0x0B000000: cnt['ARM BL/B (any cond)'] += 1
        if (w & 0xFE000000) == 0xFA000000: cnt['ARM BLX imm'] += 1
        if (w & 0x0F000000) == 0x04000000 or (w & 0x0E000000) == 0x06000000: cnt['ARM LDR/STR (data)'] += 1
        if (w & 0x0E000000) == 0x0A000000: cnt['ARM B/BL cond'] += 1
        if (w & 0x0FFFFFF0) == 0x012FFF10: cnt['ARM BX'] += 1
        if (w & 0x0FFFFFF0) == 0x012FFF30: cnt['ARM BLX reg'] += 1
for k, v in cnt.most_common(): print(f"  {k:34s} {v}")
print("\n== ARM BL/BLX targets (mode from H bit) ==")
t_arm = set(); t_thumb = set()
for lo, hi, _ in regions:
    for o in range(lo & ~3, hi - 4, 4):
        w = u32(o); cond = w >> 28
        if cond == 0xE and (w & 0x0E000000) == 0x0A000000 and (w & 0x01000000):   # BL
            off = w & 0xFFFFFF; off = off - (1 << 24) if off & 0x800000 else off
            t = base + o + 8 + off * 4
            if in_code(t): t_arm.add(t)
        elif cond == 0xF and (w & 0xFE000000) == 0xFA000000:                       # BLX imm (to Thumb)
            off = w & 0xFFFFFF; off = off - (1 << 24) if off & 0x800000 else off
            t = ((base + o + 8) & ~3) + off * 4 + ((w >> 24) & 1) * 2
            if in_code(t): t_thumb.add(t | 1)
print(f"  ARM BL targets in code: {len(t_arm)};  BLX-imm targets in code: {len(t_thumb)}")
# check what the ARM BL targets begin with
pc = collections.Counter()
for t in t_arm:
    w = u32(t - base)
    pc['stmfd-lr' if (w & 0xFFFF0000) == 0xE92D0000 and (w & 0x4000) else 'sub-sp' if (w & 0xFFFF0000) == 0xE24DD000 else 'mov-ip-sp' if w == 0xE1A0C00D else 'str-lr' if w == 0xE52DE004 else 'other'] += 1
print(f"  first instruction of ARM BL targets: {dict(pc)}")
print("\n== function-pointer-like words in whole image pointing into code ==")
even = odd = 0
for o in range(0, L - 4, 4):
    w = u32(o)
    if base <= w < base + L and in_code(w & ~1):
        if w & 1: odd += 1
        else: even += 1
print(f"  even (ARM) pointers: {even}; odd (Thumb) pointers: {odd}")
print("\n== Thumb prologue halfwords (aligned 2) in code regions ==")
tc2 = collections.Counter()
for lo, hi, _ in regions:
    for o in range(lo, hi - 1, 2):
        h = u16(o)
        if (h & 0xFF00) == 0xB500 and (h & 0x100): tc2['push {..,lr}'] += 1
        elif (h & 0xFF00) == 0xB500: tc2['push {..} no lr'] += 1
        elif (h & 0xFF00) == 0xB000 and h < 0xB0C0: tc2['sub sp,#imm'] += 1
        elif h == 0x4770: tc2['bx lr'] += 1
        elif (h & 0xFF00) == 0xBD00: tc2['pop {..,pc}'] += 1
        elif (h & 0xF800) == 0xB400: tc2['push (no lr, other)'] += 1
for k, v in tc2.most_common(): print(f"  {k:22s} {v}")
print("\n== Thumb BL/BLX targets ==")
tb = set()
for lo, hi, _ in regions:
    o = lo & ~1
    while o < hi - 3:
        h1 = u16(o)
        if 0xF000 <= h1 <= 0xF7FF:
            h2 = u16(o + 2)
            S = (h1 >> 10) & 1; imm10 = h1 & 0x3FF
            if (h2 & 0xD000) == 0xD000:      # BL
                J1 = (h2 >> 13) & 1; J2 = (h2 >> 11) & 1; imm11 = h2 & 0x7FF
                I1 = 1 - (J1 ^ S); I2 = 1 - (J2 ^ S)
                off = (S << 24) | (I1 << 23) | (I2 << 22) | (imm10 << 12) | (imm11 << 1)
                off = off - (1 << 25) if off & (1 << 24) else off
                t = base + o + 4 + off
                if in_code(t): tb.add(t | 1); o += 4; continue
            elif (h2 & 0xD001) == 0xC000:    # BLX (to ARM)
                J1 = (h2 >> 13) & 1; J2 = (h2 >> 11) & 1; imm11 = h2 & 0x7FF
                I1 = 1 - (J1 ^ S); I2 = 1 - (J2 ^ S)
                off = (S << 24) | (I1 << 23) | (I2 << 22) | (imm10 << 12) | (imm11 << 1)
                off = off - (1 << 25) if off & (1 << 24) else off
                t = ((base + o + 4) & ~3) + off + 4
                if in_code(t): t_arm.add(t)
                o += 4; continue
        o += 2
print(f"  Thumb BL targets (Thumb): {len(tb)};  Thumb BLX targets (ARM): +{len(t_arm)} cumulative ARM targets")
tc = collections.Counter()
for t in tb:
    h = u16((t & ~1) - base)
    tc['push-lr' if (h & 0xFF00) == 0xB500 else 'sub-sp' if (h & 0xFF00) == 0xB000 else 'other'] += 1
print(f"  first halfword of Thumb BL targets: {dict(tc)}")

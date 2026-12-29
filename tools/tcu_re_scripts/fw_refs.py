#!/usr/bin/env python3
"""Build an address-reference index for the ARMv5T image: instr_addr, kind, target.
Kinds: lit = 32-bit word holding the address; adr = ARM ADD/SUB Rd,PC,#imm; tadr = Thumb ADR;
       bl = ARM BL; blx = ARM BLX imm; tbl = Thumb BL; tblx = Thumb BLX
Usage: fw_refs.py IMAGE BASE OUT"""
import sys, struct
b = open(sys.argv[1], 'rb').read(); base = int(sys.argv[2], 16); L = len(b)
u32 = lambda o: struct.unpack_from('<I', b, o)[0]; u16 = lambda o: struct.unpack_from('<H', b, o)[0]
out = open(sys.argv[3], 'w'); n = 0
for o in range(0, L - 4, 4):
    w = u32(o)
    if base <= w < base + L:
        out.write(f'{base + o:#010x}\tlit\t{w:#010x}\n'); n += 1
    if (w & 0x0F1F0000) == 0x020F0000:
        imm8 = w & 0xFF; rot = ((w >> 8) & 0xF) * 2
        imm = ((imm8 >> rot) | (imm8 << (32 - rot))) & 0xFFFFFFFF if rot else imm8
        cmd = (w >> 21) & 0xF
        t = (o + 8 + imm) if cmd == 4 else (o + 8 - imm) if cmd == 2 else None
        if t is not None and 0 <= t < L:
            out.write(f'{base + o:#010x}\tadr\t{base + t:#010x}\n'); n += 1
    cond = w >> 28
    if cond == 0xE and (w & 0x0E000000) == 0x0A000000 and (w & 0x01000000):
        off = w & 0xFFFFFF; off = off - (1 << 24) if off & 0x800000 else off
        out.write(f'{base + o:#010x}\tbl\t{base + o + 8 + off * 4:#010x}\n'); n += 1
    elif cond == 0xF and (w & 0xFE000000) == 0xFA000000:
        off = w & 0xFFFFFF; off = off - (1 << 24) if off & 0x800000 else off
        out.write(f'{base + o:#010x}\tblx\t{((o + 8) & ~3) + off * 4 + ((w >> 24) & 1) * 2 + base:#010x}\n'); n += 1
for o in range(0, L - 4, 2):
    h1 = u16(o)
    if 0xF000 <= h1 <= 0xF7FF:
        h2 = u16(o + 2)
        if (h2 & 0xD000) == 0xD000 or (h2 & 0xD001) == 0xC000:
            S = (h1 >> 10) & 1; J1 = (h2 >> 13) & 1; J2 = (h2 >> 11) & 1
            I1 = 1 - (J1 ^ S); I2 = 1 - (J2 ^ S)
            off = (S << 24) | (I1 << 23) | (I2 << 22) | ((h1 & 0x3FF) << 12) | ((h2 & 0x7FF) << 1)
            off = off - (1 << 25) if off & (1 << 24) else off
            if (h2 & 0xD000) == 0xD000:
                out.write(f'{base + o:#010x}\ttbl\t{base + o + 4 + off:#010x}\n'); n += 1
            else:
                out.write(f'{base + o:#010x}\ttblx\t{((o + 4) & ~3) + off + 4 + base:#010x}\n'); n += 1
    elif (h1 & 0xF800) == 0xA000:
        t = (o & ~2) + 4 + (h1 & 0xFF) * 4
        if t < L: out.write(f'{base + o:#010x}\ttadr\t{base + t:#010x}\n'); n += 1
out.close(); print(n, 'refs')

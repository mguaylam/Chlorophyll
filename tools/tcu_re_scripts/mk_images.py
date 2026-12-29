#!/usr/bin/env python3
"""Derive Zword-ready images from the raw dump. Usage: mk_images.py DUMP_DIR OUT_DIR"""
import sys, os
src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
full = open(f'{src}/fulldump_0xA1000000-0xA2010000.bin', 'rb').read()
imgs = {
  # name                 (start,    end)       base          note
  'slot1_code.bin':   (0x0,       0x684600,  0xA0000000, 'boot block+USB bootloader+application(2 segs)+program3, upper-bank slot 1 mapped at its link addresses'),
  'application.bin':  (0x20000,   0x576D63,  0xA0020000, 'application seg1+seg2 (== repo application.bin)'),
  'bootloader.bin':   (0x30,      0x11BAE,   0xA0000030, 'DWD USB bootloader incl. CJKT header'),
  'program3.bin':     (0x67D518,  0x684600,  0xA0690000, 'program3 incl. CJKT header'),
  'gap_pre_p3.bin':   (0x576D63,  0x67D518,  0xA0576D63, 'region between application end and program3'),
  'eep_slot1.bin':    (0x6F0000,  0x760000,  0xA0700000, 'EEP coding/config zone, slot 1'),
  'data_slot1.bin':   (0x760000,  0x7ED518,  0xA0760000, 'trailing data zone, slot 1'),
  'slot2_code.bin':   (0x7ED518,  0xFE4AF0,  0x00000000, 'slot 2 (same 06.42R build, different layout) at base 0 for raw inspection only'),
}
for n, (a, b_, base, note) in imgs.items():
    open(f'{out}/{n}', 'wb').write(full[a:b_])
    print(f'{n:18s} dump[{a:#x}:{b_:#x}] size={b_-a:#x} base={base:#010x}  {note}')

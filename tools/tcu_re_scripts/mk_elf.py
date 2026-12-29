#!/usr/bin/env python3
"""Wrap a raw ARM image in a minimal ELF32 LE (EM_ARM) so RE tools get a file format.

Layout: [ELF ehdr 52][1 phdr 32][zero pad to 0x1000][image at 0x1000][pad][.shstrtab][3 shdrs]
The image keeps its own byte layout; vaddr(image[0]) == BASE, so file offset = vaddr - BASE + 0x1000.
Usage: mk_elf.py IN OUT BASE ENTRY"""
import sys, struct

src, dst = sys.argv[1], sys.argv[2]
base, entry = int(sys.argv[3], 16), int(sys.argv[4], 16)
img = open(src, 'rb').read()
HDR = 0x1000

e_ident = b'\x7fELF' + bytes([1, 1, 1, 0]) + b'\x00' * 8          # ELFCLASS32, ELFDATA2LSB, EV_NONE
shstr = b'\x00.text\x00.shstrtab\x00'
pad = (-len(img)) % 16
shstr_off = HDR + len(img) + pad
shoff = shstr_off + len(shstr)
ehdr = struct.pack('<HHIIIIIHHHHHH',
                   2, 40, 1,            # e_type=ET_EXEC, e_machine=EM_ARM, e_version
                   entry, 0x34, shoff,  # e_entry, e_phoff, e_shoff
                   0x05000200,          # e_flags: EABI5, soft-float
                   52, 32, 1,           # e_ehsize, e_phentsize, e_phnum
                   40, 3, 2)            # e_shentsize, e_shnum, e_shstrndx
phdr = struct.pack('<IIIIIIII', 1, HDR, base, base, len(img), len(img), 7, 0x1000)  # PT_LOAD, RWX
head = e_ident + ehdr + phdr
assert len(head) == 84, len(head)

data = head + b'\x00' * (HDR - len(head)) + img + b'\x00' * pad

def sh(name, typ, flags, addr, off, size):
    return struct.pack('<10I', name, typ, flags, addr, off, size, 0, 0, 4, 0)

data += shstr
data += sh(0, 0, 0, 0, 0, 0)                         # SHT_NULL
data += sh(1, 1, 0x6, base, HDR, len(img))           # .text  PROGBITS ALLOC|EXECINSTR
data += sh(7, 3, 0, 0, shstr_off, len(shstr))        # .shstrtab STRTAB
assert len(data) == shoff + 3 * 40
open(dst, 'wb').write(data)
print(f'{dst.split("/")[-1]:18s} image {len(img):#x} @file {HDR:#x} vaddr {base:#010x} entry {entry:#010x} elf {len(data):#x}')

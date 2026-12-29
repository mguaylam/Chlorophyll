#!/usr/bin/env python3
"""Rebuild the initialised RAM of the application from the start-up region table.

The start-up code walks a table of {source, destination, length, function} records.
Most functions copy or clear; 0xA0021784 expands a small run-length/back-reference
format. The table strings and constants that live in RAM (0xB0000000...) are only
visible after this expansion.

Usage: fw_ram_image.py APP_IMAGE OUT_DIR   (APP_IMAGE = raw image based at 0xA0000000)
OUT_DIR must be outside the repository: the output is firmware data."""
import os, struct, sys

BASE = 0xA0000000
TABLE, END = 0xA056B238, 0xA056B2C8       # SW 06.42R
COPY, EXPAND, ZERO = 0xA01700C4, 0xA0021784, 0xA01700EC


def expand(img, src, length):
    """Return (data, address after the last byte read)."""
    pos, out = src - BASE, bytearray()

    def byte():
        nonlocal pos
        pos += 1
        return img[pos - 1]

    while len(out) < length:
        token = byte()
        literals = (token & 7) or byte()          # stored as count + 1
        run = (token >> 4) or byte()
        out += img[pos:pos + literals - 1]
        pos += literals - 1
        if token & 8:                             # copy run + 2 bytes from the output
            back = byte()
            for _ in range(run + 2):
                out.append(out[-back])
        else:                                     # run of zeros
            out += bytes(run)
    if len(out) != length:
        raise ValueError(f"expanded to {len(out):#x}, expected {length:#x}")
    return bytes(out), pos + BASE


def main():
    img = open(sys.argv[1], 'rb').read()
    os.makedirs(sys.argv[2], exist_ok=True)
    for addr in range(TABLE, END, 16):
        src, dst, length, func = struct.unpack_from('<4I', img, addr - BASE)
        kind = {COPY: 'copy', EXPAND: 'expand', ZERO: 'zero'}.get(func, '?')
        print(f"{addr:#x}  {src:#x} -> {dst:#010x}  {length:#x}  {kind}")
        if kind == 'copy':
            data = img[src - BASE:src - BASE + length]
        elif kind == 'expand':
            data, stop = expand(img, src, length)
            print(f"            source ends at {stop:#x}")
        else:
            continue
        with open(os.path.join(sys.argv[2], f"ram_{dst:08x}.bin"), 'wb') as f:
            f.write(data)


if __name__ == '__main__':
    main()

#!/usr/bin/env python3
"""Addressed ASCII strings of an image. Usage: fw_strings.py IMAGE BASE MIN MAX(addresses, hex) OUT"""
import sys, re
b = open(sys.argv[1], 'rb').read(); base = int(sys.argv[2], 16); lo = int(sys.argv[3], 16) - base; hi = int(sys.argv[4], 16) - base
n = 0
with open(sys.argv[5], 'w') as f:
    for m in re.finditer(rb'[\x20-\x7e]{5,}', b[lo:hi]):
        f.write(f'{base + lo + m.start():#010x}  {m.group().decode("latin1")}\n'); n += 1
print(n, 'strings')

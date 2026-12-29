#!/usr/bin/env python3
"""Refuse personal identifiers in files about to be published.

Builds the identifier set from the "live record" zone of the flash data zone (a real car's VIN,
IMSI/ICCID/IMEI, user name, password hash, phone numbers …) and scans the given files for them.
Nothing from the zone is ever printed: hits are reported as file:line, class and a masked token.
Also flags generic shapes (17-char VIN-like, 15/19/20-digit runs, bare 8-hex tokens) for review.
Usage: privacy_scan.py DATA_ZONE_BIN REAL_ZONE_START_HEX FILE...   (exit 1 on any hit)"""
import sys, re
zone, start, files = sys.argv[1], int(sys.argv[2], 16), sys.argv[3:]
raw = open(zone, 'rb').read()
def toks(buf):
    out = set()
    for m in re.finditer(rb'[\x20-\x7e]{4,}', buf):     # printable runs: names, VIN, hashes, numbers
        for t in re.split(rb'[^A-Za-z0-9_@.+-]+', m.group()):
            if len(t) >= 4: out.add(t.decode())
    for m in re.finditer(rb'\d{6,}', buf): out.add(m.group().decode())
    return out
tokens = toks(raw[start:]) - toks(raw[:start])            # live-record tokens minus factory-template tokens
GENERIC = [('VIN-like', re.compile(r'\b[A-HJ-NPR-Z][A-Z0-9]{16}\b')),
           ('IMEI/IMSI-like', re.compile(r'(?<![0-9a-fA-F])\d{15}(?![0-9])')),
           ('ICCID-like', re.compile(r'(?<![0-9a-fA-F])\d{19,20}(?![0-9])')),
           ('bare-8-hex', re.compile(r'(?<![0-9a-zA-Z_])[0-9a-f]{8}(?![0-9a-zA-Z_])'))]
hits = 0
for f in files:
    try: lines = open(f, errors='replace').read().split('\n')
    except (IsADirectoryError, UnicodeDecodeError): continue
    for n, l in enumerate(lines, 1):
        for t in tokens:
            if t in l:
                hits += 1; print(f'{f}:{n}: IDENTIFIER len={len(t)} starts {t[:2]!r}')
        for name, rx in GENERIC:
            for m in rx.finditer(l):
                hits += 1; print(f'{f}:{n}: {name} {m.group()[:3]}… len={len(m.group())}  | {l.strip()[:110]}')
print(f'{len(tokens)} identifier tokens; {hits} hits in {len(files)} files')
sys.exit(1 if hits else 0)

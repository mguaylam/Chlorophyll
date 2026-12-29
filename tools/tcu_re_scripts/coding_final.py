#!/usr/bin/env python3
"""Final coding-ID table: descriptor (offset/length/part) + enum-name evidence from every getCodingItem site.
Confidence: A = name printed at a site whose id was tracked through the stack (or confirmed by >=2 sites),
            B = name printed at one literal/immediate-resolved site, C = description only, '' = unknown.
Inputs (cwd = _work): out/coding_table.tsv, out/coding_site_ids.tsv, out/coding_id_names_sites.tsv
Usage: coding_final.py OUT_TSV"""
import sys, re, collections
sites = []                                  # (id, name, how, trace)
for l in open('out/coding_site_ids.tsv').read().splitlines()[1:]:
    s, i, how, tr = l.split('\t')
    if i: sites.append((int(i, 16), (re.findall(r'CODING_ID_[A-Za-z0-9_]+', tr) or [''])[0], how, tr))
for l in open('out/coding_id_names_sites.tsv').read().splitlines()[1:]:
    f, i, n, nm, tr = l.split('\t')
    if i: sites.append((int(i, 16), n, 'pseudo', tr))
names = collections.defaultdict(collections.Counter); desc = collections.defaultdict(collections.Counter); conf = {}
for i, n, how, tr in sites:
    if tr: desc[i][tr] += 1
    if not n: continue
    names[i][n] += 1
    c = 'A' if how == 'stack' else 'B'
    if c == 'A' or i not in conf: conf[i] = c
for i, c in names.items():
    if sum(c.values()) >= 2 and conf[i] == 'B': conf[i] = 'A'
rows = [l.split('\t') for l in open('out/coding_table.tsv').read().splitlines()[1:]]
rows += [['0xa', '0x10e', '', '', '', '', '', '', '', '', '0x0'], ['0x13', '0x117', '', '', '', '', '', '', '', '', '0x0']]
special = {0x10e: 'IMEI (dynamic, Imei service)', 0x117: 'IMSI (dynamic, simMgmt)'}
# manual overrides from the named getter/setter functions ([D]): EV/server connection parameters + two mis-resolved names
OVERRIDE = {0x11: ('SVT_SESSION_ID', 'A'), 0x61: ('APN', 'A'), 0x62: ('GPRS_USER_ID', 'A'), 0x63: ('GPRS_PASSWORD', 'A'),
            0x64: ('SERVER_HOST_NAME', 'A'), 0x65: ('SERVER_PORT', 'A'), 0x19a: ('GPRS_DNS1', 'A'), 0x19b: ('GPRS_DNS2', 'A'),
            0x1f7: ('POWER_MODE', 'A'), 0x225: ('', ''),
            # from the IPC diag write path (ipc_set_trace / switch_cases, [D]): coding id literal right before each setValue
            0x1f5: ('ECHO_CANCEL', 'A'), 0x1f6: ('NOISE_CANCEL', 'A'), 0x1f8: ('NAD_POWER_ACT', 'A'), 0x1f9: ('AUDIO_MODE', 'I'),
            0x1fa: ('UNIT_MODE', 'A'), 0x1fb: ('TEL_NUMBER', 'A'), 0x1fc: ('CALL_SWITCH', 'A'), 0x200: ('ECALL_NUMBER', 'A'),
            0x201: ('BCALL_NUMBER', 'A'), 0x20c: ('CONNECTION_NO13_PARAM', 'B'), 0x20e: ('CONNECTION_NO14_PARAM', 'B'), 0x210: ('CONNECTION_NO15_PARAM', 'B'),
            0x202: ('SMS_NUMBER', 'A'), 0x20d: ('SMS_SENDING_TIMEOUT', 'A'), 0x211: ('MAX_SMS_RETRIES', 'A'), 0x212: ('ACP_REPLY_TIMEOUT', 'B'),
            0x213: ('VAS_CHKTMR_THRESHOLD', 'A'), 0x1f3: ('AUDIO_TYPE', 'A'), 0x1f2: ('BTHF_TYPE', 'A'), 0x1f4: ('SW_TYPE', 'A'), 0x189: ('GEOFENCE_RADIUS', 'B'),
            0x18a: ('GEOFENCE_INTERVAL_FACTOR', 'B'), 0x124: ('GEOFENCE_RADIUS_PARAM', 'B'), 0x125: ('GEOFENCE_INTERVAL_FACTOR_PARAM', 'B')}
consumers = collections.defaultdict(set)
for l in open('out/coding_id_names_sites.tsv').read().splitlines()[1:]:
    f, i, n, nm, tr = l.split('\t')
    if i and nm: consumers[int(i, 16)].add(nm)
with open(sys.argv[1], 'w') as o:
    o.write('idx\tid\tname\tconf\toffset\tlength\tpart\tpartoff\td\te\tf\tcall\tconsumers\tevidence\n')
    for r in sorted(rows, key=lambda r: int(r[0], 16)):
        i = int(r[1], 16); c = names.get(i)
        nm = c.most_common(1)[0][0] if c else special.get(i, '')
        cf = conf.get(i, '') if c else ('A' if i in special else '')
        if i in OVERRIDE: nm, cf = OVERRIDE[i]; c = c or {nm: 1}
        ev = ' ¦ '.join(k for k, _ in (desc.get(i) or collections.Counter()).most_common(3))[:200]
        o.write('\t'.join([r[0], r[1], nm, cf] + r[2:10] + ['|'.join(sorted(consumers.get(i, [])))[:80], ev]) + '\n')
cnt = collections.Counter()
for r in rows: cnt['named' if names.get(int(r[1], 16)) else 'special' if int(r[1], 16) in special else 'desc' if desc.get(int(r[1], 16)) else 'unknown'] += 1
print(f'rows {len(rows)}: {dict(cnt)}; conf A {sum(1 for i in names if conf[i] == "A")} B {sum(1 for i in names if conf[i] == "B")}')

#!/usr/bin/env python3
"""List the functions belonging to each application module (targeted-reading pass, NOTES §15/§16).

A function is in a module when its entry lies in one of the module's address ranges (module map,
NOTES §3) or when its name / first trace string starts with one of the module's class prefixes.
Output: out/specs/scope_<module>.tsv (address, mode, status, lines, name, source_file, strings).
Usage: module_scope.py PKG_INDEX_TSV OUT_DIR"""
import sys, re, csv, collections
rows = list(csv.DictReader(open(sys.argv[1]), delimiter='\t'))
A = int
R = lambda *p: [(A(a, 16), A(b, 16)) for a, b in p]
MODULES = {
    'navi_usb': (R(('0xa033b600', '0xa033b800'), ('0xa038ea00', '0xa038f400'), ('0xa02f3a00', '0xa02f6000'),
                  ('0xa02f8c00', '0xa02f9400'), ('0xa0309700', '0xa030a200'), ('0xa037fa00', '0xa0380000'),
                  ('0xa039f300', '0xa039f400'), ('0xa0245400', '0xa0245600')),
                 r'(?i)xnad|^(AudioManagement|EvAcpHandler|XSIO|SIO__x|atc.*xnad)'),
    'acp_session': (R(('0xa0258400', '0xa025e4ec'), ('0xa029472c', '0xa0299f60'), ('0xa02a521c', '0xa02ae994'),
                      ('0xa02b3760', '0xa02bc998'), ('0xa02d0f5c', '0xa02d1900'), ('0xa02d2100', '0xa02d2260'),
                      ('0xa02e30cc', '0xa02e3800'), ('0xa03a9f00', '0xa03aa200')),
                    r'^(Acp(?!Sms|Warning|Fota)|ConnSrv|NovSocket|NovMsgBuffer|BufferData|NetworkAccessSrv|Nwa|SessionID)'),
    'ev_apps': (R(('0xa026da08', '0xa0274078'), ('0xa02c9694', '0xa02d0c9c'), ('0xa03e74a0', '0xa03e7500'),
                  ('0xa03f7ad8', '0xa03f8c00'), ('0xa02cc200', '0xa02cc300'), ('0xa02f5000', '0xa02f5100')),
                r'^(Ev|EVCAN)'),
    'power_wake': (R(('0xa025e4ec', '0xa02608f0'), ('0xa0281fe4', '0xa0284364'), ('0xa02e6a00', '0xa02e8a00'),
                     ('0xa028e800', '0xa028f000'), ('0xa02c2e00', '0xa02c3400'), ('0xa03f7900', '0xa03f7a00')),
                   r'^(PwrMgmt|PowerManagementSrv|IPC_PowerCallback|pppMainWakeup)'),
    'sms': (R(('0xa027c30c', '0xa027ccb8'), ('0xa0284364', '0xa0285360'), ('0xa02d0c9c', '0xa02d24cc'),
               ('0xa02e7f00', '0xa02e8700')),
             r'^(SmsSrv|BspSms|AcpSmsClient|AcpSms|ReadAcpSms|PrioActivationSrv)'),
}
STRING_PREFIX = re.compile(r'^(?:[A-Za-z0-9_]+)(?=::|:)')
out_dir = sys.argv[2]
for mod, (ranges, pat) in MODULES.items():
    rx = re.compile(pat); sel = []
    for r in rows:
        if r['junk'] == '1': continue
        a = int(r['address'], 16); first = r['strings'].split(' | ')[0]
        m = STRING_PREFIX.match(first)
        if any(lo <= a < hi for lo, hi in ranges) or rx.search(r['name']) or (m and rx.search(m.group(0))) \
                or rx.search(first):
            sel.append(r)
    sel.sort(key=lambda r: int(r['address'], 16))
    with open(f'{out_dir}/scope_{mod}.tsv', 'w') as f:
        w = csv.writer(f, delimiter='\t', lineterminator='\n')
        w.writerow(['address', 'mode', 'status', 'lines', 'name', 'source_file', 'strings'])
        for r in sel: w.writerow([r['address'], r['mode'], r['status'], r['lines'], r['name'], r['source_file'], r['strings']])
    comp = sum(1 for r in sel if r['status'] == 'complete'); nm = sum(1 for r in sel if r['name'])
    print(f'{mod:12s} funcs {len(sel):4d} complete {comp:4d} named {nm:3d} lines {sum(int(r["lines"]) for r in sel):6d}')

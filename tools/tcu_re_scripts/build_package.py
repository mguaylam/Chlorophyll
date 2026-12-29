#!/usr/bin/env python3
"""Build the navigable decompilation package for the Leaf TCU firmware (local analysis aid).

Reads the Zword sweep listing (all.c), the discovered function starts (funcs.tsv), trace-string names
(names.tsv), reference table (refs.tsv), source-file attribution (names2.tsv) and the flash image, and writes
    out/pkg/index.tsv     one row per function (address, mode, status, name, class, source file, strings, call counts)
    out/pkg/index.html    self-contained searchable index (data embedded); shows a function in an iframe
    out/pkg/fn/<a0>/<xx>/<xxxx>.html   annotated pseudocode, one file per function
Pseudocode annotations: sub_XXXXXXXX -> known name; g_aXXXXXXXX / 0xa0XXXXXX literal that is a string -> /* "..." */
Usage: build_package.py IMAGE BASE ALL_C FUNCS_TSV NAMES_TSV REFS_TSV NAMES2_TSV ALL_IDX OUT_DIR"""
import sys, re, struct, collections, bisect, html, json, os

img, base, allc, ftsv, ntsv, rtsv, n2tsv, idx, outdir = sys.argv[1:10]; base = int(base, 16)
b = open(img, 'rb').read()
def u32(a): return struct.unpack_from('<I', b, a - base)[0] if base <= a < base + len(b) - 4 else None
def cstr(a, n=140):
    if a is None or not base <= a < base + len(b): return None
    s = b[a - base:a - base + n].split(b'\0')[0]
    return s.decode('latin1') if len(s) >= 4 and all(0x20 <= c < 0x7f or c in (9, 10) for c in s) else None

# ---- curated names [D] (decompiled and identified during this analysis) -------------------------------
CURATED = {
    0xa0162f44: 'memcpy', 0xa0162efc: 'strlen', 0xa0163118: 'malloc', 0xa0210ddc: 'operator_new',
    0xa03bec0c: 'CodingSrv__getCodingItem', 0xa04389b8: 'CodingSrv__mapFind', 0xa0438970: 'CodingId__getId',
    0xa04335a8: 'CodingSrv__getIMEI', 0xa043344c: 'CodingSrv__getIMSI',
    0xa0180598: 'CodingItemInfo__ctor', 0xa01805d4: 'CodingItemInfo__ctorEmpty', 0xa02745a4: 'initCodingItemInfoMap',
    0xa036dc18: 'CodingId__ctorCopy', 0xa03d6b84: 'CodingId__ctor', 0xa03ea0b4: 'CodingId__ctorCopy2',
    0xa038e90c: 'ipc_send', 0xa03e74a0: 'EvcSrv__onS12Message', 0xa03e73b4: 'IpcSrvImmobilizer__onS12Message',
    0xa03f795c: 'IpcSrv__onS12StateReport', 0xa040ce40: 'IpcSrv__sendEvcanCmd',
    0xa03656f0: 'trace_info', 0xa038b1e0: 'trace_error', 0xa03656d0: 'trace_warn', 0xa038b200: 'trace_error2',
    0xa068143e: 'lzma_range_decoder', 0xa02d2128: 'AcpMsg__fillHeader', 0xa02d1900: 'AcpMsg__fillEvcan', 0xa02d1394: 'AcpMsg__fill_authentication',
    0xa02d10bc: 'AcpMsg__fillNaviPosition', 0xa02d0f5c: 'AcpMsg__fillTimeStamp', 0xa02d15ec: 'AcpMsg__fillMileageInfo', 0xa02d1794: 'AcpMsg__fillApplicationInfo',
    0xa02d1de0: 'AcpMsg__calcMsgLength', 0xa02fafac: 'AcpMsg__getMsgType', 0xa02fafc4: 'AcpMsg__getVehicleBase', 0xa02fafbc: 'AcpMsg__getVehicleModel', 0xa02faf60: 'AcpMsg__getVehicleFlag',
    0xa033cdb0: 'ConnSrv__sendNextQueuedMsg', 0xa03678a8: 'NovSocket__write',
    0xa027c630: 'AcpSmsClient__sendAuthMsg', 0xa02ece70: 'ConnSrv__isAuthOK', 0xa02d1394: 'AcpMsg__fill_authentication',
    0xa02f502c: 'EvAcApp__sendCanActive', 0xa02cc214: 'EvAcApp__sendCanInactive',
}
REGION = [(0xa0000000, 0xa0002000, 'bootloader'), (0xa0002000, 0xa0020000, 'rom_stub'), (0xa0020000, 0xa0162000, 'app1_lib'),
          (0xa0162000, 0xa0248000, 'platform'), (0xa0248000, 0xa02ae0000 if False else 0xa02ae000, 'application'),
          (0xa02ae000, 0xa02d0000, 'net_acp'), (0xa02d0000, 0xa03d0000, 'services'), (0xa03d0000, 0xa043f000, 'ipc_baseband'),
          (0xa043f000, 0xa0576d63, 'diag_platform'), (0xa0576d63, 0xa067d538, 'none'), (0xa067d538, 0xa0684600, 'program3')]
def region(a):
    for lo, hi, r in REGION:
        if lo <= a < hi: return r
    return 'none'

codelines = {}
for l in open(idx).read().splitlines()[1:]:
    p = l.split('\t'); codelines[int(p[0], 16)] = int(p[5])
mode = {}; evidence = {}
for l in open(ftsv).read().splitlines()[1:]:
    a, m, e, r = l.split('\t'); mode[int(a, 16)] = m; evidence[int(a, 16)] = e
name = {}; cls = {}
for l in open(ntsv).read().splitlines()[1:]:
    p = l.split('\t'); name[int(p[0], 16)] = p[2]; cls[int(p[0], 16)] = (p[2].split('__')[0], 'trace')
srcfile = {}; srcev = {}
for l in open(n2tsv).read().splitlines()[1:]:
    p = l.split('\t'); a = int(p[0], 16)
    if len(p) > 4 and p[3]:
        srcfile[a] = p[3].replace(' [I]', ''); srcev[a] = 'I' if p[3].endswith('[I]') else 'D'

txt = open(allc, errors='replace').read()
parts = re.split(r'(?m)^// ===== FUNC (0x[0-9a-f]+) (\S+) (\S+) ev=(\S+) region=(\S+)(?: name=(\S+))? =====\n', txt)
funcs = []                                   # (addr, status, body)
for i in range(1, len(parts), 7): funcs.append((int(parts[i], 16), parts[i + 2], parts[i + 6]))
starts = sorted(a for a, _, _ in funcs)
def encl(a):
    i = bisect.bisect_right(starts, a) - 1
    return starts[i] if i >= 0 else None

# ---- call graph from BL/BLX references ----------------------------------------------------------------
callers = collections.defaultdict(set); callees = collections.defaultdict(set)
for l in open(rtsv):
    a, k, t = l.split('\t')
    if k in ('bl', 'blx'):
        f, t = encl(int(a, 16)), int(t, 16)
        if f is not None and f != t: callers[t].add(f); callees[f].add(t)

# ---- class inference by address neighbourhood [I] ----------------------------------------------------
named_sorted = sorted(cls)
def infer_class(a):
    i = bisect.bisect_left(named_sorted, a)
    lo = named_sorted[i - 1] if i > 0 else None; hi = named_sorted[i] if i < len(named_sorted) else None
    if lo is not None and hi is not None and cls[lo][0] == cls[hi][0] and a - lo < 0x6000 and hi - a < 0x6000:
        return cls[lo][0] + '?', 'I'
    if lo is not None and hi is None and a - lo < 0x2000: return cls[lo][0] + '?', 'I'
    if hi is not None and lo is None and hi - a < 0x2000: return cls[hi][0] + '?', 'I'
    if lo is not None and hi is not None and hi - lo < 0x400 and a - lo <= (hi - lo) // 2: return cls[lo][0] + '?', 'I'
    if lo is not None and hi is not None and hi - lo < 0x400: return cls[hi][0] + '?', 'I'
    return '', ''

# ---- source-file inference [I]: between two functions attributed to the same file -------------------------
sf_sorted = sorted(srcfile)
def infer_src(a):
    i = bisect.bisect_left(sf_sorted, a)
    lo = sf_sorted[i - 1] if i > 0 else None; hi = sf_sorted[i] if i < len(sf_sorted) else None
    if lo is not None and hi is not None and srcfile[lo] == srcfile[hi] and a - lo < 0x8000: return srcfile[lo], 'I'
    return '', ''

# ---- pseudocode annotation -----------------------------------------------------------------------------
TOK = re.compile(r'\b(sub_a0[0-9a-f]{6}|g_a0[0-9a-f]{6}|0xa0[0-9a-f]{6})\b')
def annotate(body):
    out = []
    for line in body.split('\n'):
        cm = []
        for m in TOK.finditer(line):
            tok = m.group(1)
            if tok.startswith('sub_'):
                a = int(tok[4:], 16)
                if a in CURATED: line = line.replace(tok, CURATED[a] + '/*0x%x*/' % a, 1); continue
                nm = name.get(a)
                if nm and nm != tok: line = line.replace(tok, nm + '/*0x%x*/' % a, 1); continue
            else:
                slot = int(tok[2:], 16) if tok.startswith('g_') else int(tok, 16)
                v = u32(slot) if tok.startswith('g_') else slot
                s = cstr(v)
                if s and not s.startswith('../../'): cm.append(s.replace('\n', '\\n').replace('\t', '\\t')[:90])
                elif s: cm.append(s.split('/')[-1])
        out.append(line + ('   /* "' + '" | "'.join(dict.fromkeys(cm)) + '" */' if cm else ''))
    return '\n'.join(out)

os.makedirs(outdir, exist_ok=True); os.makedirs(outdir + '/fn', exist_ok=True)
rows = []; strings_of = {}
STR_TOK = re.compile(r'\b(?:g_a0[0-9a-f]{6}|0xa0[0-9a-f]{6})\b')
for a, st, body in funcs:
    ss = []
    for tok in set(STR_TOK.findall(body)):
        v = u32(int(tok[2:], 16)) if tok.startswith('g_') else int(tok, 16)
        s = cstr(v)
        if s and not re.match(r'^[\w./\\-]+\.(c|cpp|h|hpp|s|asm|inc)$', s) and not s.startswith('%') and len(s) >= 5: ss.append(s)
    ss.sort(); strings_of[a] = ss[:6]
    c, ce = cls.get(a, ('', ''))
    if not c: c, ce = infer_class(a)
    sf, se = srcfile.get(a, ''), srcev.get(a, '')
    if not sf: sf, se = infer_src(a)
    fn = name.get(a, '') or (CURATED[a] if a in CURATED else '')
    lines = codelines.get(a, body.count('\n'))
    junk = (mode.get(a, '?') == '?') or (st == 'partial' and lines <= 2 and not fn)
    rows.append(dict(a=a, mode=mode.get(a, '?'), status=st, name=fn, cls=c, cls_ev=ce, src=sf, src_ev=se, region=region(a),
                     lines=lines, callers=len(callers[a]), callees=len(callees[a]), strings=ss[:6], junk=junk, evidence=evidence.get(a, '')))
    # per-function html
    ann = annotate(body)
    hdr = (f'/* {a:#010x}  {fn or "(unnamed)"}  [{mode.get(a, "?")}/{st}]  region={region(a)}  '
           f'class={c or "-"}{" [I]" if ce == "I" and c else ""}  source={sf or "-"}{" [I]" if se == "I" and sf else ""}\n'
           f'   called by {len(callers[a])} functions, calls {len(callees[a])} functions'
           + (f'\n   strings: ' + ' | '.join(s[:70] for s in strings_of[a][:6]) if strings_of[a] else '') + ' */\n')
    callers_list = ' ,'.join(f'{x:#010x}' for x in sorted(callers[a])[:40])
    doc = ('<!doctype html><html><head><meta charset="utf-8"><title>' + html.escape(f'{a:#010x} {fn}') + '</title>'
           '<style>body{margin:0;background:#fff;color:#111;font:12px/1.35 ui-monospace,Menlo,Consolas,monospace}'
           'pre{margin:0;padding:8px;white-space:pre-wrap;word-break:break-all}'
           '.h{color:#555;background:#f3f3f3;padding:6px 8px;font:12px/1.3 sans-serif;border-bottom:1px solid #ddd;position:sticky;top:0}'
           '.s{color:#070}</style></head><body><div class="h"><b>' + f'{a:#010x}</b> ' + html.escape(fn or '(unnamed)') +
           ' &nbsp; ' + html.escape(f'{mode.get(a, "?")}/{st} · {region(a)} · class {c or "-"}{" [I]" if ce == "I" and c else ""} · source {sf or "-"}{" [I]" if se == "I" and sf else ""} · called by {len(callers[a])} · calls {len(callees[a])}') +
           '<br><span class="s">' + html.escape(' | '.join(s[:90] for s in strings_of[a][:8])) + '</span>' +
           '<br>callers: ' + html.escape(callers_list) + '</div><pre>' + html.escape(hdr + ann) + '</pre></body></html>')
    d = f'{outdir}/fn/{a >> 24 & 0xff:02x}/{a >> 16 & 0xff:02x}'
    if not os.path.isdir(d): os.makedirs(d, exist_ok=True)
    with open(f'{d}/{a & 0xffff:04x}.html', 'w') as f: f.write(doc)
rows.sort(key=lambda r: r['a'])
with open(outdir + '/index.tsv', 'w') as f:
    f.write('address\tmode\tstatus\tname\tclass\tclass_ev\tsource_file\tsrc_ev\tregion\tlines\tcallers\tcallees\tjunk\tstrings\n')
    for r in rows:
        f.write('\t'.join([f'{r["a"]:#010x}', r['mode'], r['status'], r['name'], r['cls'], r['cls_ev'], r['src'], r['src_ev'], r['region'],
                           str(r['lines']), str(r['callers']), str(r['callees']), '1' if r['junk'] else '0', ' | '.join(s.replace('\t', ' ').replace('\n', ' ').replace('\r', ' ')[:80] for s in r['strings'])]) + '\n')
data = [[f'{r["a"]:08x}', r['mode'], r['status'], r['name'], r['cls'], r['cls_ev'], r['src'].split('/')[-1] + (' [I]' if r['src_ev'] == 'I' else ''),
         r['region'], r['lines'], r['callers'], 1 if r['junk'] else 0, ' | '.join(s.replace('\t', ' ')[:60] for s in r['strings'])] for r in rows]
counts = collections.Counter(r['region'] for r in rows); named = sum(1 for r in rows if r['name'])
inferred = sum(1 for r in rows if r['cls'] and r['cls_ev'] == 'I'); sf = sum(1 for r in rows if r['src']); sfd = sum(1 for r in rows if r['src'] and r['src_ev'] == 'D')
page = """<!doctype html><html><head><meta charset="utf-8"><title>Leaf TCU 06.42R — decompilation index</title>
<style>body{font:13px/1.3 system-ui,sans-serif;margin:0;display:flex;flex-direction:column;height:100vh}
#bar{padding:6px 10px;background:#eef;display:flex;gap:8px;flex-wrap:wrap;align-items:center;position:sticky;top:0}
#bar input{font:13px system-ui;padding:4px 6px;min-width:320px}
#main{display:flex;flex:1;min-height:0}#list{width:56%;overflow:auto;border-right:1px solid #ccc;background:#fff}td{background:#fff}
table{border-collapse:collapse;width:100%}th,td{padding:1px 4px;text-align:left;white-space:nowrap;font:11.5px ui-monospace,Menlo,Consolas,monospace}td.s{max-width:420px;overflow:hidden;text-overflow:ellipsis}
th{position:sticky;top:0;background:#dde;cursor:pointer}td.s2{color:#070}tr{cursor:pointer}tr.sel{background:#cfe}
#view{flex:1}#frame{border:0;width:100%;height:100%}#cnt{color:#333}</style></head><body>
<div id="bar"><b>Nissan Leaf TCU 06.42R — Zword decompilation index</b>
<input id="q" placeholder="search name / class / source / address / string text" autofocus>
<label><input type="checkbox" id="named"> named only</label><label><input type="checkbox" id="nojunk" checked> hide junk</label>
<label>region <select id="region"><option value="">all</option></select></label><label>class <select id="cls"><option value="">all</option></select></label>
<span id="cnt"></span><span style="color:#555">__COUNTS__</span></div>
<div id="main"><div id="list"><table><thead><tr><th>address</th><th>mode</th><th>name</th><th>class</th><th>source file</th><th>region</th><th>lines</th><th>callers</th><th>strings</th></tr></thead><tbody id="tb"></tbody></table></div>
<div id="view"><iframe id="frame"></iframe></div></div>
<script>const D=__DATA__;let sel=null;
const regs=[...new Set(D.map(r=>r[7]))],cls=[...new Set(D.map(r=>r[4]).filter(x=>x))].sort();
for(const x of regs){const o=document.createElement('option');o.text=x;document.getElementById('region').add(o)}
for(const x of cls){const o=document.createElement('option');o.text=x;document.getElementById('cls').add(o)}
function show(a){const n=parseInt(a,16);const p='fn/'+((n>>>24)&255).toString(16).padStart(2,'0')+'/'+((n>>>16)&255).toString(16).padStart(2,'0')+'/'+(n&65535).toString(16).padStart(4,'0')+'.html';
document.getElementById('frame').src=p;if(sel)sel.classList.remove('sel');sel=document.querySelector('tr[data-a="'+a+'"]');if(sel)sel.classList.add('sel');history.replaceState(null,'','#'+a)}
function run(){const q=document.getElementById('q').value.toLowerCase().split(/\\s+/).filter(x=>x);const named=document.getElementById('named').checked;
const nojunk=document.getElementById('nojunk').checked;const rg=document.getElementById('region').value;const cl=document.getElementById('cls').value;
const tb=document.getElementById('tb');const fr=document.createDocumentFragment();let n=0;
for(const r of D){if(named&&!r[3])continue;if(nojunk&&r[10])continue;if(rg&&r[7]!==rg)continue;if(cl&&r[4]!==cl)continue;
const s=r.join(' ').toLowerCase();let ok=true;for(const x of q){if(!s.includes(x)){ok=false;break}}if(!ok)continue;
if(n++>=2000)break;const tr=document.createElement('tr');tr.dataset.a=r[0];tr.onclick=()=>show(r[0]);
r.forEach((c,i)=>{if(i===5)return;const td=document.createElement('td');if(i===11){td.className='s s2';}td.textContent=c;tr.appendChild(td)});fr.appendChild(tr)}
tb.textContent='';tb.appendChild(fr);document.getElementById('cnt').textContent=n+(n>=2000?'+':'')+' functions shown'}
for(const id of ['q','named','nojunk','region','cls'])document.getElementById(id).addEventListener('input',run);
run();if(location.hash.length>1)show(location.hash.slice(1));</script></body></html>"""
page = page.replace('__DATA__', json.dumps(data, separators=(',', ':')))
page = page.replace('__COUNTS__', f'{len(rows)} functions ({named} named, {inferred} class-inferred, {sf} with source file / {sfd} direct); regions: ' + ', '.join(f'{k}={v}' for k, v in counts.most_common()))
with open(outdir + '/index.html', 'w') as f: f.write(page)
print(f'functions {len(rows)}; named {named}; class inferred {inferred}; source file {sf} (direct {sfd}); junk {sum(1 for r in rows if r["junk"])}; regions {dict(counts)}')
print('index.html size MB', os.path.getsize(outdir + '/index.html') / 1e6)

#!/usr/bin/env python3
"""Normalize coding_items_all.tsv into a clean descriptor table + JSON. Usage: coding_table.py TSV OUT_JSON"""
import re, sys, json
rows=[l.rstrip('\n').split('\t') for l in open(sys.argv[1]).read().splitlines()[1:]]
def ev(s):
    if s is None or s == 'None': return (None, None)
    s=str(s)
    m=re.match(r'^SPREF\((0x[0-9a-f]+|\d+)\)$', s)
    if m: return ('SPREF', int(m.group(1),0))
    base=None; rest=s
    parts=re.match(r'^PART\[(0x[0-9a-f]+)\](.*)$', s)
    if parts: base=int(parts.group(1),16); rest=parts.group(2)
    rest=rest.strip()
    if rest=='' : return (base, 0 if base is not None else None)
    if re.match(r'^(0x[0-9a-f]+|\d+)(\s+(add|sub)\s+(0x[0-9a-f]+|\d+))*$', rest):
        toks=rest.split(); v=int(toks[0],0)
        for i in range(1,len(toks),2):
            n=int(toks[i+1],0); v = v+n if toks[i]=='add' else v-n
        return (base, v)
    if rest.startswith(('add ', 'sub ')) and re.match(r'^(add|sub)\s+(0x[0-9a-f]+|\d+)(\s+(add|sub)\s+(0x[0-9a-f]+|\d+))*$', rest):
        toks=rest.split(); v=0
        for i in range(0,len(toks),2):
            n=int(toks[i+1],0); v = v+n if toks[i]=='add' else v-n
        return (base, v)
    return (base, rest)
def evn(s):
    if s is None or s=='None': return None
    try: return int(str(s),0)
    except: return str(s)
out=[]
for r in rows:
    ob, _ = ev(r[1])
    if not isinstance(ob, int): continue
    o=ob
    idp=ev(r[2]); pbase,poff=ev(r[5])
    out.append(dict(idx=(o-0xB03B2660)//24, call=int(r[0],16), id=idp[1],
                    offset=evn(r[3]), length=evn(r[4]), part=pbase, partoff=poff, d=evn(r[6]), e=evn(r[7]), f=evn(r[8])))
out.sort(key=lambda d:d['idx'])
json.dump(out, open(sys.argv[2],'w'))
missing=sorted(set(range(193))-set(x['idx'] for x in out))
print(f'rows {len(out)}; missing idx {len(missing)}: {missing[:60]}')

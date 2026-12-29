#!/usr/bin/env python3
"""Extract factory-default coding values from the compile-time EEP default image
(0xA04F5CD0..0xA04F8844 in slot1_code.bin) and cross-check with the eep_cod
flash record in eep_slot1.bin. Writes out/specs/coding_defaults.tsv."""
import csv, struct

import os
WORK = os.environ.get('TCU_WORK', '.')                                   # analysis dir holding out/coding_final.tsv
CODE = os.environ.get('TCU_CODE_IMAGE', WORK + '/slot1_code.bin')             # application image (base 0xA0000000)
EEP = os.environ.get('TCU_EEP_IMAGE', WORK + '/eep_slot1.bin')                # EEP zone slice (dump offset 0x700000)
IMG_ADDR=0xa04f5cd0; IMG_LEN=0xa54
EEP_COD_FILE=0x2db24

d=open(CODE,'rb').read(); e=open(EEP,'rb').read()
img=d[IMG_ADDR-0xa0000000:IMG_ADDR-0xa0000000+IMG_LEN]
flash=bytearray()
for k in range(6):
    B=EEP_COD_FILE+k*0x200
    flash += e[B+0x32:B+0x200] if k==0 else e[B+0x02:B+0x200]
flash=bytes(flash[:IMG_LEN])
diffs=[i for i in range(IMG_LEN) if flash[i]!=img[i]]
print("flash vs default diffs:", [(hex(i),hex(img[i]),hex(flash[i])) for i in diffs])

rows=list(csv.DictReader(open(WORK+'/out/coding_final.tsv'),delimiter='\t'))
def dec(off,ln):
    b=img[off:off+ln]
    if ln==1: return str(b[0])
    if ln==2: return str(struct.unpack('<H',b)[0])
    if ln==4: return str(struct.unpack('<I',b)[0])
    return ''
def fpos(off):
    if off < 0x1ce: return EEP_COD_FILE+0x32+off
    k = (off-0x1ce)//0x1fe + 1
    return EEP_COD_FILE + k*0x200 + 0x02 + (off-0x1ce-(k-1)*0x1fe)
out=[]
for r in rows:
    idx=r['idx']; cid=r['id']; name=r['name']; part=r['part']
    try:
        off=int(r['offset'],16); ln=int(r['length'],16)
    except ValueError:
        out.append([idx,cid,name,r['offset'],r['length'],'(empty descriptor)','none','idx 0xA/0x13 placeholder'])
        continue
    if part!='0x0':
        out.append([idx,cid,name,r['offset'],r['length'],'(not in eep_cod partition)','none','part=%s partoff=%s'%(part,r['partoff'])])
        continue
    if ln>=9:
        s=img[off:off+ln]
        z=s.split(b'\x00')[0]
        v = 'empty' if all(c==0 for c in s) else (z.decode() if z and all(32<=c<127 for c in z) else 'empty')
    else:
        v=dec(off,ln)
    src='default-image 0x%x+0x%x'%(IMG_ADDR,off)
    ev='raw %s @content 0x%x (flash file 0x%x)'%(img[off:off+ln].hex(' '),off,fpos(off))
    out.append([idx,cid,name,r['offset'],r['length'],v,src,ev])
w=csv.writer(open(WORK+'/out/specs/coding_defaults.tsv','w',newline=''),delimiter='\t')
w.writerow(['idx','id','name','offset','length','default_value','source','evidence'])
w.writerows(out)
print("rows:",len(out))
data=img
def crc16(buf,init,poly,ref=False):
    crc=init
    for b in buf:
        if ref:
            crc^=b
            for _ in range(8): crc=(crc>>1)^poly if crc&1 else crc>>1
        else:
            crc^=b<<8
            for _ in range(8): crc=((crc<<1)^poly)&0xffff if crc&0x8000 else (crc<<1)&0xffff
    return crc
d2=bytearray(data); d2[2]=d2[3]=0
var={'ccitt(ffff) item-data':crc16(data[4:],0xffff,0x1021),'xmodem item-data':crc16(data[4:],0,0x1021),
'arc item-data':crc16(data[4:],0,0xa001,True),'arcf item-data':crc16(data[4:],0xffff,0xa001,True),
'ccitt hdr0-full':crc16(bytes(d2),0xffff,0x1021),'ccitt from2':crc16(data[2:],0xffff,0x1021),
'arc from2':crc16(data[2:],0,0xa001,True),'arc hdr0-full':crc16(bytes(d2),0,0xa001,True)}
print("CRC target 0x%04x (LE bytes 1c 19):"%0x191c, {k:'0x%04x'%v for k,v in var.items()})
notable=['0x146','0x147','0x14a','0x14b','0x1ef','0x190','0x186','0x188','0x193','0x14c','0x144','0x1f1','0x1f3','0x1f7','0x1f8','0x20d','0x211','0x212','0x213','0x11e','0x137','0x132','0x154','0x1f0','0x64','0x65','0x61','0x62','0x63','0x202','0x1b3','0x12b','0x12b']
for r in out:
    if r[1] in notable: print(r[1], r[2], 'off='+r[3], 'len='+r[4], 'val='+str(r[5]))

# Working notes — Nissan Leaf TCU firmware 06.42R (Zword reconstruction)

Status markers: [O] = observed (bytes/strings/headers), [D] = from decompiled pseudocode, [I] = inferred.

## 1. Image forensics [O]
Source: developerfromjokela/nissan-leaf-tcu `firmware-06.42/` (fulldump 0xA1000000-0xA2010000.bin, 0xFF4AF0 bytes, sha256 9be9a1a0…).
NOR flash is mapped at 0xA0000000 (EBU CS0); the "fulldump" is the UPPER 16 MB window read at 0xA1000000
(dumper source `firmware/utils/chaos_tcu.S`). CPU: ARM926EJ-S, ARMv5TE, mixed ARM + Thumb-1 code.

Lower-bank (active) layout — upper-bank slot 1 is a byte-identical mirror at the same offsets [O]:
```
0xA0000000  0x30-byte boot block: b 0xA0000F48 ; "USBL" ; 0xA00006F8 ; FF…
0xA0000030  CJKT hdr (w0=0x82000, w1=~w0, w2=reset=0xA000006C)  DWD USB bootloader "ifwd_cas_nad_2_bootloader" 2.0
0xA0000050  bootloader code (72,574 B incl. hdr)   entry/reset 0xA000006C ; USBL entry 0xA0000F48
0xA0020000  CJKT hdr app seg1 (w0=0x2000, w2=entry 0xA0180CD8)  "program1.bin" 1,318,060 B
0xA0161CAC  CJKT hdr app seg2 (identical hdr)                      "program2.bin" 4,280,503 B
0xA0576D63  end of application
0xA0690000  CJKT hdr program3 (w0=0x82000, w2=entry 0xA0690020)  28,904 B
0xA06A70E8  end of program3
…           erased gap …
0xA1700000+ (upper bank +0x700000..) EEP zone: "eep_con" @+0x71D726, "eep_cod" @+0x71DB26, VIN @+0x71DB5A
0xA1760000+ (upper bank +0x760000..0x7ED518) trailing data zone (log/NVM)
```
Upper bank: slot1 = [0x0,0x7ED518); slot2 = [0x7ED518,0xFE4AF0) same 06.42R build, different gap sizes
(2 installations / FOTA backup); slot3 only first 64 KB captured.
Version block [O] @0xA05629C6: `(C) Continental AG 2003-2011 | May 10 2012 | 03052012 | _51R_V26 | 18:35:29 |
NISSAN_EV_DCM | NISSAN | 06.42R | BUB | ACC | GEOFNC | IPC | RTC | TRKSVC | … | CODING_SRV | SIMMGT_SRV | …`
Platform [O]: `DRV_CASNAD2_NBG_V08.00.00 SMARTI_PM SGOLD2` (Infineon S-GOLD2 / Comneon stack: ms-l3-src, ms-gprs-l1-src),
OS Nucleus PLUS, IBM Rhapsody OXF C++ (Rhap_init, emcppSem, POOL1000), lwIP, c-ares.

## 2. Zword pipeline (reproducible scripts in _work/scripts)
- mk_elf.py: ELF32 wrapper (ARM, base 0xA0000000) — Zword needs a file format for string search.
- fw_funcs.py: ARM/Thumb function-start discovery (BL/BLX targets, prologues, vtable pointers) → 37,232 starts.
- `zword define-function --from` (bit0 = Thumb) → `start_sweep` → 39,238 functions decompiled
  (26,399 complete, 12,839 partial) → `sweep-export` → out/all.c (103 MB pseudocode).
- fw_names.py: names from trace strings "Class::method:" / "Class:" (refs via literal pools AND ARM/Thumb ADR) → 1,278 named.
- Navigation: ref.py (strings→functions), callers.py, show.py (pseudocode by addr/name), r2 for raw disassembly.

## 3. Application module map [O: trace-string addresses]
0xA0248B20 Bsp* platform pkgs (BspPid/Nvm/Nwa/SimMgmt/Audio/Socket/NvmFFS/Sms/Call/Positioning) ·
0xA024A0D4 BubDiag · 0xA024AB1C TamperingSrv · 0xA024B418 GpsAntennaDiag · 0xA024C7C4 NWRSrv · 0xA024F858 GeoFencing ·
0xA025230C EventPositionLoggingSrv · 0xA02527F0 SVTApp · 0xA0255D8C ECALL · 0xA0259B0C ConnSrv · 0xA025E4EC PwrMgmt ·
0xA02608F0 Selftest · 0xA0260FB8 RecoverySrv · 0xA0261A44 MaintModeApp · 0xA02639AC TestApp1 · 0xA0267200 ImmobApp ·
0xA0268600 AcpWarningReporter · 0xA026DA08 EvAcpHandler · 0xA026DF20 EvBatteryHeat · 0xA026EA90 EvChargeApp ·
0xA026F50C EvApp · 0xA02709AC EvStopRmdApp · 0xA0271730 EvPluginRmdApp · 0xA0271B78 EvAcApp · 0xA0274078 RecordBuffer ·
0xA027C30C AcpSmsClient/PrioActivationSrv · 0xA027CCB8 BubSrv · 0xA02812EC MotionSrv · 0xA0281FE4 PowerManagementSrv ·
0xA0284364 SmsSrv · 0xA0285360 DiagContinuous · 0xA028DC6C IpcSrvImmobilizer · 0xA029472C AcpEvHisReporter ·
0xA0299F60 TrackingService · 0xA02A521C BufferData/AcpMsg · 0xA02AE994 lwIP/ares glue · 0xA02B3760 AcpConnSetupSrv ·
0xA02BC998 HealthCheckSrv · 0xA02BE548 FotaSrv/FotaApp · 0xA02C9694 EVCAN app-side · 0xA02D0C9C AcpSms ·
0xA02D24CC NovFile · 0xA02EBF14 CImmobSrv · 0xA03D1A6C IPC stack ("usif_s12") · 0xA03E72DC.. S12 IPC services ·
0xA03F7AD8..0xA03F8A28 EVCAN signal handlers

## 4. EVCAN: S12 → baseband EV signal catalog [D: dispatcher 0xA03E74A0 + handlers]
IPC msg: msg[2] = function code; value = msg[4] (u8) or msg[4..5] LE (u16). Handler stores into EvcSrv object and
generates an event to the consumer at this+0x90.
| ID | signal | handler | field | valid flag | type | valid | unavailable | note |
|---|---|---|---|---|---|---|---|---|
| 0x01 | chgSta | 0xA03F8A28 | +0x5E | +0x73 | u8 | ≤3 | | +event(obj) sub_a0339c58 |
| 0x02 | vcmStatus | 0xA03F8988 | +0x8A | +0x74 | u8 | ∈{0,2} | | |
| 0x03 | priAcDcm | 0xA03F88B0 | +0x70 | +0x76 | u8 | ≤1 | | +event sub_a038bc40 |
| 0x07 | vcmShift | 0xA03F8818 | +0x89 | +0x75 | u8 | ≤3 | | gear P/R/N/D |
| 0x08 | chargeTime200v | 0xA03F8734 | +0x5A | +0x79 | u16 | ≤0x7FE | 0x7FF | |
| 0x09 | chargeTime100v | 0xA03F8650 | +0x58 | +0x78 | u16 | ≤0x7FE | 0x7FF | |
| 0x0A | acExpectSum | 0xA03F8594 | +0x54 | +0x80 | u8 | ≤0x1E | | |
| 0x0B | lbCapr | 0xA03F84B0 | +0x64 | +0x7B | u16 | ≤0x12C | 0x3FF | orig = raw×80 Wh (GIDs remaining) |
| 0x0C | lbFullcap | 0xA03F83EC | +0x66 | +0x7A | u16 | ≤0x32 | | orig = (raw+250)×80 Wh (full GIDs) |
| 0x0D | lbSoh | 0xA03F8334 | +0x6A | +0x7C | u8 | ≤100 | 0x7F | |
| 0x0E | lbSoc | 0xA03F8238 | +0x68 | +0x7D | u16 | ≤1000 | 0x3FF | /10 = % (printed as %f) |
| 0x0F | evsest2 | 0xA03F8160 | +0x5F | +0x77 | u8 | ≤1 | | +event sub_a038bc08 |
| 0x10 | acvoljudg | 0xA03F80C4 | +0x55 | +0x7E | u8 | ≤2 | | |
| 0x11 | qccondet | 0xA03F802C | +0x71 | +0x7F | u8 | ≤1 | | |
| 0x12 | realCapSeg | 0xA03F7F90 | +0x72 | +0x81 | u8 | ≤0x1F | | |
| 0x13 | fullCapSeg | 0xA03F7EF4 | +0x60 | +0x82 | u8 | ≤0x1F | | |
| 0x14 | ave ele cmp ac OFF | 0xA03F7E48 | +0x6C | +0x84 | u16 | ≤0x3FE | | |
| 0x15 | ave ele cmp ac ON | 0xA03F7D9C | +0x6E | +0x83 | u16 | ≤0x3FE | | |
| 0x16 | ChargeTime200v6kw | 0xA03F7CB0 | +0x5C | +0x85 | u16 | ≤0x7FE | 0x7FF | |
| 0x17 | ChargeOption | 0xA03F7C10 | +0x56 | +0x86 | u8 | ∈{0,1} | | |
| 0x18 | heatingStartStopExist | 0xA03F7B8C | +0x62 | +0x87 | u8 | any | | |
| 0x1A | heatingExist | 0xA03F7AD8 | +0x61 | — | u8 | ∈{0,1} | | |
| 0x7F | CAN status | 0xA03F8AD8 | — | — | u8 | | | bit0: 1=CAN active (event sub_a02debec) / 0=inactive (sub_a02debbc) |
IpcSrvImmobilizer dispatcher 0xA03E73B4: msg[2] 1→0xA03F7AA4, 0xF→0xA03E7404, 0x81→0xA03E73F8, 0x82→0xA03F791C.
S12 state report handler 0xA03F795C: msg[5] bit5 → "stay awake diag" (this+0x8c notify), bit4 → "stay awake CAN" (this+0x60).

## 5. IPC baseband ↔ S12 (USIF UART, "usif_s12", MDF framing) [D]
Transport `ipc_send = sub_a038E90C(ipc, type, buf, len)`: refuses with "IpcSrv sendMessage (NO LinkEstablished)"
unless ipc->link_state@0xD8 == 8; frame gets a 16-bit additive checksum appended (sub_a0404978, ≤0x9D bytes traced).
App-level frame: [0, 0, opcode, seq, payload…]; seq = per-service rolling counter echoed by the S12 in replies.
Service type 4 (CAN/GPIO service; seq @obj+0x84, ipc @obj+0x90, retry @obj+0x54):
  0x85 requestCanAction(actionType, active) 6 B   (EvAcApp "send can active to S12" 0xA02F502C / inactive 0xA02CC214)
  0x8F car-voltage state (sendIpcVoltState 0xA028EADC / resendCarVolt2S12 0xA02C31AC) 6 B
  0x81 stateReportSend() 0xA02C3258 (bits 0x40/0x20/0x10 from obj+0x65) 6 B ; 0x02 setTransportMode 0xA028EC28 ; 0x01 (4 B) 0xA028E8D0
Service type 2 (EVCAN command channel, ipc @obj+0x8C): 0x82 charge request 0xA02C964C, 0x83 DCM_PRI_ACON 0xA02C97A8,
  sub_a040CE40(obj, op, value) = acknowledgement ("send ack for IL msg"); all 5 B [0, 0, op, seq, value]
Service type 3 (seq @obj+0x69): 0x01/0x02/0x04 (immobilizer-related, 0xA028E230, 0xA02C2E18, 0xA02C2E98)
Service type 1: ControlRequestMessageSend 0xA026553C (variable length)
S12→baseband: type-4 dispatcher 0xA03E74A0 (EVCAN function codes, §4); IpcSrvImmobilizer 0xA03E73B4;
  generic service handler 0xA0419EFC: msg[2]=1 → 0x81 get-request (NAVI_ID, DCM_ID, SIM_ID, MSN "IPC_DIAG_ID_USER_COLLATION"),
  2 → 0x82 ECU configuration (ECHO_CANCEL, NOISE_CANCEL, POWER_MODE), 3 → DiagControlRequest 0xA0406590
  (IPC_DIAG_ID_ACTIVATION NAD_POWER_ACT, IPC_DIAG_ID_CONNECTION_NO1..), 0x83 ← replies (0x0B S12 version, 0x0F, 0x10).

## 6. EEP zone (upper bank +0x71D724 …, identical in slot 2 ⇒ factory-default template) [O]
0x400-byte sectors, each `F0 FF` + 8-char name: eep_con @+0x71D724 (empty), eep_cod @+0x71DB24 (data from +0x34:
`06 00 1c 19 "VIN45678901234567" 00 00 00 00 01 01 …`), unnamed @+0x71DF24, +0x71E324, data block @+0x71E524,
eep_nvm @+0x71E924, @+0x71ED24, … ; another data zone @+0x760000..0x7ED518 ("VIN45678901234567" again @+0x79692C).
RAM copy: base pointer object 0xB0013080 → PART[0]=whole image, PART[4]=?, PART[8]=? (loader sub_a03BF024 side).

## 7. Coding (configuration) data — DONE [D] (files: out/coding_table.tsv, out/coding_final.tsv, out/coding_id_names_sites.tsv)
193 CodingItemInfo × 24 B at RAM 0xB03B2660, built by static-init code (0xA017AD88–0xA0180598):
`CodingItemInfo(this,&id,offset,length,valuePtr,a,b,c) = sub_a0180598` → {vptr@0, u16 id@+4, offset@+8, length@+0xC,
ptr@+0x10, c@+0x14? see ctor: +0x14=arg6, +0x15=arg7, +0x16=arg5}. ptr = PART[k]+off with PART[k]=*(0xB0013080+4k)
(EEP RAM partition table: PART[0] = main EEP image (items at 0x0..0xB1F ⇒ ≥ 3 KB, i.e. the concatenated
eep_con+eep_cod+… sectors), PART[4] = flags area (ids 0x103/0x104 at +1/+2), PART[8] = SIM/NVM area (0x102 @+0x79 len 11,
0x105 @+0x18 len 20, 0x1B3 SIM PIN @+0 len 9)).
Array = [idx0 head (zero)] + 191 items + [idx0xC0 tail (zero)]; idx 0xA = 0x10E and idx 0x13 = 0x117 are EMPTY descriptors:
0x10E = IMEI and 0x117 = IMSI are served dynamically (sub_a04335A8 Imei svc@+0xC8, sub_a043344C simMgmt@+0xD4).
getCodingItem = sub_a03BEC0C(svc, idHolder@svc+0x54, out): rc 9 if svc+0x68 (pending-change filter) set and ≠ id,
hash-map lookup sub_a04389B8(svc+0x6C map, out) → rc 1 ok / 4 not found / 8 error. 224 call sites; ID resolved at 190
(r2 listing out/coding_sites.asm + scripts/coding_site_ids.py stack tracking; Thumb sites via pseudocode
scripts/coding_id_names.py). Names from the trace string printed right after each lookup.
Result (out/coding_final.tsv): 72 enum names (24 conf A / 48 B), 40 with a human description, 77 unnamed.
Server/EV-relevant items (all PART[0]): 0x11 SVT session id u16 @0x9FA · 0x61 APN str[256] @0x49A · 0x62 user id str[256] @0x59A ·
0x63 password str[256] @0x69A · 0x64 server host name str[256] @0x192 · 0x65 server port u16 @0x292 · 0x19A DNS1 str[256] @0x79A ·
0x19B DNS2 str[256] @0x89A · 0x202 SMS number str[15] @0x104 · 0x20D SMS sending timeout @0x175 · 0x211 max SMS retries ·
0x212 ACP reply timeout · 0x213 CODING_ID_VAS_CHKTMR_THRESHOLD u16 @0xA4E · 0x220/0x221/0x222 session ids (u32/u16) ·
0x1F1 CODING_ID_TCU_ACTIVATED u8 @0xA27 · 0x1B3 SIM PIN str[9] (PART[8]) · 0x1F3 CODING_ID_AUDIO_TYPE · 0x1F7 POWER_MODE.
Power/alarm: 0x146 POW_NAD_ALWAYS_ON_MAX_TIME, 0x147 POW_MAX_NAD_ACTIVATIONS, 0x14A POW_PERIODIC_WAKUP_TIME, 0x14B
PERIODIC_WAKEUP_FROM_OFF_MODE, 0x1EF min time for NAOM, 0x186/0x188/0x193 EVT_HISTORY_REPORTING_* (0x189 = geo-fence radius,
0x18A = geo-fence interval factor), 0x190 GPRS_IDLE_TIMEOUT, 0x154 GPS_UNAVAILABLE_TIMEOUT.
Write path = IPC diag service (S12/navi-USB diag → 0xA0409284..0xA040BC00, mostly Thumb, not yet cleanly decompiled):
IPC_DIAG_ID_CONNECTION_NO1..15 "SET%d" (NO2 usrId, NO3 PassWrd, NO4 APN, NO5 DNS1, NO6 DNS2, NO10 PAC host name,
NO11 Ecall number, NO12 Bcall number), ECU_CONFIGURATION (ECHO_CANCEL, NOISE_CANCEL, POWER_MODE), ACTIVATION (NAD_POWER_ACT),
USER_COLLATION (NAVI_ID, DCM_ID prefix, ECU serial, SIM_ID, MSN), VIN, System ID, Parts No.
Factory template (flash upper bank +0x71D724): eep_con sector is blank (zeros ≤0xD8, 0xFF beyond) ⇒ server/APN/port are NOT
defaults in flash; they are written by the dealer/diag coding session. eep_cod holds the VIN placeholder at +0x36.

## 8. ACP/GDC wire format from the TCU encoder (0xA02D0F5C–0xA02D225C, all [D]) — compare with docs/original-tcu/protocol-server.md
Header (AcpMsg__fillHeader 0xA02D2128): [0]=msgType (u8@+0xF: 1 INIT / 3 DATA / 5 CONFIG per OpenCARWINGS),
[1]=vehicle descriptor = (u8@+0x1B << 7) | (u8@+0x1A << 4) | u8@+0xE  → AZE0 = 0x80 | 0x10 | 0x02 = 0x92
(flag bit7 = AZE0, model nibble = 1, base = 2), [2..3]=payload length big-endian (u16@+0xC).
Body = blocks appended in this order (AcpMsg__calcMsgLength 0xA02D1DE0): vehicle descriptor (obj+0xE4) ·
destination (+0xBC) · source (+0xD0, "fill source" 0xA02D2104) · time stamp (+0x1AC, 0xA02D0F5C) ·
navi position (+0x190) · authentication (+0x15C) · application info (0xA02D1794: body type + payload) · EV block.
Navi position (0xA02D10BC, 10 B = bytes 102..111): [len][flags@+0x10][lat deg][lat min][lat sec×100 BE u16]
[lon deg][lon min][lon sec×100 BE u16] → flags at 103, GPS fields 104..111 exactly as OpenCARWINGS reads them [D matches].
Authentication (0xA02D1394, 36 B = bytes 117..152): [0x20][0x22 = total len][0x50][PIN/username 16 B]
[0x50][PWD/password-hash 16 B]. OpenCARWINGS/Chlorophyll read 120..135 and 137..152 — consistent — but they
*emit* zeros at 117..119 and 136; the real TCU sends `20 22 50 … 50` (tag/len/sub-tag bytes).
EV block "fill Evcan" (0xA02D1900): [len = 0x0D][13 data bytes] = 14 bytes, bit layout (f = struct byte, u16 = struct halfword):
 1: u16@+8 & FF (= 0x0D, block length byte) · 2: b(+1B) | b(+25)<<1 | b(+28)<<2 | b(+29)<<4 | b(+1A)<<6 (bits6-7 charge state)
 3: (u16@+16 & 0x7F8)>>3 · 4: (u16@+14 & 0x7C0)>>6 | (u16@+16 & 7)<<5 · 5: (u16@+14 & 0x3F)<<2 | (u16@+20 & 0x300)>>8
 6: u16@+20 & FF · 7: (u16@+1E & 0x3FC)>>2 · 8: (u16@+1E & 3)<<6 | (b(+24) & 0xFE)>>1 · 9: (b(+24) & 1)<<7 | (u16@+22 & 0x3F8)>>3
 10: (u16@+22 & 7)<<5 | b(+11)<<3 | b(+26)<<2 · 11: b(+10)<<3 | (b(+27) & 0x1C)>>2 · 12: (b(+27) & 3)<<6 | b(+1C)<<1
 13: (u16@+18 & 0x7F8)>>3 · 14: (u16@+18 & 7)<<5 | b(+12)<<4 | b(+1D) bits0..2 → bits 3,2,1
 (Two 10-bit fields: u16@+1E → bytes 7/8, u16@+20 → bytes 5/6; u16@+22 spans bytes 9/10 with 8 bits. OpenCARWINGS
 treats byte 6+7 as one 10-bit GID field and SOC as 11 bits >>4 — exact field semantics need the struct filler, [TO CONFIRM].)
Transport: ConnSrv__sendNovMsg 0xA03A9FA0 queues {msg} → ConnSrv__sendNextQueuedMsg 0xA033CDB0: vtable+0x3C serialize,
+0x10 length, +0x28 data → NovSocket__write 0xA03678A8 (states @+0x40 == 5 connected; +0x18/+0x1C pending ptr/len).
ConnSrv__send 0xA02E30CC: gives up after 2 retries (+0x84), sends "reset request" (0xA03A8AE4 obj) instead.
isAuthOK 0xA02ECE70 (two-stage keyed hash, see repo docs) · AcpSmsClient__sendAuthMsg 0xA027C630 reads coding id 0x18E.

## 9. Navi USB AT layer (strings [O], handlers partly [D] in repo docs) — "+XNAD" catalogue
Call control: +XNAD_{Ecall,ACNcall,servicecall}_{start_request,end_request,go_to_data,go_to_voice} (ECALL app 0xA02CDF58…,
0xA02F64A8…, 0xA031E6E0…). Param read/write: +XNAD_DCM_Params_VIN:"%s" · _DCM_ID:"%s%s" · _NAVI_ID:"%s" · _DICCIDSER:"%s" ·
_DCM_VER:"%s000%02d%02d" · _CHG_HIST=(0-3) · _PRE_AC_HIST:%d · _EV_SVC:(0,1),(0-1440),(0,1) → "%d,%d,%d" (0xA038EAD0…0xA038F268) ·
+XNAD_NAVI_Info_sent:(0,1),(0,1),(20000101000000-23001231235959),(0,1),(0,1),(0-90),(0-60),(0-6000),… (0xA05062CC; handler EvAcpHandler
0xA02F3A10). Control/test: +XNADPWRCNT: (0-1),(…) 0xA0309F00 · +XNADPIDCTRL: 0xA03099EC · +XNADPIDAT: 0xA03097E8 ("Enable XNADTRACE to
see command response") · +XNADTRACE: 0xA039F358 · AT+XNADFS?/= 0xA037FC04/10 (+XNADFS: 0xA0309CB8, file system) · +XNADFOTA: 0xA030A134 /
0xA0333A3C / 0xA03B3C68 / 0xA03EBD24 (FOTA) · ATC_XNAD entry in the AT command table 0xA04A2C3C (table of ATC_* names
0xA055EA40–0xA055FD9E: 3GPP TS 27.007 set + vendor: ATC_BLDN, BATGETLEVEL, BATGETTABLE, BTEDUTM, AUTOTEST, GETDISPLAY, HWREV,
CXAR, CXDW, DDLD/DDLI/DDLU, CAMERA, FPA/FPP/FPS/FRQ/FKS, …). XPOW handler 0xA0245464 (Thumb) and the +XNAD power counter are in the
repo docs already.

## 10. Bootloader and program3
Bootloader 0xA0000050 (DWD "ifwd_cas_nad_2_bootloader.2.0.fls", 72 KB, 388 functions swept): only two strings; entry 0xA000006C
(reset), USBL entry 0xA0000F48 — USB download bootstrap (Infineon DWD = "Download Wire Debugger" style loader) [O].
program3 (CJKT w0=0x82000 like the bootloader, entry 0xA0690000+0x20; 28,904 B; 207 functions, ARM+Thumb; also stored in the
upper-bank slot at +0x67D538): entry = reset handler that sets FIQ/IRQ/ABT/UND stacks (msr cpsr_c 0xD1/0xD2/0xD7/0xDB),
invalidates I/D caches (mcr p15,0,c7,c7,0), enables I-cache + D-cache and cache lockdown (c9,c1) — a standalone boot stage [D].
Its largest function 0xA068143E (1110 lines) is an LZMA range coder (11-bit bound, prob -= prob>>5, 0x1000000 normalisation,
0xFF carry loop) [D] ⇒ program3 = LZMA decompressor/loader stage (likely the compressed-image/FOTA boot stage) [I].

## 11. Deliverables (all local under _work/, nothing goes into Chlorophyll yet)
- out/pkg/index.html — searchable index of all 39,238 decompiled functions (name/class/source/region/strings), each function
  page out/pkg/fn/xx/xx/xxxx.html shows annotated pseudocode (strings resolved, known functions named, callers list).
  Serve with `python3 -m http.server` inside out/pkg (iframes are blocked on file:// in some browsers) or open index.html directly.
- out/pkg/index.tsv — the same index as a table. out/coding_final.tsv — coding parameter table (§7).
- Zword store: 1,278 trace-derived names + 29 curated names pushed (define-function, provenance user/agent).
- Coverage: application layer fully swept (39,238 functions; 26,399 complete); 1,302 named, 1,528 class-inferred,
  6,847 with source file (4,179 direct). Not recoverable: original symbols/types (the RW-init image is: see §17); buildable source is NOT a goal.

## 12. IPC diag WRITE path = "IPC setRequestMessage" 0xA0409284 (read from disassembly; Zword stops at the switch) [D]
Zword cannot model `addls pc, pc, r0, lsl 2` (0xA04092E8) so the whole 0x3790-byte function is "partial, 8 lines" in the package;
scripts/switch_cases.py + scripts/ipc_set_trace.py over out/ipc_set_asm.txt recover it (26-entry `b` table at 0xA04092EC).
Request (r5 = msg): msg[3] = service byte (echoed in the response), msg[4] = IPC_DIAG_ID, msg[5] = data length /
marker, msg[6] = connection SET number (1..15), msg[7..] = data. Trace: "IPC setRequestMessage id%d s%d".
Response = 82 <msg[3]> <msg[4]> 80 <len+1 bytes (echo of the stored data)>.
| msg[4] | IPC_DIAG_ID | msg[5] must be | data | stored as |
|---|---|---|---|---|
| 4 | ECU_CONFIGURATION | 2 | b0: bits2-3 ECHO_CANCEL → coding 0x1F5 @0xA2F, bits0-1 NOISE_CANCEL → 0x1F6 @0xA30; b1: POWER_MODE → 0x1F7 @0xA31 | coding items (startCodingSession 0xA03D4F28, commit 0xA03D4DCC, abort 0xA03D4D3C) |
| 5 | ACTIVATION | 1 | b0 bit0 NAD_POWER_ACT → coding 0x1F8 @0xA32 | coding item |
| 6..20 | CONNECTION_NO1..15 | 0x81 | see below | per-SET "connection data" store via virtual [vtable+0x94] (object from 0xA0419E50), AND for SET 1 only a coding item |
| 22 | audio/unit/call | — | AUDIO_MODE 0x1F9 @0xA33, UNIT_MODE 0x1FA @0xA34, CALL_SWITCH 0x1FC @0xA45, TEL_NUMBER 0x1FB (16 B @0xA35) | coding items |
| 27 | Parts Number | n | "Size of data to write is: %d" | NVM |
| 28 | VIN | 17 | "VIN Not Programmed(17*Fh)" check | NVM/coding |
| 3, 21, 23..26 | — | — | "Invalid Diag message" | — |
CONNECTION_NOx: NO1 32 B (no coding item) · NO2 usrId 32 B → coding 0x62 · NO3 PassWrd 32 B → 0x63 · NO4 APN 48 B → 0x61 ·
NO5 DNS1 32 B → 0x19A · NO6 DNS2 32 B → 0x19B · NO7 128 B · NO8 5 B · NO9 3 B · NO10 PAC host name 128 B → 0x64 (the server
host name used by ConnSrv::getHostName) · NO11 Ecall number 20 B → 0x200 · NO12 Bcall number 20 B → 0x201 · NO13/14/15 1 B
(→ 0x20C/0x20E/0x210 [B]). Each: memcpy(msg+7, len) → "Saving connectionN data" → if SET==1: CodingId ctor, setValue(0xA04388D8,
len), startCodingSession (rc 1) → "<NAME> start coding session failed!" otherwise → commit; written != len+1 → "failed (written: %d)".
⇒ To re-point a stock TCU at another server: write IPC_DIAG_ID 15 (NO10) with SET 1 (host), and optionally NO2..NO6 (user, password,
APN, DNS) with SET 1. The read side (0xA0407C00–0xA0409000, "IPC getRequestMessage id%d") is a separate switch, not yet decoded.

## 13. The MCU (S12) firmware — where it is and isn't [O/D + public sources, 2026-12-28]
MCU = Freescale HCS12X **MC9S12XEQ512VAL** (512 KB flash), on the CAN bus, linked to the baseband by UART4 with NUL-delimited
packets (= "usif_s12"); it has a **standard Freescale BDM header** for factory programming — mynissanleaf "TCU Teardown"
thread 34309 (majbthrd, 2023, who did not dump it).
Not in the published dump (verified by mapping every non-erased 128 KB block of the 16 MB image):
  slot 1 app 0x0000000–0x057FFFF · erased gap · program3 0x67D538 · EEP zone 0x71D724 (eep_con/eep_cod/eep_nvm, BLACKBOX_LOGS_n,
  EVENT_LOGS_n) · data zone 0x760000–0x7ED518 (NVM: defaults + a live provisioning record) · slot 2 = same app · its EEP/data zones ·
  slot 3 0xFE0000–end (0x14AF0 captured: [erased 0x2AF0][AT rodata "+CGMI: Continental Automotive Systems", "+CGMM: … MODEL=SGOLD2
  NAD", "+CGMR: NOVANTO_NAD_05D", "CONTI_ASSY_DCM", "NF_DFT97", "ADN1A5048BA00", 20130830][CJKT bootloader copy @+0x4B20][libc strings]).
  No HCS12/S12X strings; baseband has no S12 flashing routine (only "Write First LogZone to S12", "Re-Initial S12 EEPROM and write
  Signature", "Get S12 Version") — confirms the repo's earlier finding.
Not upstream either: firmware/firmware.bin (06.27) and the Ficosa gen2 images carry no MCU blob (string check only).
Not public: no dump found online; dealer reprogramming data goes through CONSULT/ASIST (Nissan techinfo), not published.
Correction to §7: factory defaults ARE in the dump's data zone: APN `gdc.nissan.cxn` @0x795EF0, server host
  `nissan-eu-dcm-biz.viaaq.eu` @0x7964CA (next to the placeholder-VIN template), and a real unit's record @0x796F80+ (dial string "*99#", username, CRC-32 password
  hash, IMSI/ICCID, VIN) — personal data of the dumper's car: do not republish.
UDS on CAN (TCU-configurator app, profiles/Continental2012.kt): request CAN ID 0x746, response 0x783 (hex); session `10 C0`;
read `21 <cfgId>` per upstream CAN.md (first noted here as `22 21 <cfgId>`, to confirm); write `3B <cfgId> 01 <data>` (VIN `3B 81 <17> 0000`, activation `3B 04 <01|00>`, clear DTC `14 FF FF`).
cfgId = CONNECTION_NO + 0xF ⇒ IPC diag ID = cfgId − 0xA (§12). So NO1 = APN dial string ("*99#"), NO7 = proxy host, NO8 = proxy
port, NO9 = APN connection type, NO10 = server host name (`3B 19 01 <128 B>`).
Ways to get the S12 code: (1) BDM read of a unit (USBDM HCS12 ~US$40; works only if the flash is not secured); (2) probe the CAN UDS
server for a memory-read/download service (unknown); (3) do without it — the S12↔baseband IPC catalogue (§5) already gives every
signal the baseband uses; the raw EV-CAN ids still need live sniffing.

## 14. Is the S12 image needed for the CAN side? No — public sources cover the AZE0 24 kWh [public sources, 2026-12-28]
Sources: OVMS `vehicle_nissanleaf/src/vehicle_nissanleaf.cpp` (2011–2017 Leaf, config model year, AZE0 charger detected on 0x390,
EV-CAN and CAR-CAN both 500 kbit/s) and dalathegreat/leaf_can_bus_messages (EV-can_AZE0.dbc, CAR-can_AZE0.dbc, GPL-3.0 like Chlorophyll).
Factory EVCAN signal (§4) → public frame: lbCapr/GIDs ↔ EV 0x5BC GIDs (1 GID = 80 Wh, same unit as the firmware) · lbSoh ↔ 0x5BC d[4]>>1 ·
lbSoc ↔ 0x55B (÷10 %) · realCapSeg/fullCapSeg ↔ 0x5BC bars mux (AZE0 15→12) · chargeTime100v/200v/6kw ↔ 0x5BC charge-duration muxes ·
chgSta/qccondet/AC ↔ AZE0 charger 0x390 (AC d[3]&0x20, QC d[4]&0x40, status (d[5]>>1)&0x3f) · battery heater ↔ 0x5C0 / 0x50A ·
climate ↔ 0x54A/0x54B/0x54C/0x54F · vcmShift ↔ CAR 0x421 · vcmStatus/priAcDcm/acExpectSum ↔ DBC + sniff.
Remote commands (OVMS): all to 0x56E — start charge {66 08 12 00}, climate on {4E 08 12 00}, climate off {56 00 01 00}; EV bus 1 byte
before MY2016, CAR bus 4 bytes from 2016. Stop charge = OVMS hack (man-in-the-middle on 0x1DB, re-CRC) — the factory method is
unknown (the one thing the S12 code could teach). Pre-2013 cars need the "EV System Activation Request" discrete as well.
Not cross-checked here: byte offsets in the repo's evcan-telemetry.md candidate table (0x11A, 0x1F2, 0x5B3, 0x5BF do not appear in
OVMS's AZE0 path; 0x380/0x5BF are the ZE0 charger) — confirm against the AZE0 DBC and a listen-only capture.

## 15. What is worth pushing further for the reimplementation (decision, 2026-12-28)
Scope (architecture.md): Phase 0 protocol conformance (done) · Phase 1 power + EV-CAN + LTE · Phase 2 navi USB.
Relevant firmware is small: navi USB 36 functions (17 complete, 3 named, ~1.0k lines) · ACP session 337 (245 complete, 155 named,
~10.7k lines) · power/wake 59 (42 complete, 9 named, ~2.3k) · EV apps 141 (106 complete, 3 named, ~4.9k) · SMS 150 (111 complete).
Worth (targeted reading, with switch-table recovery + types only inside these): (1) navi USB handlers — only source, worst recovered;
(2) ACP session behaviour (triggers, intervals/retries from coding defaults, command → result bodies) + EV apps (event → report);
(3) power/wake state machine + default timers; (4) wake-SMS content check (trivial). Not worth: modem stack, lwIP/ares, Rhapsody OXF,
FOTA, audio/BT, e-call, SVT/immobilizer, generic libraries — replaced by the ESP32/LTE modem or out of scope.
Wire contract = OpenCARWINGS' parser; the stock TCU's EV-block layout differs slightly (§8) — note for upstream, not a requirement.

## 16. Publishing pass and targeted-reading specs (2026-12-28 → 29)
Decision by the user (2026-12-28): go with §15, archive the analysis project locally, and publish the
findings into the Chlorophyll repo (respecting its marker discipline; no firmware, no decompiled output,
no personal identifiers from the data zone). Goal = a new TCU that interfaces with the car; telematics
rebuilt on another backend but everything relevant documented.
- Branch `docs/stock-tcu-firmware-analysis` in `_ref/chlorophyll_repo` (from origin/main 106e479):
  commit 2701b84 pushed 2026-12-29 with docs/original-tcu/stock-tcu-platform.md (new), docs/original-tcu/reverse-engineering.md
  (Zword methodology, marker mapping, data hygiene), docs/evcan-telemetry.md (rewritten: firmware signal
  catalogue → OVMS + AZE0 DBC cross-check, 0x56E commands), docs/pinout.md (second M67 conflict note:
  car-hacking-wiki table is for the "4G TCU variant"), references/README.md.
- Planned remaining pages: stock-tcu-coding, -power-wake, -session, -messages, -ev-apps; updates to
  protocol-navi-usb.md, firmware-findings.md (ACC Service = accelerometer, not the ignition ACC line!),
  architecture.md, protocol-server.md, README.md, tools/README.md; original scripts → tools/tcu_re_scripts/.
- Targeted-reading specs are written by parallel reading agents into out/specs/<module>.md
  (navi_usb, acp_session, ev_apps, power_wake, sms, ipc_diag_read, coding_defaults, can_crosscheck ✓).
  Module scopes: scripts/module_scope.py → out/specs/scope_<module>.tsv. The first agent run was cut by
  the provider's 5-hour usage limit at 13:43 EST on 12-28 (nothing written except CAN); resumed 09:35 EST
  12-29 with "write incrementally" instructions. Privacy gate before every push:
  `python3 -I scripts/privacy_scan.py ~/zword/samples/leaf_tcu/data_slot1.bin 0x36f80 <files>` (review hits:
  firmware rodata tokens such as "Continental"/"SGOLD2" are expected noise).
- CAN public sources cloned for the cross-check: `_ref/ovms` (bdad08e7, MIT), `_ref/leaf_can` (6eca0f8d, GPL-3.0).
- 2026-12-29 FINAL STATE: all 8 specs done (out/specs/*.md). Published on branch
  `docs/stock-tcu-firmware-analysis` (PR https://github.com/mguaylam/Chlorophyll/pull/3, commits 2701b84..40d78e5 + notes):
  docs/stock-tcu-{platform,coding,power-wake,session,ev-apps,sms}.md, protocol-navi-usb.md rewritten, dated updates to
  protocol-server / firmware-findings / architecture / hardware / pinout / reverse-engineering / README, tools/tcu_re_scripts/.
  Tools fix: ServerResponse.accepted (bit 7 of the command byte = "authenticated, execute").
  Not pushed (repo policy + GitHub 100 MB file limit): out/all.c, out/pkg, images, listings → in the local archive only.
  Remaining for later: USB descriptors / +XSIO port, capture items listed in each page's "Open items".

## 17. Initialised RAM recovered (2026-12-29)
Region table @0xA056B238, 16-byte records {src, dst, len, fn}: fn 0xA01700C4 copy, 0xA0021784 expand, 0xA01700EC zero.
0xA057161C → 0xB0000000 len 0x131EC (compressed), 0xA0576D54 → 0xFFFF2000 len 0x2B4 (compressed); rest plain copies.
Script: fw_ram_image.py. This supersedes every "RW-init not recoverable" remark here and in specs/. Read so far:
XNAD name table 0xB000F240 (index 20 = _dcm_params_pin, so the pid/pwd setter 0xA038FC84 is PIN=, not CHG_HIST=, and the
CHG_HIST test string at index 21 is not a quirk) · POWER_MODE minutes 0xB00128B4 = 20160, 2880, 43200, 65535 ·
USB manufacturer/product pointers 0xB00105B4. USB VID/PID 0x1519/0x0015 are immediates in 0xA0146E50.

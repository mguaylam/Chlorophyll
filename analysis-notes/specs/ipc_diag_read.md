# IPC diag READ path ("IPC getRequestMessage") — Nissan Leaf TCU 06.42R

Companion to NOTES.md §12 (WRITE path "IPC setRequestMessage" 0xA0409284). Decoded from raw
disassembly `out/specs/ipc_read_asm.txt` (r2, ARM, base 0xA0000000) + helper traces
`scripts/ipc_read_cases.py` / `scripts/ipc_read_trace.py` → `out/specs/ipc_read_cases.tsv`.
Markers: [D] = read at the given address, [I] = inferred, [?] = undetermined.

## 1. Summary
- The read handler is **one ARM function at 0xA0407014**, spanning 0xA0407014–0xA0409284
  (0x2270 bytes, ends where the WRITE function starts) [D 0xa0407014 `push {r4-r8,sl,fp,lr}`;
  `sub sp,sp,0x1d8`]. The lead analyst's "window 0xA0407C00–0xA0409000, mostly Thumb" note was
  wrong: this window is **ARM** (Zword's 0xa04075a2/0xa0407878 fragments are mis-sliced data/strings) [D].
- It answers the S12/navi **get-request** (dispatcher 0xA0419EFC: msg[2]==1 → this, msg[2]==2 →
  write 0xA0409284, msg[2]==3 → DiagControlRequest 0xA0406590; get/set accepted only with
  msg[4] in 1..28) [D 0xa0419efc pseudocode]. Call into 0xA0407014 is indirect (no BL/literal
  refs in the image — reached via the queued command object created at 0xa0419f4x) [I].
- Dispatch: `cmp r0,0x1c; addls pc,pc,r0,lsl 2` at **0xa0407084**, table of 29 ARM `b` entries at
  **0xa040708C**, switch value = **msg[4]** (IPCDiagId) [D]. Same b-table style as the write side.
- Response framing mirrors the write side but with opcode **0x81** and a status byte:
  `81 <msg[3] service> <msg[4] id> <status> <len> <data…>` (see §2).
- Unlike the write path, reads are **hardcoded to connection SET 1** and two ids are read-only
  (25 System ID, 27 Supported Read LID). Readable over UDS: server host (NO10), APN (NO4),
  user (NO2), password (NO3), DNS1/2 (NO5/6), e-call/B-call numbers (NO11/12), VIN, activation,
  ECU configuration, audio/unit/tel settings — everything the write side stores.

## 2. Framing
Request (r1 = msg): msg[2]=1 (get-request), msg[3]=service (echoed), msg[4]=IPCDiagId,
msg[5]/msg[6] unused on read [D — only [sl,3] and [sl,4] are loaded: 0xa0407028, 0xa0407038].
Response built at **sp+0x108** (r6) [D 0xa0407030]:

| offset | init at | content |
|---|---|---|
| +0x00..0x01 (sp+0x108/0x109) | never written | 2 leading bytes, uninitialized [D — no store; the write path does the same: buffer sp+0xd8, first byte at sp+0xda 0xa0409294]. Presumably filled downstream by the USIF sender (reply opcode/seq, cf. NOTES §5 "0x83 ← replies") [I] |
| +0x02 (sp+0x10a) | 0xa0407024 | 0x81 (r7) — get-response opcode |
| +0x03 (sp+0x10b) | 0xa0407034 | service = echo of msg[3] |
| +0x04 (sp+0x10c) | 0xa0407044 | id = echo of msg[4] |
| +0x05 (sp+0x10d) | 0xa0407048 | status: **0x80** default; overwritten **0x00 = success**, stays 0x80 = read failed (len stays 0), **0x09 = invalid Diag message** [D 0xa0409220] |
| +0x06 (sp+0x10e) | 0xa0407058 | data length byte (except connection reads: constant 0x81, see §3) |
| +0x07.. (sp+0x10f) | 0xa040705c | data; head memsets 0xC8=200 bytes with `' '` (0x20) via 0xa016394c(dst,n,val) [D 0xa040704c-0xa040705c] |

Head also presets sl=0x64 (100, USER_COLLATION length), fp=0x18 (24, System ID / Parts length),
ip=sp+0x11c, and traces `"IPC getRequestMessage id%d"` (string 0xa040723c) [D 0xa0407064-0xa040706c].

Send: `ipc_send = 0xa038e90c([r4+0x170], 1, sp+0x108, r3)` at **0xa04091f4**; r3 = len-byte + 7
computed at **0xa0407b08** (`ldrb r0,[sp,0x10e]; rsb r0,r0,0xc8; rsb r3,r0,0xcf`) [D].
Return tail 0xa0407634 (`add sp,0x1d8; pop {…,pc}` 0xa0407634-0xa0407638) [D].
Helper calls used below: trace 0xa03656f0(0x27,…); CodingId ctor by-ref 0xa03ea0b4 / 0xa036dc18,
by-value 0xa03d6b84; getCodingItem 0xa03bec0c(svc=[r4+0x154], holder=r4+0x54, out); item ptr
0xa03ea1e0 = *(out+0xC); accessor get 0xa0390ef4 / 0xa03d6ba0; memcpy 0xa0162f44 / 0xa0163df8 /
0xa02421e8; memzero 0xa0162c14; connection-SET factory 0xa0419e50(this, set) → 0x32+set−1
[D 0xa0419e50 pseudocode]; virtual data read on object [r4+0x17C], vtable slot **+0x90**,
args (id, dest, len, stack: suboffset=0, 0, 0), returns 0=fail / nonzero=ok [D e.g. 0xa04091b8].

## 3. Case table (id → source → response data)
All "success" rows write status=0x00 and then send; on lookup failure the case leaves
status=0x80 and len=0 (empty 7-byte reply). Send length = len-byte + 7 unless noted.

| id | block | IPC_DIAG_ID (trace strings) | data source | len byte | response data |
|---|---|---|---|---|---|
| 0,2,20,22,24 | 0xa0409208 | — (default) | — | 0 | status=**9** "Invalid Diag message" (string @0xa040926c); send r3=7 [D] |
| 1 | 0xa0407100 | USER_COLLATION | virtual [r4+0x17C]: NAVI_ID id **0x27** len 12 → data[20..31]; DCM ID prefix **0x5B** len 4 → data[40..43]; ECU serial (DICCIDSER) **0x5A** len 8 → data[44..51] [D 0xa0407118-0xa04071e0]; SIM_ID via 0xa03f7590([r4+0x18C]) → strlen 1..20 → data[60..] [D 0xa0407370-0xa04073e8]; MSN via 0xa041a274 = memcpy(0xDC bytes from [r4+0x160]+0x592) → strlen(+0x14) 1..15 → data[80..] [D 0xa040740c-0xa0407470] | **100** (sl, 0xa0407614) | fixed 100 B record (offsets 0-19, 32-39, 52-59, 65-79, 95-99 = spaces); status: 0x00 only if NAVI_ID and ECU-serial reads ok (counter r6, 0xa040714c/0xa04071e8/0xa0407494), else 0x80 — SIM/MSN failures don't clear status [D]; send fixed 0x6B=107 [D 0xa040761c] |
| 3 | 0xa040763c | ECU_CONFIGURATION | coding **0x1F5** ECHO_CANCEL → &0x0C; **0x1F6** NOISE_CANCEL → &0x03 (OR into same byte); **0x1F7** POWER_MODE → &0x03 [D 0xa0407648/0xa04076c0/0xa0407740, masks 0xa04076a0/0xa040771c/0xa0407798] | 2 (0xa04077d4) | data[0]=(ECHO&0x0C)·(NOISE&0x03), data[1]=POWER_MODE&0x03 [D 0xa04077c4-0xa04077d0] |
| 4 | 0xa0407988 | ACTIVATION | coding **0x1F8** NAD_POWER_ACT → bit0 [D 0xa0407998/0xa04079f8] | 1 (0xa0407a30) | data[0]=activation bit [D 0xa0407a28] |
| 5 | 0xa0407a58 | CONNECTION_NO1 | virtual record **0x32** (factory set=1), len 32, offset 0 [D 0xa0407aa0-0xa0407ad0] | **0x81** const | data[0]=SET (always 1), data[1..32]=field [D 0xa0407af8] |
| 6 | 0xa0407b18 | CONNECTION_NO2 usrId | coding **0x62** [D 0xa0407b58] | 0x81 | SET + 32 B |
| 7 | 0xa0407d54 | CONNECTION_NO3 PassWrd | coding **0x63** [D] | 0x81 | SET + 32 B |
| 8 | 0xa0407ddc | CONNECTION_NO4 APN | coding **0x61** [D 0xa0407e1c], 48 B copy [D 0xa0407e84-0xa0407eb8] | 0x81 | SET + 48 B |
| 9 | 0xa0407fe0 | CONNECTION_NO5 DNS1 | coding **0x19A** [D] | 0x81 | SET + 32 B |
| 10 | 0xa0408068 | CONNECTION_NO6 DNS2 | coding **0x19B** [D] | 0x81 | SET + 32 B |
| 11 | 0xa040822c | CONNECTION_NO7 proxy | virtual record 0x32, len 128, **offset 0xD6=214** [D 0xa0408288] | 0x81 | SET + 128 B |
| 12 | 0xa04082e8 | CONNECTION_NO8 proxy port | virtual record 0x32, len 5, **offset 0x157=343** [D 0xa0408338] | 0x81 | SET + 5 B |
| 13 | 0xa0408394 | CONNECTION_NO9 conn type | virtual record 0x32, len 3, **offset 0x15D=349** [D 0xa04083ec `add r1,r8,0x15c`] | 0x81 | SET + 3 B |
| 14 | 0xa0408448 | CONNECTION_NO10 PAC host (= ConnSrv server host) | coding **0x64** (sl from head, [D 0xa0408490 `str sl,[sp,0x80]`]), 128 B | 0x81 | SET + 128 B |
| 15 | 0xa0408634 | CONNECTION_NO11 Ecall number | coding **0x200** [D 0xa0408674], 20 B | 0x81 | SET + 20 B |
| 16 | 0xa04086d0 | CONNECTION_NO12 Bcall number | coding **0x201** (`orr r0,r8,r8,lsl 9`, [D 0xa0408710]), 20 B | 0x81 | SET + 20 B |
| 17 | 0xa04088d0 | CONNECTION_NO13 | virtual record 0x32, len 1, **offset 0x20C** [D 0xa0408928] | 0x81 | SET + 1 B |
| 18 | 0xa0408968 | CONNECTION_NO14 | virtual record 0x32, len 1, **offset 0x20E** [D 0xa04089b8] | 0x81 | SET + 1 B |
| 19 | 0xa04089c8 | CONNECTION_NO15 | virtual record 0x32, len 1, **offset 0x210** [D 0xa0408a20] | 0x81 | SET + 1 B |
| 21 | 0xa0408a4c | audio / unit / call | coding **0x1F9** AUDIO_MODE → acc[1:2]; **0x1FA** UNIT_MODE → acc bit0; **0x1FB** TEL_NUMBER → 15 B raw copy (no BCD; 0xa02421e8 = word memcpy) to data[1..15]; **0x1FC** CALL_SWITCH → second acc byte bit0 [D 0xa0408a64-0xa0408c68] | **130** (0x82, 0xa0408c90) | data[0]=(unit&1)·((audio&3)<<1), data[1..15]=tel number, data[16..128]=spaces (memset 0x71×0x20 @0xa0408bec), data[129]=call switch [D 0xa0408c78-0xa0408c90] |
| 23 | 0xa0408e28 | GSM radio | BER = const 0; tel antenna level = 0xa03e7198([r4+0x188]); signal quality = 0xa04178b0([r4+0x188]) [D 0xa0408e2c-0xa0408e44] | 3 (0xa0408e90) | data[0]=BER, data[1]=ant level, data[2]=signal quality [D 0xa0408e84]; send r3=10 direct |
| 25 | 0xa0408e98 | System ID | virtual: id **0x57** len 5 → data[0..4]; data[5]=**1** (0xa0408edc); id **0x51** len 3 → data[6..8]; id **0x4E** len 5 → data[9..13]; data[14]=0xa03eeed0(), data[15]=0xa03eeefc(); data[16..22]=0; data[23]=0x80 [D 0xa0408eb0-0xa0408f98] | 24 (fp, 0xa0408f94) | 24 B record; send 31 |
| 26 | 0xa0408fa0 | Parts No after Configuration | virtual id **0x42** len 24 → data[0..23] [D 0xa0408fb8-0xa0408fcc] | 24 (0xa0408fe8) | 24 B; trace "…read succeed. Size: %d" |
| 27 | 0xa0409144 | Supported Read LID | **fixed bytes, no source read**: 0xB2, 0x81, 0xFF, 0x9C [D 0xa040914c-0xa0409170] | 4 (0xa040916c) | data= B2 81 FF 9C (bitmap of supported ids?) [I] |
| 28 | 0xa040918c | VIN | virtual id **0x29** len **0x13=19** → data[0..18] [D 0xa04091a4-0xa04091bc] | 19 (0x13, 0xa04091dc) | 19 B (17-char VIN + 2 trailing bytes from the provider [?]); fail → empty reply |

Connection notes [D/I]:
- SET is **hardcoded 1** in every connection case (`mov r8,1` at each case head: 0xa0407a58,
  0xa0407b18, …, 0xa04089c8); factory 0xa0419e50(this,1) = 0x32 always [D]. So reads only return
  the SET-1 provisioning set — exactly the one a replacement TCU needs.
- Two backing stores, matching the write side: SET-1 fields with a coding counterpart are read
  from the coding item (0x62/0x63/0x61/0x19A/0x19B/0x64/0x200/0x201); NO1/NO7/NO8/NO9/NO13/14/15
  are read from the connection-data record via vtable+0x90 with a byte **offset** stack arg.
  Offsets are mutually consistent with 1 indicator byte before each field:
  NO1@0(32) NO2@33 NO3@66 NO4@99(48) NO5@148 NO6@181 NO7@214(128) NO8@343(5) NO9@349(3)
  NO10@353(128) NO11@482(20) NO12@503(20) NO13@524 NO14@526 NO15@528 [I from 0xD6/0x157/0x15D/0x20C/0x20E/0x210].
- Len byte for **all** connection reads = **0x81** constant (0xa04082d8/0xa0407d30/0xa0407ebc/
  0xa04087a4 — `strb r7,[sp,0x10e]`, r7=0x81 from the head). 0x81 mirrors the write request's
  msg[5]=0x81 marker (0x80 flag + SET 1), **not** the field length; wire send = 0x81+7 = 136 B =
  header + SET byte + 128 B (field bytes + space padding from the head memset) [D/I].

## 4. UDS mapping (for reading a stock TCU over CAN)
UDS side per NOTES §13 (TCU-configurator profile): CAN 0x746 → 0x783, session `10 C0`,
read `21 <cfgId>` (upstream CAN.md), write `3B <cfgId> 01 <data>`. The S12 converts UDS cfgId ⇄ IPC diag id;
established: cfgId = CONNECTION_NO + 0xF and **write id = cfgId − 0xA**. Read ids decoded here:

| UDS cfgId | item | IPC **write** id (=cfgId−0xA) | IPC **read** id (this doc) | coding item(s) | field len |
|---|---|---|---|---|---|
| 0x0B? [?] | USER_COLLATION | 1 | 1 | — (virtual 0x27/0x5B/0x5A + SIM/MSN) | 100 |
| 0x0E | ECU_CONFIGURATION | 4 | 3 | 0x1F5/0x1F6/0x1F7 | 2 |
| 0x0F | ACTIVATION | 5 | 4 | 0x1F8 | 1 |
| 0x10 | CONNECTION_NO1 | 6 | 5 | — (record 0x32@0) | 32 |
| 0x11 | NO2 user | 7 | 6 | 0x62 | 32 |
| 0x12 | NO3 password | 8 | 7 | 0x63 | 32 |
| 0x13 | NO4 APN | 9 | 8 | 0x61 | 48 |
| 0x14 | NO5 DNS1 | 10 | 9 | 0x19A | 32 |
| 0x15 | NO6 DNS2 | 11 | 10 | 0x19B | 32 |
| 0x16 | NO7 proxy host | 12 | 11 | — (record 0x32@214) | 128 |
| 0x17 | NO8 proxy port | 13 | 12 | — (record 0x32@343) | 5 |
| 0x18 | NO9 APN type | 14 | 13 | — (record 0x32@349) | 3 |
| 0x19 | NO10 server host | 15 | 14 | **0x64** (server host used by ConnSrv) | 128 |
| 0x1A | NO11 e-call no. | 16 | 15 | 0x200 | 20 |
| 0x1B | NO12 b-call no. | 17 | 16 | 0x201 | 20 |
| 0x1C..0x1E? | NO13/14/15 flags | 18..20 | 17..19 | 0x20C/0x20E/0x210 (write) | 1 |
| 0x1F | audio/unit/call | 22 | 21 | 0x1F9/0x1FA/0x1FB/0x1FC | 130 |
| 0x25 | Parts Number | 27 | 26 | — (virtual 0x42) | 24 |
| 0x26 | VIN | 28 | **28** | — (virtual 0x29) | 19 |
| — | System ID | (none) | 25 | — (virtual 0x57/0x51/0x4E) | 24 |
| — | Supported Read LID | (none) | 27 | — (fixed B2 81 FF 9C) | 4 |
| — | GSM radio status | (none) | 23 | — | 3 |

Caveat [I/]: the read ids are one less than the write ids for 3..21/26 (the two switches are
independent tables); VIN keeps 28 on both. How the S12 maps a UDS read to the IPC get id is in
the S12 firmware (not available) — the UDS cfgId column for reads is therefore *probable*, not
proven. Practical route for Chlorophyll: speak UDS to the S12 (proven cfgId↔write mapping) and
use this table only to interpret the S12's own readbacks; or drive the baseband IPC directly
with the read ids above.

## 5. Differences from the write path (0xA0409284)
- Read switch ids ≠ write ids: read 3/4/5..19/21/26 = write 4/5/6..20/22/27 (off by one);
  USER_COLLATION 1 and VIN 28 identical; read-only extras 23, 25, 27; write rejects what read
  serves (3, 21, 23..26) and vice versa (read rejects 2, 20, 22, 24) [D both tables — write side
  confirmed against out/ipc_set_cases.tsv: cases 3/21/23/24/25/26 → "Invalid Diag message",
  4=ECU_CONFIGURATION, 5=ACTIVATION, 6..20=CONNECTION_NO1..15, 22=audio, 27=Parts, 28=VIN +
  "Supported Write LID read succeed. DATA_A %x…" (read case 27 is its counterpart)].
- Response opcode 0x81 vs write 0x82; read carries a **status byte** (0x00 ok / 0x80 read-failed /
  0x09 invalid) where the write response byte is always the 0x80 marker [D].
- Reads never take msg[5]/msg[6] input; connection reads hardcode SET 1, while writes take SET
  from msg[6] and only SET 1 updates coding items [D].
- Write path stores via CodingItem setValue (0xA04388D8) + coding session; read path uses two
  accessor classes (0xa0390ed8/0xa03ab6b0/0xa0390ef4 and 0xa03458d0/0xa03d6bd4/0xa03d6ba0) and
  plain getCodingItem — no coding session [D].
- Same quirk on both sides: the 2 leading bytes of the send buffer are never initialized [D].

## 6. Open items
- Exact S12↔UDS read conversion (which cfgId the S12 sends as which IPC get id) — needs the S12
  image or a live trace [?].
- Whether read case 27 (Supported Read LID, fixed B2 81 FF 9C) mirrors write case 28's
  "Supported Write LID" data (same B2/81/FF/9C pattern expected) [?].
- Semantics of the two uninitialized leading frame bytes (sender-filled opcode/seq?) [?].
- Identity of the virtual provider behind [r4+0x17C]/vtable+0x90 (class not named; item id
  catalogue 0x27/0x29/0x42/0x4E/0x51/0x57/0x5A/0x5B + record 0x32) [? — addresses only].
- VIN read length 19 vs the 17-char VIN (2 trailing provider bytes; content not sampled here —
  the image's data zone was off-limits) [?].
- 0xa03eeed0 / 0xa03eeefc (System ID bytes 14/15 — likely version/counters) not decompiled [?].
- Case 1 status counts only NAVI_ID + ECU-serial successes (0xa040714c/0xa04071e8/0xa0407494) —
  DCM-prefix/SIM/MSN failures don't affect it; verify against a real unit [D/I].

## 7. Evidence index
- Function + switch: 0xa0407014 (entry), 0xa0407084 (dispatch), 0xa040708C (29-entry table),
  0xa0409208 (invalid path), 0xa04091f4 (ipc_send), 0xa0407b08 (len+7), 0xa0407634 (return).
- Dispatcher/acceptance: 0xa0419efc; SET factory 0xa0419e50; virtual read vtable+0x90 on [r4+0x17C]
  (case sites 0xa0407134, 0xa0407194, 0xa04071e0, 0xa0407ad0, 0xa04082a4, 0xa0408364, 0xa0408a3c,
  0xa0408ec8, 0xa0408f10, 0xa0408f4c, 0xa0408fcc, 0xa04091bc).
- Coding lookups: 0xa03bec0c call sites per case (see out/specs/ipc_read_cases.tsv);
  coding ids 0x1F5/0x1F6/0x1F7 @0xa0407648/0xa04076c0/0xa0407740; 0x1F8 @0xa0407998;
  0x62 @0xa0407b58; 0x61 @0xa0407e1c; 0x64 @0xa0408490; 0x200 @0xa0408674; 0x201 @0xa0408710;
  0x1F9/0x1FA/0x1FB/0x1FC @0xa0408a64/0xa0408af0/0xa0408b68/0xa0408bf8.
- Strings (verbatim, from the listing): "IPC getRequestMessage id%d" @0xa040723c;
  "Invalid Diag message" @0xa040926c; "IPC_DIAG_ID_USER_COLLATION NAVI_ID Read Succeed"
  @0xa0407258; "IPC_DIAG_ID_USER_COLLATION SIM_ID Read Fail(SimManagementSrv::RETRY_LATER)!"
  @0xa0502f88 (literal @0xa0407364); "Supported Read LID read succeed. DATA_A %x, DATA_B %x,
  DATA_C %x, DATA_D %x" @0xa0503070 (literal @0xa0409228); "IPC_DIAG_ID_VIN Read Succeed"
  @0xa040922c; "IPC_DIAG_ID_VIN Read Failed!" @0xa040924c; "Connection data is read." @0xa0407ecc;
  "Connection data read failed!" @0xa0407c7c; "char_num is %d " @0xa0407c6c;
  "maxConnectionDataLength is %d " @0xa0407c2c; "connectIndicatorLength is %d " @0xa0407c4c.
- Full case/target/strings/calls table: `out/specs/ipc_read_cases.tsv`; raw listing:
  `out/specs/ipc_read_asm.txt` (r2 5.9.8, `-a arm -b 32 -m 0xA0000000`, pD 0x2270 @0xa0407014).

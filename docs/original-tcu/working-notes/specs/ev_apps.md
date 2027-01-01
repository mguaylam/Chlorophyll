# EV application layer and server message bodies — Nissan Leaf TCU SW 06.42R

Status: complete draft (2026-12-29). Every claim carries an evidence marker:
[D] = read directly in pseudocode/disassembly (function address given),
[I] = inferred (source stated), [?] = not determined.

## 1 Summary

The EV apps (Rhapsody C++, `rhapsody/model/Svt/Target/Ev*.cpp`) turn two inputs
into ACP/GDC packets sent over TCP to the telematics server:

- **EvcSrv** — the store of vehicle signals the S12 companion MCU pushes over
  the IPC UART (catalogue in NOTES §4; each handler validates, stores and fires
  an event at `EvcSrv+0x90`).
- **Server type-2 responses** — the answers to the TCU's INIT packets; they
  carry the remote commands (charge status / start charge / A/C on / A/C off /
  config).

Every server-bound report (the apps call it an **RFN message**) is one AcpMsg
object embedded in `EvAcpHandler` at `+0x670`, filled from fixed blocks:
identity/vehicle-descriptor, destination, source, navi position, time stamp,
authentication, **mileage block**, **application block** (which command/result
this packet reports), **EV block** (13 bytes of packed EV telemetry copied from
EvcSrv). Assembly: `EvAcpHandler` fill `0xA02F4814` (EvcSrv→Evcan copy) +
`0xA02A6054` (whole-message serializer, inlines `fillEvcan` `0xA02D1900`,
`fillApplicationInfo` `0xA02D1794`, mileage `0xA02D15EC`, header `0xA02D2128`).
The reverse direction exists too: incoming messages are parsed into the same
block structs by `0xA02A60A4` (parseEvcan `0xA02D18E8` fills `+0x1DC..0x205`),
confirming the struct layout from both sides.

## 2 Apps overview

| App | Code region | Role | Body type |
|---|---|---|---|
| EvApp | 0xA026F50C…, 0xA029CBF8… | orchestrator: parses server type-2 responses (0xA0270048), dispatches commands, owns logon ("send auth message"), waits for app results, sends its own RFN with body type from its member `+0x56` (0xA029CBF8 reads it) | 0x27 logon |
| EvChargeStatusApp | 0xA0270C4C, 0xA0270DBC | charge-status command: activate EV-CAN, wait signals, report | 0x28 [D: 0xA02F4874(msg,0x28)] |
| EvPluginRmdApp | 0xA02715CC…, 0xA02F4CAC…, 0xA02CBAAC | parked plug-in reminder, NVM-persisted timer | 0x29 [D: mov r1,#0x29 @0xA02CBAEC] |
| EvStopRmdApp | 0xA0270880…, 0xA02F4B54…, 0xA02CB434 | parked charge-stop reminder | 0x2A [D: mov r1,#0x2a @0xA02CB474] |
| EvChargeApp | 0xA026E9CC…, 0xA02CAC88…, 0xA02CA6E0 | remote start charge | 0x2B [D: mov r1,#0x2b @0xA02CA720] |
| EvAcApp | 0xA02CC304…, 0xA02CD3AC… | remote A/C on/off | 0x2C [D: 0xA02CC35C] |
| EvConfigApp / EvConfigChangeApp | 0xA026E78C… | carrier-parameter change/confirm cycle | 0x2D/0x2E [I: "Construct config change/confirm reply message" 0xA026E33C/0xA026E424] |
| EvBatteryHeat | 0xA029AAF4…, 0xA02CA174… | battery-heater start/stop report | 0x2F [D: 0xA02CA174] |
| EvAcpHandler | 0xA02F2AC0 (dumper), 0xA02F4668 (mileage) | message object + "print message" dumper + mileage source | — |

Common helpers: CAN activation `send can active to S12` 0xA02F502C /
`send can inactive to S12` 0xA02CC214 (IPC type-4 op 0x85, "requestCanAction()
send via IPC, actionType is %d" 0xA02EE118 / "sendMessage failed"); validity
checks `all signals received` 0xA02F2A90 (flags EvcSrv+0x73..0x87 all set) and
`all signals valid` 0xA02C96B8 (range checks below).

## 3 Body catalogue (server-bound packets)

### 3.1 Packet frame [D: 0xA02D2128 fillHeader, 0xA02D2000 calcMsgLength]

`[0]=packet type (1 INIT / 3 DATA / 5 CONFIG) · [1]=vehicle descriptor
(flag<<7 | model<<4 | base) = 0x92 on AZE0 · [2..3]=total length BE`.
Then blocks in calcMsgLength order, each `[len byte][data…]`:
vehicle descriptor (VIN 17, TCU-ID, MSN, unit-id, ICCID, SW version → wire
bytes 4..99), destination (+0xBC), source (+0xD0), navi position (10 B, wire
102..111), time stamp, authentication (36 B `20 22 50 <user> 50 <pwd>` —
OpenCARWINGS reads 119..152), **mileage** (+0x208), **application** (+0x1C4),
**EV** (+0x1DC). Body type byte at wire offset 100 = `msg+0x591`
(setter 0xA02F4874, called per report).

### 3.2 Mileage block (wire bytes 153..157) [D: 0xA02D15EC]

`[len][mileage_acon BE u16][mileage_acoff BE u16]`.
Values from EvAcpHandler 0xA02F4668 ("EvAcpHandler: EVCAN, acon: %d, acoff: %d"
/ "mileage value from EVCAN…"): EvcSrv `ave ele cmp ac ON` (+0x6E) and
`ac OFF` (+0x6C) when both < literal `g_a02F4794` = **0x3FF** (read @0xA02F4794:
`ff 03 00 00`), else ITM-sourced (object at `+0x8A4` or vtable getter, flagged
by `+0x58`), accepted while < 0x400, else "invalid mileage value from ITM"
(sent as-is).

### 3.3 Application block (wire bytes 158..160) [D: 0xA02D1794 + disasm]

`[len=2][packed1][packed2]`. Packed1 = `charge_request_result` (b0-1) |
`charge_stop`<<2 (b2-3) | `not_plugin_alert`<<4 (b4-5) | `error_notification`<<5
(b5-7). Packed2 = `bat_heat_start_stop`<<2 (b2-3) | `pri_ac_stop_result`<<4
(b4-5) | `pri_ac_request_result`<<6 (b6-7). Only the final `&0xFF` clamp exists
(no per-field mask), so the convention must be: not_plugin_alert ∈ {0,1},
error_notification ∈ {0..3}, result fields ≤ 3. Setter
`setApplicationInfo` 0xA02F3878 writes error_notification (0xA02FC884),
not_plugin_alert (0xA02FC88C), charge_stop (0xA02FC87C),
charge_request_result (0xA02FC874), pri_ac_request_result (0xA02FC894),
pri_ac_stop_result (0xA02FC89C) and stashes a 7th value at `msg+0x844`.

`error_notification` values [D: 0xA0270DBC, 0xA02CC35C, 0xA02CA174]:
0 = none, 1 = "evcan error" (EVCAN signals not valid), 2 = "usb error",
3 = "dcm error". `charge_stop`: 1 = "normal charge stop", 2 = "quick charge
stop" [D: 0xA0270880]. Other result fields are small enums; 1 is used for the
"it worked" path in EvChargeApp (0xA026EC08 stores `v8`=1 on the quick-history
path) — exact value table [?].

### 3.4 EV block — see §5 (definitive).

### 3.5 Event → report table

| # | Trigger | Producer app | Body | Named field(s) set | Evidence |
|---|---|---|---|---|---|
| 1 | Wake (SMS) + connect; no command | EvApp "send auth message" | type-1, 0x27 | — (no app/EV payload values observed) | [I: traces 0xA026FFF0, builder 0xA029CBF8] |
| 2 | Server command (dest 0x28, cmd 1) | EvChargeStatusApp | 0x28 | — (status report) | [D: 0xA0270C4C] |
| 3 | Plug removed while parked in reminder window (`fnchgok`=evsest2 → 0) | EvPluginRmdApp "fnchgok is 0, send RFN message" 0xA029ED10 | 0x29 [D: 0xA02CBAEC] | not_plugin_alert | [D] |
| 4 | Charge stop while parked (chgSta 1→3 or 2→3), service enabled | EvStopRmdApp 0xA0270880 | 0x2A [D: 0xA02CB474] | charge_stop = 1 (normal) / 2 (quick) | [D] |
| 5 | Server command (dest 0x2B, cmd 2) → charge actually starts (chgSta 0→1/2) | EvChargeApp 0xA026EC08 | 0x2B [D: 0xA02CA720] | charge_request_result | [D] |
| 6 | Server command (dest 0x2C, cmd 3) → priAcDcm 0→1 | EvAcApp | 0x2C | pri_ac_request_result | [D: 0xA02CC35C "Send PRI-A/C setting RFN message"] |
| 7 | Server command (dest 0x2C, cmd 4) → priAcDcm 1→0 (or "already stop") | EvAcApp | 0x2C | pri_ac_stop_result | [D: 0xA02CD3AC → 0xA02CC35C(arg≠3) "Send PRI-A/C stop RFN message"] |
| 8 | Server config cycle (type 4 dest 0x2D change / 0x2E confirm) | EvConfigChangeApp | 0x2D / 0x2E | — | [D traces 0xA026E33C/0xA026E424; body types I] |
| 9 | Battery-heater start/stop executed (heatingStartStopExist bit2 = feature present; request bits 0/1) | EvBatteryHeat 0xA02CA174 | 0x2F | bat_heat_start_stop | [D] |

Every RFN of type 3 also carries the fresh mileage + EV blocks (fill is
unconditional), so each report doubles as a telemetry refresh — matching the
server-side expectation that result packets update SOC/GIDs/GPS.

## 4 Remote command path

### 4.1 Receiving the command [D: 0xA0270048 (EvApp) + disasm 0xA027014C]

The 8-byte type-2 response is copied to `this+0x57..0x5E`:
`b0 & 0x1F` = message type ("received message type: %d") — 2 = command,
4 = config request, 6 = notification; `b2..b3` BE = length, must be 8
("message length is invalid"); `b4` = destination (0x27 = "desination is
common" → ignored); `b7` = command byte: **bit 7 must be 1** (`lsrs r1,r0,7`;
`beq` → trace "authentication result: NG" and no command) and
`command = (b7 >> 4) & 7`. Then event `0xA027A2F8` is dispatched with
(dest, command) and the EvApp state machine starts the matching app
("EvApp: destination: %d, commnad: %d" 0xA0270274; "other app is running,
wait" 0xA026FB10).
**Consequence for a replacement server: send `0x80 | (command<<4)` in byte 7.
OpenCARWINGS' `(failure<<7)|(command<<4)` is inverted w.r.t. this firmware** —
with failure=0 the real TCU refuses the command (prints auth NG), and with the
no-command response (`02 00 00 08 28 02 00 90`) it would treat it as a valid
command 1. [D vs. docs/original-tcu/protocol-server.md]

Known pairs (server doc + app traces): `(0x28,1)` charge status,
`(0x2B,2)` start charge, `(0x2C,3)` A/C on, `(0x2C,4)` A/C off.

### 4.2 IPC to the S12 [D]

App-level frame `[b0][b1][op][seq][value…]` (`msg[2]`=op, `msg[3]`=seq from
rolling counter 0xA03BF024, `msg[4]`=value), transport `ipc_send` 0xA038E90C
(refuses unless `link_state@0xD8==8`, MDF framing + additive checksum).

| Op | Service | Sender | Value semantics |
|---|---|---|---|
| 0x82 charge request | type 2 (EVCAN cmd channel) | 0xA02C964C(obj, v) | 1 = request charge start, 0 = no_request (cancel pulse after confirmation) [D disasm + call sites: 3×0, 1×1 at 0xA02CACF8] |
| 0x83 DCM_PRI_ACON | type 2 | 0xA02C97A8(obj, v) | 0 = no_request, 1 = request (A/C on) [0xA02CD5C8], 2 = stop [traces "set DCM_PRI_ACON to 2 (stop)" 0xA02A0C10] |
| 0x18 ev_heat_start_stop | type 2 | 0xA04327F8 ("send ev_heat_start_stop with value: %d") | battery heater start/stop [D; caller indirect] |
| 0x85 requestCanAction | type 4 | 0xA02F502C active / 0xA02CC214 inactive / 0xA0270B08 (ChargeStatusApp inactive) | activate/deactivate EV-CAN before/after parked work; success stored at `ipc+0x6E` |

### 4.3 Execution and confirmation per command

**Start charge (cmd 2)** — EvChargeApp: "Simu: remote charge service start";
send `0x82=1`; wait for `chgSta` event. Handler 0xA026EC08:
"charge status changes from %d to %d"; 0→1 = normal charge (history set), 1→2 /
new=2 = quick charge ("set charge history to QUICK_CHARGE"); when in the
"waiting charge start" state (`+0xB4 == 0x10`): "charge start", store result,
"set charge request to no_request" → `0x82=0`, notify done; else trace
"normal charge, but timeout". Cancel path 0xA026E9CC / 0xA02CAAE8 send
`0x82=0`. **"charging" = chgSta 1 (normal) or 2 (quick); "finished" = 3.** [D]

**A/C on (cmd 3)** — EvAcApp: "PRE-A/C start service request" → activate
EVCAN (0x85 active) → wait "all Evcan signals valid" → "set DCM_PRI_ACON to 1
(request)" 0xA02CD5C8 → wait `priAcDcm` transition 0→1 ("PRI-A/C start (0-1)"
0xA02CC938; "PRI-A/C start (0-1), but timeout" 0xA02CC998 on failure) →
"set DCM_PRI_ACON to 0 (no_request)" → RFN 0x2C. **"A/C on" = priAcDcm == 1.** [D]

**A/C off (cmd 4)** — "PRI-A/C stop service request" → `0x83=2 (stop)` (or 0):
handler 0xA02CD3AC sends `0x83=0` then checks result flags; outcomes "PRI-A/C
stop (1-0), stop success" 0xA029FDA8 / "PRI-A/C stop result: fail" 0xA02A08A0 /
"PRI-A/C stop result: already stop" 0xA02A0BD8 (priAcDcm already 0) → RFN 0x2C
with pri_ac_stop_result. **"A/C off" = priAcDcm == 0.** [D]

**Charge status (cmd 1)** — EvChargeStatusApp: activate EVCAN, wait signals
received (0xA02F2A90) then valid (0xA02C96B8), build+send 0x28, trace
"result of sending RFN: %d", "delay" **2000 ms** (0x7D0, sub 0xA0271110),
"check CAN state" 0xA0271308, deactivate EVCAN. [D]

**Signal-wait supervision** — EvApp wait states use a **3000 ms** timer
(literal `g_a026F5C0` = 0xBB8, sub 0xA026F33C; on expiry "not all Evcan
signals are valid, but timeout" 0xA029CD68). EvChargeApp has a 1000 ms
(0x3E8) state timer 0xA026EAC8; EvAcApp traces "wait one second...".
Per-app "start ac timer"/"stop ac timer"/"charge timer" values are runtime
bytes set through diag/test setters ("Set start ac timer" 0xA04324BC,
"Set charge timer" 0xA04323EC) — production value source [?].

### 4.4 Signal-validity ranges [D: 0xA02C96B8]

acExpectSum ≤ 0x1E · acvoljudg ≤ 2 · chgSta ≤ 3 · chargeTime100v/200v/6kw
≤ 0x7FE · lbCapr ≤ 0x12C · lbFullcap ≤ 0x32 · lbSoc ≤ 0x3E8 · lbSoh ≤ 0x64 ·
priAcDcm ≤ 1 · qccondet ≤ 1 · vcmShift ≤ 3 · vcmStatus ∈ {0,2} · evsest2 ≤ 1 ·
realCapSeg ≤ 0x1F and ≠ 0 · fullCapSeg ≤ 0x1F · chargeOption ≤ 1 ·
heatingStartStopExist ≤ 7 · at least one of ave-ele-cmp-AC-ON/OFF < literal
`g_a02C97A4` = 0x3FF (read @0xA02C97A4). All-received = flags
`EvcSrv+0x73..0x87` all non-zero [D: 0xA02F2A90].

## 5 EV block bit layout (DEFINITIVE) [D]

Source chain: EvcSrv (S12 store) → `EvAcpHandler` fill 0xA02F4814 (copy into
`msg+0x1DC` "Evcan" struct) → mask pass 0xA02FC6D4 → pack 0xA02D1900
(`fillEvcan`, verified against ARM disassembly 0xA02D1938-0xA02D19D4; NOTE the
earlier NOTES §8 claim `(u16&0xF800)>>11` is wrong — the code is
`bic r0,#0xF800; lsr #3` = bits 3..10).
Evcan struct offsets: +0x10 AcExpectSum u8, +0x11 Acvoljudg u8, +0x12
Charge_option_6kw u8, +0x14 ChargeTime100v u16, +0x16 ChargeTime200v u16,
+0x18 Charge_time_200v6kw u16, +0x1A ChgSta u8, +0x1B fnchgok u8 (=evsest2),
+0x1C fullCapSeg u8, +0x1D Heat_start_stop_exist u8, +0x1E LbCapr u16,
+0x20 LbFullcap u16, +0x22 LbSoc u16, +0x24 LbSoh u8, +0x25 PriAcDcm u8,
+0x26 Qccondet u8, +0x27 realCapSeg u8, +0x28 VcmShift u8, +0x29 VcmStatus u8
(getters 0xA02FC7BC-0xA02FC84C, dumper names 0xA02F3630-0xA02F3850).

Wire: 14 bytes `body[8]=len` (u16@evcan+8 & 0xFF; runtime field, 13 data bytes
follow — NOTES §8 capture shows 0x0D [? preset source]) then 13 data bytes
`body[9]..body[21]`.
Pre-pack masks (0xA02FC6D4): charge times &0x7FF, LbCapr/LbSoc/LbFullcap
&0x3FF, LbSoh &0x7F, AcExpectSum/realCapSeg/fullCapSeg &0x1F, ChgSta/VcmShift/
VcmStatus &3, Acvoljudg &3, fnchgok/PriAcDcm/Qccondet/ChargeOption &1,
Heat_start_stop_exist &7.

| Byte | Bits | Field (Evcan off) | Source EvcSrv off (IPC id) | Meaning / unit |
|---|---|---|---|---|
| body[9] | 7-6 | ChgSta (+0x1A) | +0x5E (0x01) | 0 none · 1 normal charging · 2 quick charging · 3 finished |
| body[9] | 5-4 | VcmStatus (+0x29) | +0x8A (0x02) | 0 off · 2 ready/ignition-on (bit5 = "ignition") |
| body[9] | 3-2 | VcmShift (+0x28) | +0x89 (0x07) | 0 P · 1 R · 2 N · 3 D |
| body[9] | 1 | PriAcDcm (+0x25) | +0x70 (0x03) | remote A/C state (1 = on) |
| body[9] | 0 | fnchgok (+0x1B) | +0x5F (0x0F) evsest2 | plug/EVSE connected (1 = plugged) |
| body[10] | 7-0 | ChargeTime200v bits 10..3 | +0x5A (0x08) | minutes to full (200 V); 0x7FF = n/a |
| body[11] | 7-5 | ChargeTime200v bits 2..0 | +0x5A | cont. |
| body[11] | 4-0 | ChargeTime100v bits 10..6 | +0x58 (0x09) | minutes to full (100 V); 0x7FF = n/a |
| body[12] | 7-2 | ChargeTime100v bits 5..0 | +0x58 | cont. |
| body[12] | 1-0 | LbFullcap bits 9..8 | **constant 0** (0xA0321AA8(msg,0)) | — |
| body[13] | 7-0 | LbFullcap bits 7..0 | **constant 0** | full-capacity GIDs never sent by this TCU |
| body[14] | 7-0 | LbCapr bits 9..2 | +0x64 (0x0B) | GIDs remaining (×80 Wh); 0x3FF = n/a |
| body[15] | 7-6 | LbCapr bits 1..0 | +0x64 | cont. |
| body[15] | 5-0 | LbSoh bits 6..1 | +0x6A (0x0D) | SOH %, 7 bits; 0x7F = n/a |
| body[16] | 7 | LbSoh bit 0 | +0x6A | cont. |
| body[16] | 6-0 | LbSoc bits 9..3 | +0x68 (0x0E) | SOC, 10 bits, unit 0.1 % (raw ≤ 1000) |
| body[17] | 7-5 | LbSoc bits 2..0 | +0x68 | cont. |
| body[17] | 4-3 | Acvoljudg (+0x11) | +0x55 (0x10) | 0 none · 1 = 100 V · 2 = 200 V |
| body[17] | 2 | Qccondet (+0x26) | +0x71 (0x11) | quick-charger connected |
| body[18] | 7-3 | AcExpectSum bits 4..0 | +0x54 (0x0A) | expected A/C consumption (≤30) |
| body[18] | 2-0 | realCapSeg bits 4..2 | +0x72 (0x12) | remaining capacity bars (≤31, ≠0) |
| body[19] | 7-6 | realCapSeg bits 1..0 | +0x72 | cont. |
| body[19] | 5-1 | fullCapSeg (+0x1C) | +0x60 (0x13) | full-capacity bars (≤31) |
| body[19] | 0 | — (0) | | |
| body[20] | 7-0 | ChargeTime200v6kw bits 10..3 | +0x5C (0x16) | minutes to full @ 6 kW; 0x7FF = n/a |
| body[21] | 7-5 | ChargeTime200v6kw bits 2..0 | +0x5C | cont. |
| body[21] | 4 | Charge_option_6kw (+0x12) | +0x56 (0x17) | 6 kW OBC fitted |
| body[21] | 3-1 | Heat_start_stop_exist bits 2..0 | +0x62 (0x18) | **never filled on TX** (0xA02F4814 copies heatingStartStopExist to msg+0x869 instead); the field exists on the RX parse side (0xA02A60A4) → 0 in standard TX path |
| body[21] | 0 | — (0) | | |

Two 10-bit fields span bytes: LbCapr = body[14]<<2 | body[15]>>6;
LbSoc = body[16]<<3 | body[17]>>5. Charge times are 11-bit values stored
`high8 = v>>3` in one byte + `low3` in the next byte's top bits.
Exception: ChargeTime100v is split 5 + 6 (body[11] b4-0, body[12] b7-2)
[D: 0xA02D19B4, 0xA02D19EC].

`ave ele cmp ac ON/OFF` (+0x6E/+0x6C, IPC 0x15/0x14) do NOT go into the EV
block; they are the mileage block's acon/acoff (§3.2). `heatingExist`
(+0x61, IPC 0x1A) is not sent at all in this path.

## 6 Comparison with the open-source server parser

Against `tools/carwings/protocol.py` (`EvInfo.encode`, model of
opencarwings@3927dad `parse_evinfo`) and `docs/original-tcu/protocol-server.md`:

1. **GIDs** — identical packing (body[14] = gid>>2, body[15] bits 7-6 = gid&3).
   [D match]
2. **SOH** — identical (body[15] bits 5-0 = soh>>1, body[16] bit 7 = soh&1).
   [D match]
3. **SOC** — differs. Real TCU: 10-bit raw (0.1 % units, ≤1000) at body[16]
   bits 6-0 (high 7) + body[17] bits 7-5 (low 3). Model/OpenCARWINGS: 11-bit
   `soc*20` at body[16] bits 6-0 + body[17] bits 7-4. Net effect: OpenCARWINGS
   divides its 11-bit value by 20, so feeding the real 10-bit raw into the real
   layout yields ≈ the same percentage only if the parser's extra bit
   (body[17] bit 4 = **Acvoljudg bit 1** on the real TCU) is 0 — i.e. the real
   TCU leaks an A/C-voltage bit into OpenCARWINGS' SOC LSB, and the replacement
   must choose one convention deliberately.
4. **body[9] status byte** — real: bit0 plug (evsest2), bit1 A/C (PriAcDcm),
   bits 3-2 gear, bits 5-4 VcmStatus, bits 7-6 charge state. Parser reads bit0
   plugged, bit1 ac_on, bit5 ignition, bits 7-6 charge state — correct given
   valid VcmStatus ∈ {0,2} (bit5 = VcmStatus bit 1); **bit 4 (VcmStatus bit 0)
   and gear bits 3-2 are not modelled** by OpenCARWINGS.
5. **body[8] EV-block length byte** — real TCU: runtime field, 13 data bytes
   follow (capture value 0x0D per NOTES §8); model writes 0x0C. Parser treats
   it as informational — cosmetic only. Same class of difference at body[0]
   (mileage len: real 4 data bytes as BE u16 pairs at body[1..2]/[3..4]; model
   writes len 0x06 and only low bytes at body[2]/body[4] — equivalent while
   values ≤ 255).
6. **Fields the model leaves zero but the real TCU sends**: charge-time
   estimates body[10..13]/[20..21], qccondet body[17] bit 2, acvoljudg
   body[17] bits 4-3, AcExpectSum body[18] bits 7-3, capacity bars
   body[18]/[19], 6 kW flag body[21] bit 4. Conversely real TCU sends
   **body[13] and body[12] bits 1-0 = 0** (LbFullcap hard-coded 0).
7. **Auth block** — real TCU emits `20 22 50 … 50` tag/len bytes at 117..119
   and 136 (NOTES §8); model emits zeros (parser skips them — accepted).
8. **Command response direction** — firmware requires response byte 7 bit 7
   set (§4.1); OpenCARWINGS' failure-bit convention is inverted. A
   Chlorophyll server that copies OpenCARWINGS' responses verbatim will be
   refused by the real firmware (`authentication result: NG`).
9. Packet type byte is b0&0x1F on receive; length check = 8 for command
   responses — matches the modelled `02 00 00 08` prefix. [D]

## 7 Autonomous (parked) behaviours

**EvPluginRmdApp (0x29 plug-in / cp_remind)** [D traces + code 0xA02F4CAC,
0xA029ED10, 0xA02CBAAC…]
- Gated: "can not get svc from NVM" / "service is disabled/enabled" (NVM
  service flag), starts on "ACC off and IGN off, start service".
- Persists `{magic, rest_timer_count}` in NVM ("EvPluginRmdApp: data.magic %d,
  data.rest_timer_count %d" 0xA0506F3C): on restart, magic match resumes the
  stored remaining count as the timer; count 0 → no service; stopping clears
  it ("clear remain timer"). Units: minutes [I — PwrMgmt compares the same
  counter against `diff_min` 0xA028331C; +XNAD_EV_SVC range 0-1440].
- While the window is open it activates EVCAN ("EVCAN is not active, activate
  EVCAN"), then monitors fnchgok (evsest2): "fnchgok %d"; when it reads 0 →
  "fnchgok is 0, send RFN message" (0x29, not_plugin_alert) and deactivates;
  non-zero → "fnchgok is not 0, not send RFN message". Timeout path: "EVCAN is
  not active, timeout, service stopped". Errors: "USB error", "DCM error,
  service stop", "other app is running, wait...".

**EvStopRmdApp (0x2A charge_stop)** [D: 0xA0270880, 0xA02CB434/0xA02CB59C]
- Same NVM service gate + "ACC off and IGN off, start service"; "monitor
  start" → activates EVCAN → waits signals ("valid signal state/event") →
  subscribes chgSta. On chgSta 1→3: "normal charge stop" (result 1); 2→3:
  "quick charge stop" (result 2) → RFN 0x2A → "result of sending RFN: %d" →
  delay → CAN inactive. Stops on "ACC on (ignore IGN), stop service".

**Charge-status polling** — there is no periodic "give me EV data" IPC
opcode. The TCU activates the S12's CAN controller (0x85 active) whenever it
needs fresh signals (command execution or a parked reminder), the S12 then
pushes every signal change (NOTES §4 dispatcher 0xA03E74A0; CAN-status 0x7F
drives the "EV_CAN become active"/"EVCAN is active" transitions), and the TCU
deactivates after the report + 2 s delay. Periodic *server* reporting while
ignition-on/off is AcpEvHisReporter's job (coding 0x193/0x186/0x188), outside
this module. Type-2 "EVCAN command channel" opcodes seen: 0x82, 0x83, 0x18
(and the acknowledgement sender 0xA040CE40).

## 8 What the replacement must implement (checklist)

1. **Command ingestion**: accept `02 00 00 08 <dest> 02 00 <0x80|cmd<<4>`;
   execute only when byte7 bit7 = 1; route (0x28,1)→status report,
   (0x2B,2)→start charge, (0x2C,3)/(0x2C,4)→A/C on/off, (0x2E)→config reply;
   ignore dest 0x27 ("common").
2. **Reports**: type-3 packet = header + identity + GPS (103..118) + auth
   (119..152) + mileage(5) + application(3) + EV(14) blocks; body type at
   offset 100; descriptor 0x92.
3. **EV block encoder**: exactly the §5 table (13 bytes); set ChgSta/plug/A/C
   from own CAN decoding; LbFullcap = 0; heater bits 0 unless implementing 0x2F.
4. **Remote charge**: request → wait chgSta 1/2 (≤ ~3 s signal-valid window +
   car latency; keep a supervision timer of your own, factory value [?]) →
   send 0x2B with charge_request_result and a fresh EV block.
5. **Remote A/C**: on → wait priAcDcm==1; off → wait priAcDcm==0 (tolerate
   "already off"); send 0x2C with the matching result field.
6. **Parked reminders** (optional parity): NVM-persisted minute counter,
   activate CAN, watch evsest2 for unplug (0x29 not_plugin_alert) and chgSta
   →3 for charge-stop (0x2A charge_stop 1/2); abort on ACC/IGN on.
7. **error_notification** codes 1 evcan / 2 usb / 3 dcm on the same bodies.
8. Keep the wire quirks of §6 if the target server is OpenCARWINGS-compatible;
   otherwise prefer the firmware-true layout (10-bit SOC, 0x0D length byte,
   0x80 command flag).

## 9 Open items

- [?] Block length bytes (mileage/app/EV `u16@block+8`): runtime-set, preset
  source not located; capture says EV len 0x0D while 13 data bytes follow.
- [?] Exact enum values of charge_request_result / pri_ac_*_result /
  not_plugin_alert / bat_heat_start_stop beyond "1 = success path" and
  charge_stop ∈ {1,2}.
- [?] Supervision timer values for charge/A-C ("charge timer", "start ac
  timer") — runtime bytes set via test/diag setters; production origin
  (server payload? coding?) not traced.
- [?] Who calls `ev_heat_start_stop` IPC 0x18 (battery-heater request origin:
  server command vs S12) and whether 0x2F bodies fill EV byte body[21] bits
  3-1 from another path.
- [?] Logon (0x27) exact payload: whether mileage/app/EV blocks are sent
  empty (length 0) in INIT packets.
- [?] Config body types 0x2D/0x2E remain trace-level [I].

## 10 Evidence index (function → role)

| Address | Role |
|---|---|
| 0xA02D1900 | AcpMsg__fillEvcan — packs 13 EV bytes (+0x1DC block) |
| 0xA02FC6D4 | Evcan pre-pack mask pass |
| 0xA02FC7BC..0xA02FC84C | Evcan field getters (named by dumper) |
| 0xA0321A50..0xA0321AF0 | Evcan field setters (msg+0x1EC..0x205) |
| 0xA031D0C0..0xA031D158 | EvcSrv signal getters (+0x54..+0x8A) |
| 0xA02F4814 | EvAcpHandler: EvcSrv → msg copy (incl. LbFullcap=0) |
| 0xA02A6054 | whole-message serializer (header…EV block) |
| 0xA02A60A4 / 0xA02D18E8 | incoming-message parser / parseEvcan (same struct, RX side) |
| 0xA02D1794 | fillApplicationInfo (packed result bytes) |
| 0xA02F3878 | setApplicationInfo (6 named fields + msg+0x844) |
| 0xA02D15EC / 0xA02F4668 | mileage block pack / value selection (thr. 0x3FF/0x400) |
| 0xA02F2AC0 | "print message" dumper (field names in traces) |
| 0xA0270048 | EvApp: server type-2 response parse + command gate (bit7=1) |
| 0xA02C964C / 0xA02C97A8 / 0xA040CE40 | IPC type-2 senders 0x82 / 0x83 / acknowledgement |
| 0xA04327F8 | IPC 0x18 ev_heat_start_stop sender |
| 0xA02F502C / 0xA02CC214 / 0xA0270B08 | requestCanAction active/inactive |
| 0xA02F2A90 / 0xA02C96B8 | all-signals-received / all-signals-valid |
| 0xA026EC08 / 0xA026E9CC / 0xA02CAC88 / 0xA02CAAE8 | EvChargeApp chgSta handler, cancel, start, stop |
| 0xA02CA6E0 | EvChargeApp RFN builder (0x2B @0xA02CA720) |
| 0xA02CD5C8 / 0xA02CD3AC / 0xA02CC35C | EvAcApp on (0x83=1) / off / RFN 0x2C |
| 0xA0270C4C / 0xA0270DBC / 0xA0271110 / 0xA0271308 | EvChargeStatusApp RFN 0x28, error codes, 2 s delay, CAN check |
| 0xA0270880 / 0xA02CB434 | EvStopRmdApp chgSta →3 detection (results 1/2), RFN 0x2A |
| 0xA027164C / 0xA02F4CAC / 0xA02CB0C4 / 0xA02CBAAC | EvPluginRmdApp fnchgok, NVM timer persistence, RFN 0x29 |
| 0xA029AAF4 / 0xA02CA06C / 0xA02CA174 / 0xA02CA408 | EvBatteryHeat request bits, queue, RFN 0x2F, completion |
| 0xA026F33C / 0xA029CD68 | Evcan signal wait (3000 ms) + timeout path |
| 0xA029CBF8 | EvApp RFN builder (body type from +0x56) |

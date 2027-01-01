# Original TCU — EV applications and report bodies

What the stock TCU's EV applications (`EvApp`, `EvChargeStatusApp`,
`EvChargeApp`, `EvAcApp`, `EvPluginRmdApp`, `EvStopRmdApp`, `EvBatteryHeat`,
`EvConfigApp`) do: which vehicle event produces which server report, how a
remote command (start charging / climate on / climate off / charge status) is
executed against the car and confirmed, and the exact bit layout of the EV
telemetry block inside the type-3 DATA packet. It is the behavioural baseline
for the two halves Chlorophyll must re-implement: the report encoder checked
by [protocol-server.md](protocol-server.md), and the command/confirmation
loop whose vehicle side is specified in [evcan-telemetry.md](../evcan-telemetry.md).

> **Provenance.** Full-image decompilation of the public dump (see
> [stock-tcu-platform.md](stock-tcu-platform.md) and
> [reverse-engineering.md](reverse-engineering.md)), 2026-12-29, SW 06.42R,
> with targeted disassembly where the decompiler stops. `[VERIFIED: decomp
> @0x…]` = read in decompiled code, `[VERIFIED: disasm @0x…]` = read in raw
> ARM instructions (addresses are function entries). Short quoted strings are
> the firmware's own debug traces `[VERIFIED: firmware strings]`. Interpretations are
> `[TO CONFIRM: inference — …]`. No firmware bytes are redistributed here.

Related pages: [stock-tcu-platform.md](stock-tcu-platform.md) (platform and
module map) · [evcan-telemetry.md](../evcan-telemetry.md) (signal → CAN frame) ·
[protocol-server.md](protocol-server.md) (wire contract) ·
[stock-tcu-session.md](stock-tcu-session.md) (connection lifecycle) ·
[stock-tcu-sms.md](stock-tcu-sms.md) (wake-up SMS) ·
[stock-tcu-coding.md](stock-tcu-coding.md) (provisioning) ·
[stock-tcu-power-wake.md](stock-tcu-power-wake.md) (parked power states).

**In one paragraph.** Every server-bound EV report is one message object whose
blocks are copied from fixed stores: vehicle signals arrive from the S12
companion MCU (catalogue in [evcan-telemetry.md](../evcan-telemetry.md)) and are
copied into an "EVcan" struct, then bit-packed into a 13-byte EV block; the
command/result fields travel in a separate 2-byte "application" block; the
A/C-consumption estimates become a 4-byte "mileage" block. Remote commands
arrive as the server's answer to the logon packet; execution is always:
activate the S12's CAN controller, wait until the signal set is complete and
in range, send one IPC request opcode, wait for the confirming signal
transition, then report the result. Parked, two reminder apps watch for an
unplugged cable and for a finished charge. Three details matter for
interop: the server must set bit 7 of the command byte for the command to run
at all; the TCU sends SOC as a 10-bit 0.1 % value (not OpenCARWINGS' 11-bit
×20); and the full-capacity GID field is always sent as zero.

## 1. Apps overview

Each app is a Rhapsody state machine; the orchestrator is `EvApp`. Addresses
are module anchors `[VERIFIED: firmware strings — per-module trace layout]`,
behaviours are marked where stated.

| App | Anchor | Role | Report body |
|---|---|---|---|
| `EvApp` | 0xA026F50C | Parses the server's type-2 responses, dispatches commands to the apps, owns the logon/auth packet, forwards app results | 0x27 logon `[TO CONFIRM: inference — builder takes the body type from the app's own member]` |
| `EvChargeStatusApp` | 0xA0270C4C | Charge-status command: activate EV-CAN, wait for signals, report | 0x28 `[VERIFIED: decomp @0xA02F4874 — second arg 0x28]` |
| `EvPluginRmdApp` | 0xA0271730 | Parked plug-in reminder, NVM-persisted timer | 0x29 `[VERIFIED: disasm @0xA02CBAEC — mov r1,#0x29]` |
| `EvStopRmdApp` | 0xA02709AC | Parked charge-stop reminder | 0x2A `[VERIFIED: disasm @0xA02CB474 — mov r1,#0x2a]` |
| `EvChargeApp` | 0xA026EA90 | Remote start charge | 0x2B `[VERIFIED: disasm @0xA02CA720 — mov r1,#0x2b]` |
| `EvAcApp` | 0xA0271B78 | Remote A/C on / off | 0x2C `[VERIFIED: decomp @0xA02F4874 call site 0xA02CC35C]` |
| `EvConfigApp` / `EvConfigChangeApp` | 0xA026E78C | Carrier-parameter change/confirm cycle | 0x2D / 0x2E `[TO CONFIRM: inference — "Construct config change/confirm reply message" traces @0xA026E33C/@0xA026E424]` |
| `EvBatteryHeat` | 0xA026DF20 | Battery-heater start/stop reporting | 0x2F `[VERIFIED: decomp @0xA02CA174]` |
| `EvAcpHandler` | 0xA026DA08 | Owns the report object (+0x670), mileage source, "print message" dumper @0xA02F2AC0 | — |

## 2. Event → report table

Report frame (type-3 packet): header `[type][descriptor 0x92][len BE16]`,
identity block (wire bytes 4..99), GPS at 103..118, auth at 119..152 (see
[protocol-server.md](protocol-server.md)), then three trailing blocks, each
`[len byte][data]` `[VERIFIED: decomp @0xA02D2000 — block order: vehicle
descriptor, destination, source, navi position, time stamp, authentication,
mileage, application, EVcan]`:

- **Mileage** (5 bytes): `[len][acon BE u16][acoff BE u16]`
  `[VERIFIED: decomp @0xA02D15EC]`. Values = the EVCAN signals
  `ave ele cmp ac ON/OFF` when both < 0x3FF `[VERIFIED: bytes @0xA02F4794 —
  literal 0x3FF]`, else ITM-derived values while < 0x400, else sent unchanged
  with trace "invalid mileage value from ITM" `[VERIFIED: decomp @0xA02F4668]`.
- **Application** (3 bytes): `[len=2][packed1][packed2]`
  `[VERIFIED: decomp @0xA02D1794 + disasm]`. packed1 =
  `charge_request_result` (b0-1) | `charge_stop`<<2 | `not_plugin_alert`<<4 |
  `error_notification`<<5; packed2 = `bat_heat_start_stop`<<2 |
  `pri_ac_stop_result`<<4 | `pri_ac_request_result`<<6. Only a final `&0xFF`
  clamp exists, so `not_plugin_alert` must be 0/1 and `error_notification`
  0..3 `[TO CONFIRM: inference — no per-field mask in the code]`.
  `error_notification`: 0 none, 1 "evcan error", 2 "usb error", 3 "dcm error"
  `[VERIFIED: decomp @0xA0270DBC, 0xA02CC35C, 0xA02CA174]`.
- **EV** (14 bytes): §4.

| # | Trigger | Producer | Body | Application field set |
|---|---|---|---|---|
| 1 | Wake + connect, no pending command | `EvApp` ("send auth message") | type-1, 0x27 | — |
| 2 | Server command (dest 0x28, cmd 1) | `EvChargeStatusApp` | 0x28 | — (status report) |
| 3 | Plug removed while parked in the reminder window | `EvPluginRmdApp` — trace "fnchgok is 0, send RFN message" | 0x29 | `not_plugin_alert` |
| 4 | Charge finished while parked (chgSta 1→3 or 2→3), service enabled | `EvStopRmdApp` — "normal charge stop"/"quick charge stop" | 0x2A | `charge_stop` = 1 normal / 2 quick |
| 5 | Start-charge command confirmed by the car (chgSta 0→1/2) | `EvChargeApp` — "charge start" | 0x2B | `charge_request_result` |
| 6 | A/C-on command confirmed (priAcDcm 0→1) | `EvAcApp` — "Send PRI-A/C setting RFN message" | 0x2C | `pri_ac_request_result` |
| 7 | A/C-off command confirmed (priAcDcm 1→0, or already off) | `EvAcApp` — "Send PRI-A/C stop RFN message" | 0x2C | `pri_ac_stop_result` |
| 8 | Server configuration change/confirm | `EvConfigChangeApp` | 0x2D / 0x2E | — |
| 9 | Battery-heater start/stop executed | `EvBatteryHeat` — "Start to send Heating Start Stop!" | 0x2F | `bat_heat_start_stop` |

Every type-3 report also carries fresh mileage + EV blocks (the fill is
unconditional), so each result packet doubles as a telemetry refresh
`[VERIFIED: decomp — all RFN builders call the same fill @0xA02F4814]`.

## 3. Remote command path

### 3.1 Receiving the command — the bit-7 gate

The TCU parses the 8-byte type-2 response in `EvApp`
`[VERIFIED: decomp @0xA0270048 + disasm @0xA027014C]`:

| Byte(s) | Meaning | Evidence |
|---|---|---|
| 0, bits 0-4 | message type: 2 = command, 4 = config request, 6 = notification ("received message type: %d") | `[VERIFIED: decomp @0xA0270048]` |
| 2..3 BE | length, must be 8, else "message length is invalid" | `[VERIFIED: decomp @0xA0270048]` |
| 4 | destination; 0x27 = "desination is common" → ignored | `[VERIFIED: decomp @0xA0270048]` |
| 7 | command byte; `command = (b7>>4)&7` with pairs (0x28,1) charge status, (0x2B,2) start charge, (0x2C,3) A/C on, (0x2C,4) A/C off | `[VERIFIED: decomp @0xA0270048]` |
| 7, bit 7 | **must be 1**. If 0 the TCU prints "authentication result: NG" and executes nothing (`lsrs r1,r0,7` / `beq` → NG path) | `[VERIFIED: disasm @0xA027014C]` |

Three independent sources agree on the bit-7 semantics:

1. This firmware: bit 7 = 1 required, bit 7 = 0 → NG trace and no command
   `[VERIFIED: disasm @0xA027014C]`.
2. Upstream notes (nissan-leaf-tcu, `communication/GDC-command-packet.md`):
   "MSB … 0 triggers NG"; the confirmed command bytes are 0x90/0xA0/0xB0/0xC0,
   i.e. `0x80 | (command<<4)` for commands 1-4 `[TO CONFIRM: upstream
   analysis — consistent with the decompilation]`.
3. OpenCARWINGS `responses.py`: `create_gdc_response` documents "MSB 0 =
   success", but every `create_*_response` wrapper passes `not success` into
   the MSB, and `tcuserver.py` sends the True variants when a real command is
   pending — so a live OpenCARWINGS server also sets bit 7 on real commands
   `[TO CONFIRM: opencarwings code]`.

**Chlorophyll's wire contract remains OpenCARWINGS** (see
[protocol-server.md](protocol-server.md)); the bit-7 rule above is what a
server must emit for the *stock* firmware to act on a command.

### 3.2 Requests to the S12 (IPC)

The app processor never touches CAN; commands go to the S12 over the
"usif_s12" UART as 5-byte frames `[b0][b1][opcode][seq][value]` (seq = rolling
counter) `[VERIFIED: decomp @0xA02C964C, 0xA02C97A8 — strb of opcode at
frame[2], seq at [3], value at [4]; transport @0xA038E90C]`.
CAN activation uses a 6-byte frame on the GPIO/CAN service
`[VERIFIED: decomp @0xA02F502C]`.

| Opcode | Service | Sender | Value semantics |
|---|---|---|---|
| 0x82 charge request | 2 (EVCAN command channel) | 0xA02C964C | 1 = request charge start; 0 = no_request — sent as a cancel pulse once charging is confirmed `[VERIFIED: decomp + call sites — three sites pass 0, one passes 1 @0xA02CACF8]` |
| 0x83 DCM_PRI_ACON | 2 | 0xA02C97A8 | 0 = no_request, 1 = request (A/C on, @0xA02CD5C8), 2 = stop — trace "set DCM_PRI_ACON to 2 (stop)" `[VERIFIED: firmware strings @0xA02A0C10]` |
| 0x18 ev_heat_start_stop | 2 | 0xA04327F8 — trace "send ev_heat_start_stop with value: %d" | battery heater start/stop `[VERIFIED: disasm @0xA04327F8]`; caller is indirect `[TBD — request origin: server vs S12]` |
| 0x85 requestCanAction | 4 (CAN/GPIO) | 0xA02F502C active / 0xA02CC214 inactive | activate/deactivate the S12's CAN controller before/after parked work; result stored in the IPC object `[VERIFIED: decomp]` |

### 3.3 Confirmation signals

The S12 pushes every signal change (dispatcher @0xA03E74A0, catalogue in
[evcan-telemetry.md](../evcan-telemetry.md)); each store raises an event to the
apps. The confirmations the apps wait for:

| Command | Car-side confirmation | Timeout trace |
|---|---|---|
| Start charge | `chgSta` transition 0→1 (normal) or →2 (quick); on confirm the app cancels the request (`0x82=0`) and reports — "charge start", "set charge request to no_request" | "normal charge, but timeout" `[VERIFIED: decomp @0xA026EC08]` |
| A/C on | `priAcDcm` 0→1 — "PRI-A/C start (0-1)" | "PRI-A/C start (0-1), but timeout" `[VERIFIED: firmware strings @0xA02CC938/@0xA02CC998]` |
| A/C off | `priAcDcm` 1→0 — "PRI-A/C stop (1-0), stop success"; "PRI-A/C stop result: already stop" when it was already 0 | "PRI-A/C stop result: fail" `[VERIFIED: firmware strings @0xA029FDA8/@0xA02A0BD8/@0xA02A08A0]` |
| Charge status | none — after "all Evcan signals valid", report immediately | — |

**Meaning for the replacement: "charging" = chgSta 1 or 2; "A/C on" =
priAcDcm 1; charge finished = chgSta 3** `[VERIFIED: decomp @0xA026EC08,
@0xA0270880]`. Before any of this the app activates CAN and waits until the
whole signal set is **received** (all valid-flags EvcSrv+0x73..0x87 set
`[VERIFIED: decomp @0xA02F2A90]`) and **in range**: acExpectSum ≤ 30,
acvoljudg ≤ 2, chgSta ≤ 3, charge times ≤ 0x7FE, lbCapr ≤ 0x12C, lbFullcap
≤ 0x32, lbSoc ≤ 1000, lbSoh ≤ 100, priAcDcm ≤ 1, qccondet ≤ 1, vcmShift ≤ 3,
vcmStatus ∈ {0,2}, evsest2 ≤ 1, realCapSeg 1..31, fullCapSeg ≤ 31,
chargeOption ≤ 1, heatingStartStopExist ≤ 7, at least one consumption signal
< 0x3FF `[VERIFIED: decomp @0xA02C96B8; threshold literal @0xA02C97A4]`.

### 3.4 Supervision timers

| Timer | Value | Evidence |
|---|---|---|
| EVcan signal wait (logon and command flows) | 3000 ms (literal 0xBB8) | `[VERIFIED: bytes @0xA026F5C0 + decomp @0xA026F33C; timeout trace "not all Evcan signals are valid, but timeout" @0xA029CD68]` |
| Post-report delay before CAN deactivate (charge status, battery heat) | 2000 ms (0x7D0) | `[VERIFIED: decomp @0xA0271110, 0xA02CA408]` |
| Charge-app state timer | 1000 ms (0x3E8) | `[VERIFIED: decomp @0xA026EAC8]` |
| A/C pacing | "wait one second..." | `[VERIFIED: firmware strings @0xA029FEE4]` |
| Per-app "charge timer" / "start ac timer" / "stop ac timer" | runtime bytes, set through diagnostic test hooks ("Set charge timer", "Set start ac timer") | `[VERIFIED: firmware strings @0xA04421A0/@0xA044264C/@0xA0442690]` — production value source `[TBD]` |

## 4. EV block bit layout

Chain: EvcSrv signal store → copy into the report object's "EVcan" struct
`[VERIFIED: decomp @0xA02F4814]` → range-mask pass `[VERIFIED: decomp
@0xA02FC6D4]` → bit packer `[VERIFIED: decomp @0xA02D1900 + disasm
@0xA02D1938 — the shifts below were read from the ARM instructions, e.g.
`bic r0,#0xF800` + `lsr #3` for body[10]]`. The same struct is filled by the
receive-direction parser `[VERIFIED: decomp @0xA02A60A4]`, confirming the
layout from both sides.

Wire: `body[8]` = block length byte (runtime field; 13 data bytes follow —
0x0D per the upstream capture, preset source `[TBD]`), then 13 data bytes
`body[9]..body[21]`. Source offsets are positions in the EVcan struct.

| Byte | Bits | Field (EVcan off) | S12 signal (IPC id) | Meaning / unit |
|---|---|---|---|---|
| body[9] | 7-6 | ChgSta (+0x1A) | +0x5E (0x01) | 0 none · 1 normal charging · 2 quick charging · 3 finished |
| body[9] | 5-4 | VcmStatus (+0x29) | +0x8A (0x02) | 0 off · 2 ready ("ignition" for parsers) |
| body[9] | 3-2 | VcmShift (+0x28) | +0x89 (0x07) | 0 P · 1 R · 2 N · 3 D |
| body[9] | 1 | PriAcDcm (+0x25) | +0x70 (0x03) | remote A/C state, 1 = on |
| body[9] | 0 | fnchgok (+0x1B) | +0x5F (0x0F) evsest2 | plug/EVSE connected, 1 = plugged |
| body[10] | 7-0 | ChargeTime200v bits 10..3 | +0x5A (0x08) | minutes to full, 200 V; 0x7FF = n/a |
| body[11] | 7-5 | ChargeTime200v bits 2..0 | +0x5A (0x08) | continuation |
| body[11] | 4-0 | ChargeTime100v bits 10..6 | +0x58 (0x09) | minutes to full, 100 V; 0x7FF = n/a |
| body[12] | 7-2 | ChargeTime100v bits 5..0 | +0x58 (0x09) | continuation |
| body[12] | 1-0 | LbFullcap bits 9..8 | **constant 0** | full-capacity field hard-coded to 0 in the copy step |
| body[13] | 7-0 | LbFullcap bits 7..0 | **constant 0** | — |
| body[14] | 7-0 | LbCapr bits 9..2 | +0x64 (0x0B) | GIDs remaining (× 80 Wh); 0x3FF = n/a |
| body[15] | 7-6 | LbCapr bits 1..0 | +0x64 (0x0B) | continuation |
| body[15] | 5-0 | LbSoh bits 6..1 | +0x6A (0x0D) | SOH %, 7 bits; 0x7F = n/a |
| body[16] | 7 | LbSoh bit 0 | +0x6A (0x0D) | continuation |
| body[16] | 6-0 | LbSoc bits 9..3 | +0x68 (0x0E) | SOC, 10 bits, 0.1 % (raw ≤ 1000) |
| body[17] | 7-5 | LbSoc bits 2..0 | +0x68 (0x0E) | continuation |
| body[17] | 4-3 | Acvoljudg (+0x11) | +0x55 (0x10) | 0 none · 1 = 100 V · 2 = 200 V |
| body[17] | 2 | Qccondet (+0x26) | +0x71 (0x11) | quick-charger connected |
| body[18] | 7-3 | AcExpectSum bits 4..0 | +0x54 (0x0A) | expected A/C consumption, ≤ 30 |
| body[18] | 2-0 | realCapSeg bits 4..2 | +0x72 (0x12) | remaining capacity bars |
| body[19] | 7-6 | realCapSeg bits 1..0 | +0x72 (0x12) | continuation |
| body[19] | 5-1 | fullCapSeg (+0x1C) | +0x60 (0x13) | full-capacity bars, ≤ 31 |
| body[19] | 0 | — (0) | | unused |
| body[20] | 7-0 | ChargeTime200v6kw bits 10..3 | +0x5C (0x16) | minutes to full @ 6 kW; 0x7FF = n/a |
| body[21] | 7-5 | ChargeTime200v6kw bits 2..0 | +0x5C (0x16) | continuation |
| body[21] | 4 | Charge_option_6kw (+0x12) | +0x56 (0x17) | 6 kW on-board charger fitted |
| body[21] | 3-1 | Heat_start_stop_exist bits 2..0 | +0x62 (0x18) | **never filled on TX** — the signal is copied elsewhere (+0x869), so 0 in standard reports |
| body[21] | 0 | — (0) | | unused |

Two 10-bit fields span bytes: LbCapr = `body[14]<<2 | body[15]>>6`, LbSoc =
`body[16]<<3 | body[17]>>5`. The charge times are 11-bit values. The two
200 V ones are split 8 + 3 (high 8 bits in one byte, low 3 bits at the top of the
next); the 100 V one is split 5 + 6 (`body[11] b4-0`, then `body[12] b7-2`)
`[VERIFIED: disasm @0xA02D19B4, @0xA02D19EC]`, as OpenCARWINGS reads it.
The consumption signals `ave ele cmp ac ON/OFF` (IPC 0x15/0x14) do **not**
appear in this block — they feed the mileage block (§2); `heatingExist`
(IPC 0x1A) is not reported at all `[VERIFIED: decomp @0xA02F4814 — copy set
excludes them]`.

## 5. Comparison with the OpenCARWINGS parser

Reference model: `tools/carwings/protocol.py` (`EvInfo.encode`), contract in
[protocol-server.md](protocol-server.md). GIDs and SOH pack **identically**;
the differences:

1. **SOC**: real TCU sends 10-bit raw (0.1 % units) at body[16] b6-0 +
   body[17] b7-5; OpenCARWINGS reads an 11-bit `soc*20` value ending at
   body[17] b4. On a stock TCU that extra bit (b4) is Acvoljudg bit 1, so the
   parser's SOC LSB is polluted by an A/C-voltage bit; net percentage still
   matches while Acvoljudg bit 1 is 0 `[VERIFIED: decomp @0xA02D1900]` —
   the replacement must pick one convention deliberately.
2. **body[9]**: OpenCARWINGS reads bit 0 plugged, bit 1 A/C, bit 5 ignition,
   bits 7-6 charge state — correct against the real layout because valid
   VcmStatus is only 0 or 2 (bit 5 = VcmStatus bit 1); bit 4 (VcmStatus
   bit 0) and gear bits 3-2 are not modelled `[VERIFIED: decomp — see §4]`.
3. **Length bytes**: real TCU emits its own block lengths (13 EV data bytes;
   upstream capture shows 0x0D at body[8]) and 16-bit BE mileage values at
   body[1..2]/[3..4]; the model writes 0x0C / 0x06 and single bytes at
   body[2]/body[4]. The parser treats the length bytes as informational, so
   this is cosmetic `[TO CONFIRM: inference — parser reads fixed offsets]`.
4. **Fields the model leaves zero but the TCU sends**: charge-time estimates,
   qccondet, acvoljudg, AcExpectSum, capacity bars, 6 kW flag.
   Conversely the TCU's body[12..13] (LbFullcap) are always zero.
5. **Auth block**: the TCU emits `20 22 50 … 50` tag/len bytes around the
   user/password fields; the model emits zeros. Accepted either way by the
   parser `[TO CONFIRM: opencarwings parser]`.
6. **Command direction**: OpenCARWINGS' failure-bit convention is inverted
   relative to the stock firmware (§3.1). Chlorophyll keeps the OpenCARWINGS
   contract for its own server; the bit-7 rule is documented here for
   stock-firmware interop and upstream bug reports.

## 6. Autonomous parked behaviours

Both reminder apps start on "ACC off and IGN off, start service", are gated by
an NVM service flag ("can not get svc from NVM", "service is disabled") and
stop on "ACC on (ignore IGN), stop service" `[VERIFIED: firmware strings
@0xA029EC04/@0xA02CB9E4/@0xA02F878]`.

**EvPluginRmdApp (0x29, plug-in / "cp_remind")** — persists
`{magic, rest_timer_count}` in NVM ("data.magic %d, data.rest_timer_count %d"):
on restart a magic match resumes the stored remaining count as the monitoring
timer, count 0 means no service, stopping clears it ("clear remain timer")
`[VERIFIED: decomp @0xA02F4CAC, 0xA02CB0C4]`. Units are minutes
`[TO CONFIRM: inference — the power manager compares the same counter against
a minutes value; the navi USB range for the EV service timer is 0-1440]`. In
the window the app activates EVCAN ("EVCAN is not active, activate EVCAN"),
watches `fnchgok` (evsest2) and, when it reads 0, sends 0x29 with
`not_plugin_alert` and deactivates; "EVCAN is not active, timeout, service
stopped" ends the window `[VERIFIED: firmware strings @0xA0506ED4-0xA0507084]`.

**EvStopRmdApp (0x2A, charge-stop)** — "monitor start" → activate EVCAN →
wait for valid signals → subscribe to `chgSta`; 1→3 sets result 1 ("normal
charge stop"), 2→3 sets result 2 ("quick charge stop"), sends 0x2A, delays,
deactivates CAN `[VERIFIED: decomp @0xA0270880]`.

**Polling**: there is no periodic "give me EV data" request. The TCU activates
the S12's CAN controller when it needs fresh signals and the S12 pushes every
signal change; after a report the TCU waits 2 s and deactivates. Periodic
*server* reporting is a separate module's job (coding items 0x193/0x186/0x188
in [stock-tcu-coding.md](stock-tcu-coding.md)) `[VERIFIED: decomp — no EVCAN
poll opcode in the type-2 channel; only 0x82/0x83/0x18 senders]`.

## 7. What the replacement must implement

1. Command ingestion: `02 00 00 08 <dest> 02 00 <0x80|cmd<<4>`; execute only
   when byte 7 bit 7 = 1; route (0x28,1)/(0x2B,2)/(0x2C,3)/(0x2C,4); ignore
   destination 0x27.
2. Report encoder: header + identity + GPS + auth + mileage(5) +
   application(3) + EV(14) blocks, body type at offset 100, descriptor 0x92.
3. EV block exactly per §4 — including LbFullcap = 0 and the 10-bit SOC —
   or the OpenCARWINGS-compatible variant from §5, chosen once.
4. Command loop: wake car / activate CAN, wait for the signal set to be
   complete and in range, send the request opcode, wait for the confirming
   transition, report the result with `error_notification` 1/2/3 on failure.
5. Own supervision timer for the car's response (stock uses ~3 s for the
   signal window; the per-command car latency is not in the firmware `[TBD]`).
6. Optional parity: parked reminders with an NVM-persisted minute counter
   (unplug → 0x29, charge finished → 0x2A), battery-heater reporting (0x2F).

## 8. Open items — what only a capture can settle

- Block-length byte presets (mileage/application/EV) — runtime fields; the
  EV value 0x0D vs 13 data bytes needs one real capture.
- Exact enum values of `charge_request_result`, `pri_ac_*_result`,
  `not_plugin_alert`, `bat_heat_start_stop` beyond "1 = success path".
- Production source of the "charge timer"/"start ac timer" values
  (server payload vs coding).
- Who issues the battery-heater request (IPC 0x18) — server command or S12.
- Whether the 0x2F body ever fills EV byte body[21] bits 3-1.
- The logon (0x27) payload: whether the trailing blocks are sent empty.
- Config body types 0x2D/0x2E (currently inferred from traces only).

## 9. Evidence index (function → role)

| Address | Role |
|---|---|
| 0xA02D1900 | EV block packer (13 bytes) |
| 0xA02FC6D4 | EVcan range-mask pass |
| 0xA02FC7BC–0xA02FC84C | EVcan field getters (names from the dumper traces) |
| 0xA0321A50–0xA0321AF0 | EVcan field setters (report object) |
| 0xA031D0C0–0xA031D158 | EvcSrv signal getters |
| 0xA02F4814 | EvcSrv → report-object copy (incl. LbFullcap = 0) |
| 0xA02A6054 | whole-report serializer (header … EV block) |
| 0xA02A60A4 / 0xA02D18E8 | receive-direction parser / EVcan parser |
| 0xA02D1794 | application block packer (packed result bytes) |
| 0xA02F3878 | application field setters (six named result fields) |
| 0xA02D15EC / 0xA02F4668 | mileage block packer / value selection |
| 0xA02F2AC0 | "print message" dumper (field names in traces) |
| 0xA0270048 | EvApp: type-2 response parse + bit-7 command gate |
| 0xA02C964C / 0xA02C97A8 / 0xA040CE40 | IPC senders 0x82 / 0x83 / acknowledgement ("send ack for IL msg") |
| 0xA04327F8 | IPC 0x18 ev_heat_start_stop sender |
| 0xA02F502C / 0xA02CC214 / 0xA0270B08 | requestCanAction active / inactive |
| 0xA02F2A90 / 0xA02C96B8 | all-signals-received / all-signals-valid |
| 0xA026EC08 / 0xA026E9CC / 0xA02CAC88 / 0xA02CAAE8 | charge app: chgSta handler, cancel, start, stop |
| 0xA02CA6E0 | charge app RFN builder (0x2B) |
| 0xA02CD5C8 / 0xA02CD3AC / 0xA02CC35C | A/C on (0x83=1) / off / RFN 0x2C |
| 0xA0270C4C / 0xA0270DBC / 0xA0271110 / 0xA0271308 | charge-status RFN 0x28, error codes, 2 s delay, CAN check |
| 0xA0270880 / 0xA02CB434 | charge-stop reminder: chgSta→3 detection, RFN 0x2A |
| 0xA027164C / 0xA02F4CAC / 0xA02CB0C4 / 0xA02CBAAC | plug-in reminder: fnchgok, NVM timer, RFN 0x29 |
| 0xA029AAF4 / 0xA02CA06C / 0xA02CA174 / 0xA02CA408 | battery heat: request bits, queue, RFN 0x2F, completion |
| 0xA026F33C / 0xA029CD68 | EVcan signal wait (3000 ms) + timeout path |
| 0xA029CBF8 | EvApp RFN builder (body type from app member) |

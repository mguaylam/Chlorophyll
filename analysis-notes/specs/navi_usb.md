# TCU ↔ navigation (AV) unit — navi USB AT link (`+XNAD*`), SW 06.42R

Evidence markers: **[D]** read directly in pseudocode/disassembly (address given) ·
**[I]** inferred (from what is said) · **[?]** not determined.
All addresses are virtual (NOR flash mapped at 0xA0000000). `sub_…` = decompiled function.
Companion evidence file: `out/specs/scope_navi_usb.tsv` (function list of this module).

## 1 Summary

- The navi talks standard AT over a USB CDC port; the TCU is the USB **device**
  (Comneon function stack; composite 2× CDC + 1× MS, CDC-ACM with BULK data
  endpoints — string evidence, §7). The AT application side is the standard
  3GPP Comneon ATC parser plus a Nissan/Infineon vendor family whose single
  registered command name is **`ATC_XNAD`** (name list at 0xA04A2C3C, XNAD
  entry at 0xA04A309C, string "ATC_XNAD" @0xA055EBC4) **[D]**. There is **one
  `ATC_XNAD` entry**, not one per command; the sub-command (text after
  `+XNAD`, e.g. `_DCM_Params_VIN`, `FS`, `PIDAT`) is matched at runtime.
- `AT+XNAD…` is handled **asynchronously**: the ATC callback (0xA03735A0)
  only enqueues {handle, text} into a queue owned by **`XNAD_TASK`**
  (task "XNAD_TASK", mailbox "XNAD_mbox", event "xnad abort", queue RAM
  0xB02644FC, stack 0xC00 — creator 0xA02AE588) **[D]**. The task's pump
  (0xA02DB5E0) parses the line (0xA030C740), resolves the sub-command index
  in a **29-entry RAM name table** (lookup 0xA030C834; table base RAM
  0xB000F240) and dispatches by index 0–28 **[D]**. The name strings of that
  table are runtime-built and **not statically recoverable** **[?]**; the
  per-index behaviour is fully pinned by handler code, and the accepted
  sub-command name set is the one in §3 (self-consistent with each
  handler's response strings).
- Responses and URCs travel back as the Rhapsody SDL signal
  **`XNADAT_INFO_IND`** (0xA00F0BB0 = command response, 0xA01079B4 =
  URC/trace line; message {handle, result, text}; result 2 = ERROR) **[D]**.
  The ATC then emits the text with standard framing (§2).
- Direction split: `+XNAD_DCM_Params_*`, `+XNAD_DICCIDSER`,
  `+XNAD_NAVI_Info_sent`, `+XNADFS`, `+XNADPWRCNT`, `+XNADFOTA`,
  `+XNADPIDCTRL`, `+XNADPIDAT`, `+XNADTRACE` are **navi→TCU commands**;
  the call-control set `+XNAD_{Ecall,ACNcall,servicecall}_{start_request,
  end_request,go_to_voice,go_to_data}` is emitted by the TCU **as unsolicited
  indications to the navi** (eCall/AudioManagement model, emitter 0xA030C874)
  **[D]**.
- The navi obtains internet **through** the TCU: the firmware carries the
  full GPRS dial-in machinery (`AT+CGDCONT=/?`, `AT+CGACT=1,` / `AT+CGACT?`,
  `AT+CGATT=1/0`, `AT+XDNS=`/`?`, PPP dial strings `*99*#`, `*99**#`,
  `*99***#`, `+XGPRSINFO: …` URC) **[D: 0xA0337988, 0xA03FB148/0xA03FB160,
  0xA041F258/0xA041F264, 0xA041F324/0xA041F33C, 0xA0132448–0xA0132458,
  0xA01234A0–0xA01234E4, 0xA0122F58, 0xA012323C]**, PPP in the SIO layer
  (0xA010AB80) and lwIP above it. The navi can drive modem-level AT commands
  on other AT channels with `AT+XNADPIDAT=<1|2>,"<ATCMD>"` **[D: 0xA0309644]**.
  The replacement must therefore behave like a **dial-up modem (NAD)** for the
  navi's data session (§6).
- Which CDC port carries AT is set by the **`+XSIO` variant** (7 variants,
  strings 0xA055C448–0xA055C544). Port-name→slot resolver: `/USBCDC/0`→0,
  `/USBCDC/1`→1, `/app/1`→2, else 3 **[D: 0xA037F9B8]**. The active variant is
  runtime state; **no coding id encodes it** (no SIO/XSIO match in
  `out/coding_final.tsv`) **[?]** — read `AT+XSIO?` (response format
  `+XSIO: %d, *%d` @0xA0129C60) on a live TCU or capture the link.
- USB-state health is monitored (`DiagContinuous::onCheckUsbState`,
  `onSetUsbState: usbState = %d`, "usbErrCounter exceed", "USB setHwError
  failed %d", "Update latest USB Comm Error Status: TRUE/FALSE" — 0xA02BB078,
  0xA02BB898, 0xA02E9220) **[D]**: persistent USB state errors raise a
  hardware error (DTC path) [I].

## 2 Transport and AT framing

| Item | Finding | Evidence |
|---|---|---|
| USB class | CDC composite, 2 CDC ports + 1 MS ("Comneon: 2 CDC and 1 MS.", "cfg1: ACM w/ BULK and Dbg/Trc", interface strings "CDC Communication Interface"/"CDC Data Interface"/"CDC Communication-only Interface"/"Trc") | UTF-16LE strings [D] |
| Logical routing | `+XSIO` variants 0–6 map logical channels AT/Trace/Other onto ports `UART0..2, USB0, USB1`. Verbatim: Variant 0: AT=UART0,USB1; Trace=USB0; Other=UART1,UART2 · Variant 1: AT=UART0,USB0,USB1; Trace=UART1; Other=UART2 · Variant 2: AT=UART0,UART2,USB1; Trace=USB0; Other=UART1 · Variant 3: AT=UART0,USB0,USB1; Trace=UART1; Other=UART2 · Variant 4: AT=UART0,UART2,USB0,USB1; Trace=UART1 · Variant 5: AT=USB0,USB1; Trace=UART0; Other=UART1,UART2 · Variant 6: AT=USB0,USB1,UART1; Trace=UART0; Other=UART2 | 0xA055C3D2–0xA055C544 [D] |
| Port name resolver | `/USBCDC/0`→0, `/USBCDC/1`→1, `/app/1`→2, other→3 (strings 0xA037FAEC/0xA037FAF8/0xA037FB04; resolver = `+XSIO` set-param parser) | 0xA037F9B8 [D] |
| AT parser | standard Comneon 3GPP ATC; **one** `ATC_XNAD` entry; sub-command string match + action suffix parse inside the XNAD task | 0xA04A309C, 0xA030C740, 0xA030C834 [D] |
| Command forms | action parsed by 0xA030C740 from the queued line (name starts at +5, i.e. after `+XNAD`): bare name → execute(0); `=` → set(1); `?` → read(2); `=?` → test(3); `?`+garbage → 4. Name truncated at 63 chars; params copied to a 250-byte buffer at workarea+0x40; action stored at +0x13C | 0xA030C740 [D] |
| Line termination / result codes | ATC standard: responses framed `<CR><LF><line><CR><LF>`, final result `<CR><LF>OK<CR><LF>` / `<CR><LF>ERROR<CR><LF>` / `+CME ERROR: %d` / `+CME ERROR: %s`; numeric ATV0 forms via `%c%c`-parameterised strings ("%c%cOK%c%c", "0%c%c", "3%c%c", "%c%cNO CARRIER%c%c"); literal `\r\nOK\r\n` in the SIO io_mux path | ~0xA0232900, 0xA00C2134, 0xA01F1BD4, 0xA01F1BE4 [D] |
| Echo | standard ATE0/ATE1 echo control; no navi-specific handling. A literal `ATE0\r` @0xA03BB698 (app code turns echo off programmatically) | [D strings] |
| XNAD response text | bare line without CR/LF (ATC adds framing); a few formats embed terminators: PIDCTRL read `"%s %d\r\n"` @0xA0309A04, PWRCNT read `"%s %d%c%u\n"` @0xA0309F1C region, FS `"%s %d%c%d"` @0xA0309CC4 region | [D] |
| Result path | XNADAT_INFO_IND type 0 (0xA00F0BB0): message {+0x14=0, +0x18=handle, +0x1C=result, +0x20=strdup(text)}; result 2 = ERROR; handler-side state set via `sub_a038C60C(obj+0x7C, 1|2)` (1=OK, 2=ERROR) + `sub_a038C5E8(obj+0x7C, text)` | [D] |
| URC path | XNADAT_INFO_IND type 1 (0xA01079B4, +0x14=1): line pushed without a result code. Receivers: the ATC/SIO SDL environment (receiver function not individually identified [?]) | [D] |
| Trace echo | when XNADTRACE is enabled, command responses are additionally echoed as `+XNADTRACE: …` URC lines; PIDAT without it answers "ERROR: Enable XNADTRACE to see command response" @0xA0309800 | 0xA039F2F8, 0xA0309644 [D] |
| Modem lines | SIO controls DSR/CTS/DCD/RI with traces `SIO: DCD-ON`, `SIO: DCD-OFF`, `SIO: lines_set 1: dsr=%d, cts=%d, dcd=%d, ri=%d, ul-fl=%d`, `SCC: T:%d dsr=%d dcd=%d ri=%d hwake=%d` | 0xA010A8C0, 0xA00EFBEC [D] |

Which CDC port the AV unit actually uses is **not statically decidable** — the
+XSIO variant is RAM state and no coding item encodes it **[?]**; also whether
the AV unit requires DCD to be asserted to treat the port as up **[?]**
(items for a USB capture / `AT+XSIO?`).

## 3 Command catalogue

Index = value from the runtime name table (0xA030C834, 29 entries, name
compare `sub_a0247514` = strcmp). Handlers receive
`(action, param-string, handle, index)` — pump 0xA02DB5E0 sets r0 = action
(workarea+0x13C), r1 = params (workarea+0x40), r2 = handle, r3 = index [D].

| Index | Sub-command | Direction | Forms implemented | Handler(s) |
|---|---|---|---|---|
| 0 | `FS` | navi→TCU | read `?`, set `=`, test `=?` | 0xA0309A78 |
| 1 | `PWRCNT` | navi→TCU | read, set, test | 0xA0309CF8 |
| 2 | (reject slot) | — | any form → immediate ERROR | 0xA02DB784 (pump) |
| 3 | (bare `AT+XNAD`) | navi→TCU | execute → params echoed char-by-char to trace console (`sub_a03D2E4C`), OK + empty response | 0xA030CBD4 [I] |
| 4 | `FOTA` | navi→TCU | forms; responses `+XNADFOTA: …` (read format `"%s %d,%d"` @0xA030A140 region) | 0xA0309F40 |
| 5 | `TRACE` (state) | navi→TCU | stores request handle + enable state | 0xA0309A10 |
| 6 | `PIDCTRL` | navi→TCU | read, set, test | 0xA03098F8 |
| 7 | `PIDAT` | navi→TCU | set (proxy AT command), read/test | 0xA0309644 |
| 8–28 | generic family | navi→TCU | per-index filters | 0xA030C8E8 |
| 15 | `_NAVI_Info_sent` | navi→TCU | set (14 params), test | 0xA038F6CC |
| 16 | `_DCM_Params_NAVI_ID` | navi→TCU | read, set | 0xA038ED68 / 0xA038F4F0 |
| 17 | `_DCM_Params_VIN` | navi→TCU | read; set → ERROR | 0xA038F0A4 / 0xA038FE18 |
| 18 | `_DCM_Params_DCM_ID` | navi→TCU | read | 0xA038EBF8 |
| 19 | `_DCM_Params_DCM_VER` | navi→TCU | read; set → ERROR | 0xA038EF48 |
| 20 | `_DCM_Params_CHG_HIST` | navi→TCU | read; set = EV-SVC credential write (see §4.1) | 0xA038EA14 / 0xA038FC84 |
| 21 | `_DCM_Params_PRE_AC_HIST` | navi→TCU | read; test | 0xA038EE54 |
| 22 | `_DCM_Params_EV_SVC` | navi→TCU | read | 0xA038F1B8 |
| 23 | `_DCM_Params_EV_SVC` (set) | navi→TCU | set (3 params) | 0xA038F29C |
| 26 | `_DICCIDSER` | navi→TCU | read | 0xA038EB04 |
| 27 | (unnamed; execute) | navi→TCU | execute → OK + internal event (`sub_a02B218C` payload) | 0xA038FE40 |
| 28 | (unnamed; execute) | navi→TCU | execute — GSM/GPRS reset counters (`UsbSrv:: GSM_GPRS_RESET_ENABLED` / `TOTAL_RESET_TIMES`) | 0xA038FE80 |

Note on 22 vs 23 (and 20): the set dispatcher (0xA036B628, via wrapper
0xA033B638) keys on index−15, the read dispatcher (0xA036B560, via
0xA033B654) and test dispatcher (0xA036B714, via 0xA033B668) likewise; the
name→index binding is runtime data, so "which exact name reaches index 23
(EV_SVC set)" is [I] — bound by the response-string evidence in §4.

Form-permission filters inside 0xA030C8E8 [D]:
- execute (bare, empty params): filter {10, 12, 14, 25, 27, 28}; only 27, 28 have handlers → others ERROR.
- set (`=…`, non-empty params): filter {8, 9, 11, 13, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 26}; only {15, 16, 20, 23} have real setters (17 = always-ERROR stub, 19 = "set ver" debug stub → ERROR), rest ERROR.
- read (`?`): filter lets {8…26} through; only {16, 17, 18, 19, 20, 21, 22, 26} succeed.
- test (`=?`): filter {8, 9, 11, 13, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 26}; only {15, 21, 23} answer with a ranges string; others ERROR.

TCU→navi indications (URCs, no request required):

| Indication | Meaning | Emitters |
|---|---|---|
| `+XNAD_Ecall_start_request` | eCall session starting | 0xA02CDDE4, 0xA02F961C, 0xA02F9834 |
| `+XNAD_ACNcall_start_request` | automatic collision notification call starting | 0xA02CDDE4 |
| `+XNAD_servicecall_start_request` | operator/service call starting | 0xA02CDDE4 |
| `+XNAD_{Ecall,ACNcall,servicecall}_end_request` | call ended | 0xA02F9438 (+ ACN/service variants at 0xA02F64A8 region) |
| `+XNAD_{Ecall,ACNcall,servicecall}_go_to_voice` | data→voice transition | 0xA02F606C…, 0xA031E4D8, 0xA02F7610 region |
| `+XNAD_{Ecall,ACNcall,servicecall}_go_to_data` | voice→data transition | 0xA02F6D68, 0xA02F73B4, 0xA02CE114 region |
| `+XNADTRACE: <line>` | verbose echo of command responses | 0xA039F2F8 |
| `+XNADFOTA: …` | FOTA progress | 0xA03339C8, 0xA0333A54, 0xA03B3C20/7C/E8, 0xA03EBCCC, 0xA03EBD3C |

Emitter mechanics [D]: 0xA030C874(text) loops a 10-slot flag array
(RAM 0xB0283638) and for every slot set to 1 sends the text via
XNADAT_INFO_IND type 1. The generic command handler (0xA030C8E8) sets
flags[handle]=1 while a generic XNAD command is in flight and clears it
afterwards — delivery of `+XNAD_*call_*` when no XNAD command is pending is
not guaranteed by this code path [I]; in the emulator, simply emit the
call-control lines on the AT port when the eCall app changes state.
Call-control strings live in the Rhapsody model (source paths
`..\casnad_system\..\rhapsody\model\Svt\Target\EuEcall.cpp`,
`AudioManagement.cpp`); 0xA02CDDE4 traces verbatim: "Unknown command",
"Send E-Call Start Request to IT Master", "Send ACN Call Start Request to IT
Master", "Send service Call Start Request to IT Master", "no need to wait for
ACK from ITM", "Send E-Call …" [D].

## 4 Per-command detail

### 4.1 `+XNAD_DCM_Params_*` (read path, all [D])

Getters fetch configuration via the coding accessor virtual
`obj->[vtable+0x90](id, buf, len)` (getCodingItem wrapper; return 0 =
failure → result ERROR + empty response), then `sprintf` into a 252-byte
buffer, info-trace it (0xA03656F0, level 0x2C), set result OK
(sub_a038C60C), hand text back (sub_a038C5E8).

| Command | Coding id / len | Response (verbatim format) | Handler |
|---|---|---|---|
| `AT+XNAD_DCM_Params_NAVI_ID?` | 0x27 / 14 B | `+XNAD_DCM_Params_NAVI_ID:"%s"` | 0xA038ED68 ("get NAVI ID: %s") |
| `AT+XNAD_DCM_Params_VIN?` | 0x29 / 17 B | `+XNAD_DCM_Params_VIN:"%s"` | 0xA038F0A4 ("get VIN: %s") |
| `AT+XNAD_DCM_Params_DCM_ID?` | 0x5B / 4 B + 0x5A / 8 B | `+XNAD_DCM_Params_DCM_ID:"%s%s"` | 0xA038EBF8 |
| `AT+XNAD_DCM_Params_DCM_VER?` | 0x57 / 3 B | `+XNAD_DCM_Params_DCM_VER:"%s000%02d%02d"` | 0xA038EF48 |
| `AT+XNAD_DCM_Params_CHG_HIST?` | 0x2C / 1 B | `+XNAD_DCM_Params_CHG_HIST:%d` | 0xA038EA14 |
| `AT+XNAD_DCM_Params_PRE_AC_HIST?` | 0x2D / 1 B | `+XNAD_DCM_Params_PRE_AC_HIST:%d` | 0xA038EE54 |
| `AT+XNAD_DCM_Params_EV_SVC?` | 0x2B / 12 B | `+XNAD_DCM_Params_EV_SVC:%d,%d,%d` | 0xA038F1B8 |
| `AT+XNAD_DICCIDSER?` | (SIM ICCID) | `+XNAD_DICCIDSER:"%s"` | 0xA038EB04 |

Per-command notes:
- **VIN**: if all 17 bytes are 0x0F (factory fill) the value is emptied; else
  the byte after the scanned run is forced to NUL (buffer[17] = 0) [D].
- **DCM_VER**: each 0 byte of the 3 becomes space (0x20); the two `%02d`
  values come from helpers 0xA03EEFC / 0xA03EEED0 (runtime values [?]).
  Failure trace "get DCM_VER failed" → ERROR.
- **DCM_ID**: two coding items concatenated; either read failing →
  "get DCM ID failed" → ERROR.
- **CHG_HIST**: byte printed as %d; after replying, fires internal event
  `sub_a03A8938(obj+0x88, payload)` with payload from `sub_a02B212C`
  (20-byte alloc) — charge-history refresh to the EV apps [I].
- **PRE_AC_HIST**: same pattern with `sub_a02B215C` [D].
- **EV_SVC**: 12-byte record: flag @+0, minutes u32 @+4, flag @+8.
- **DICCIDSER**: ICCID via SIM service 0xA03F7590/0xA03F76FC; error codes 1/2
  → "get ICCID failed" → ERROR.

Set forms:
- `_DCM_Params_NAVI_ID=<1..12 chars>` (0xA038F4F0): rejects len 0 or >12;
  reads current NAVI_ID (accessor 0x27); if equal → trace "Same navi id, not
  set" (result OK); else writes via accessor `+0x94`; traces "set navi id",
  "set navi id offset=%d, error", "set navi id, readLen=%d, offset=%d" [D].
- `_DCM_Params_VIN=…` → **always ERROR** (0xA038FE18: result 2, empty text) [D].
- `_DCM_Params_DCM_VER=…` → traces "set ver" (string @0xA036B708) then ERROR
  (0xA036B698) — dead debug stub [D].
- `_DCM_Params_CHG_HIST=<pid>,<pwd>` (0xA038FC84): two comma-separated
  strings ≤16 chars each ("ev svc: pid: %s", "ev svc: pwd: %s"); writes
  coding id **0x2A, length 0x22 = 34 bytes** (16-byte pid; pwd from offset
  17) via accessor `+0x94`; any failure → ERROR. This is the EV-service
  credential store reached under the CHG_HIST name [D; name↔index binding
  [?]].
- `_DCM_Params_EV_SVC=<flag>,<minutes>,<flag>` (0xA038F29C): p1 ≤1, p2 ≤1440
  (0x5A0), p3 ≤1; traces "ev svc: plugin_remain %d", "ev svc:
  plugin_remain_time %d", "ev svc: chg_stop_info %d"; writes via accessor
  `+0x94` twice; second write failure → trace "ev svc:
  NOT_PLUG_IN_TIMER_SAVE failed" (@0xA038F4C8) [D].
- `_DCM_Params_DCM_ID`, `_PRE_AC_HIST`, `_DICCIDSER` are not settable → ERROR.

Test (`=?`) answers [D]:
- index 15 → `+XNAD_NAVI_Info_sent:(0,1),(0,1),(20000101000000-23001231235959),(0,1),(0,1),(0-90),(0-60),(0-6000),(0-180),(0-60),(0-6000),(0,1),(0-1023),(0-1023)` (@0xA05062CC)
- index 21 → `+XNAD_DCM_Params_CHG_HIST=(0-3)` (@0xA036B7B0) — printed under PRE_AC_HIST's index; a firmware quirk; replicate as-is.
- index 23 → `+XNAD_DCM_Params_EV_SVC:(0,1),(0-1440),(0,1)` (@0xA036B7D0).

### 4.2 `+XNAD_NAVI_Info_sent` (set, 0xA038F6CC) — the navi's info message

`AT+XNAD_NAVI_Info_sent=<14 comma-separated params>` parsed into the handler
object (+0x56…+0x76), each traced as `navi info: …`:

| # | Field | Obj offset | Range check |
|---|---|---|---|
| 1 | datum flag | +0x56 | ≤1 |
| 2 | home flag | +0x57 | ≤1 |
| 3 | timestamp `YYYYMMDDHHMMSS` | +0x58 (string) | length ≤14 |
| 4 | flag | +0x68 | ≤1 |
| 5 | flag | +0x69 | ≤1 |
| 6 | latitude deg | +0x6A | ≤90 (0x5A) |
| 7 | latitude min | +0x6B | ≤60 (0x3C) |
| 8 | latitude sec | +0x6C (u16) | ≤6000 (limit from global g_a038FBD0) |
| 9 | longitude deg | +0x6E | ≤180 (0xB4) |
| 10 | longitude min | +0x6F | ≤60 |
| 11 | longitude sec | +0x70 (u16) | ≤6000 |
| 12 | flag | +0x72 | ≤1 |
| 13 | value | +0x74 (u16) | <1024 (0x400) |
| 14 | value | +0x76 (u16) | <1024 |

A range violation aborts parsing early and no OK text is set (dispatcher
emits the ERROR/no-text response).

The same 14-field "navi info" structure is re-validated field-by-field on the
server-report side by **EvAcpHandler 0xA02F3A10** [D]. Its buffer layout
(offsets into the info record) and verbatim traces:
+0xC `EvAcpHandler: position: %d` (selector: stored to `this+0x5C` if 1,
`this+0x670` if 3 = home), +0xD `datum: %d` (≤1), +0x28 `home: %d` (≤1),
+0x1E `latitude_mode: %d` (≤1), +0x1F `longtiude_mode: %d` (≤1, firmware
typo), +0x20 `latitude_deg: %d` (≤90), +0x21 `latitude_min: %d` (≤60),
+0x22 `latitude_sec: %d` (u16 ≤6000), +0x24 `longitude_deg: %d` (≤180),
+0x25 `longitude_min: %d` (≤60), +0x26 `longitude_sec: %d` (u16 ≤6000).
Failure → trace "EvAcpHandler: wrong data in navi information"
(@0xA02F3E44) and the packed flags at +0x30 are cleared. Packed u32 bits:
bit7 datum, bit6 home, bit5 latitude_mode, bit4 longitude_mode, bit3
position selector [D]. Stored into the position object via sub_a03219C4
(u32 @pos+0x1A0), sub_a032198C (lat_sec u16 @pos+0x1A5), sub_a03219AC
(lon_sec u16 @pos+0x1AA) [D]. The record is sourced either from the coding
accessor (+0x90) or from the stored message at `this+0x8A4` [D].
Companion parser 0xA02F3E74 (trace "time string: %s") parses the timestamp:
4-digit year (window check `year-0x7C6 ≤ 0x3E` i.e. 1998–2060), then 2-digit
month (1–12), day (1–31), hour (≤0x17), min (≤0x3B), sec (≤0x3B); validated
date/time is stored with the position for the server report [I; report
builder per repo docs @0xA02D1DE0].

### 4.3 `+XNADPIDCTRL` (0xA03098F8)

- test `=?` → `+XNADPIDCTRL: (0,1)` (strings "(0,1)" @0xA03099E4,
  "+XNADPIDCTRL:" @0xA03099EC) [D].
- read `?` → `+XNADPIDCTRL: <value>` — format `"%s %d\r\n"` (@0xA0309A04),
  value from `sub_a034CC38` [D].
- set `=<n>`: param must be a digit string (`sub_a038140C`); value must be
  0 or 1 (`sub_a0333684`, persist via `sub_a034CB88`) → OK; else ERROR [D].
  Semantics: PID (peripheral interface device?) control enable [I].

### 4.4 `+XNADPIDAT` (0xA0309644) — AT-command proxy to other AT channels

Grammar (test string): `+XNADPIDAT: (1-2),("<AT Command>")` [D].
Set form: `AT+XNADPIDAT=<n>,"<AT command text>"`.
- n ∈ {1, 2} (3 also resolved by 0xA0330B3C: globals g_a0330B74/B78/B7C,
  container handle at obj+0x1178) [D].
- Requires XNADTRACE enabled first, else the response is exactly
  `ERROR: Enable XNADTRACE to see command response` (@0xA0309800) [D].
- No `,` → `ERROR: Incorrect number of parameters` (@0xA0309830) [D].
- Missing `<`/`>` → `ERROR: No command container found (<>)` (@0xA030987C) [D].
- The command text between `<` and `>` (≤0xF8 = 248 bytes) gets `\r`
  appended (@0xA03098A4) and is written into the target AT channel's
  transmit ring (per-container entries 0xD8 bytes, table base g_a02408C0,
  write pointer +0xB0) by 0xA0240758, which also kicks the SIO task [D].
- Container not enabled (+0x86 == 0) / busy → response
  `ERROR: glue_write: SIO_STAT_ERROR` (@0xA03098A8) [D].
- Success → `+XNADPIDAT: VT_<n>: <cmd>` (format `"%s VT_%d: %s"`
  @0xA03098CC); the proxied command's real response arrives later as
  `+XNADTRACE: …` URC lines (hence the XNADTRACE requirement) [D/I].
This is the mechanism by which the AV unit can drive modem-level AT commands
(dial strings etc.) on AT channels it does not directly own [I].

### 4.5 `+XNADTRACE`

Enable/disable is done through the CID/PID mechanism — verbatim traces at
0xA043D574/0xA043D57C: `cid_pid_enable_xnad_trace  %s %s` with outcomes
`disabled | enabled | failed | successfully` [D]. State = byte 0 of the XNAD
state object (RAM 0xB02644F4; requesting port handle at +4). When enabled,
sub_a039F2F8(text) sends any line prefixed `+XNADTRACE:` (@0xA039F358) as a
type-1 URC to that port [D]. The command handler itself (pump index 5,
0xA0309A10) stores the handle into obj+4 and parses an argument; the
decompile is partial [D/?].

### 4.6 `+XNADFS` (0xA0309A78)

- read `?`: two 1-byte config values (object g_a0309CB4 and +1; accessors
  sub_a0220A18/sub_a0219F24), response format `"%s %d%c%d"` (@0xA0309CC4) →
  `+XNADFS: <a><sep><b>` [D].
- test `=?`: `+XNADFS: (` (@0xA0309CD8) built with constants {0, 45 (0x2D),
  240 (0xF0), 41 (0x29)} via `"%s%d%c%d%"` — ranges include 0–45 and 0–240
  [I; exact full rendering not reconstructed [?]].
- set: one integer (≤240) or two comma-separated integers, each ≤240
  (0xF0), written to the two config slots [D]. Purpose: file-system / tuning
  parameters [I: name only].

### 4.7 `+XNADPWRCNT` (0xA0309CF8)

- read `?`: byte (obj+4) + dword (obj+0) from config object g_a0309EFC,
  response format `"%s %d%c%u\n"` (@0xA0309F1C region) →
  `+XNADPWRCNT: <v><sep><count>` [D].
- test `=?`: `+XNADPWRCNT: (0-1), (` (@0xA0309F1C; the string ends mid-range
  in flash — remainder built at runtime) [D/?].
- set: `AT+XNADPWRCNT=<0|1>[,<count>]`: first char must be '0' or '1'
  (1 byte → obj+4); optional second integer (dword → obj+0) [D]. Power
  counter / limit configuration [I: name only].

### 4.8 `+XNADFOTA` (brief)

Handler 0xA0309F40; response prefix `+XNADFOTA:` (@0xA030A134; read format
`"%s %d,%d"`). Package artefacts referenced verbatim: `MyUpdatePackage`,
`PkgInfoFile`, `lgr.bin`, `lgrObjBuffer`, `mvamgr.bkp` [D]. Progress URCs
emitted from the FOTA app (0xA03339C8, 0xA0333A54, 0xA03B3C20/0xA03B3C7C/
0xA03B3CE8, 0xA03EBCCC, 0xA03EBD3C) [D]. A minimal AV emulator only needs
plausible `?`/`=?` answers (e.g. ERROR / empty state) unless FOTA is
attempted [I].

## 5 Handshake / keepalive

- **No banner, version string or "ready" indication is pushed** when the AT
  port opens; nothing in the XNAD/ATC layer sends unsolicited data on link-up
  [D: absence — no such string among the XNAD/ATC strings; XNAD_TASK and its
  queue exist from boot (0xA02AE588), and the pump 0xA02DB5E0 blocks forever
  on the queue (pop timeout −1), i.e. there is no link poll timer] [D].
- The first exchange is expected to be the **navi's** first AT command
  (probably an ID/query like `AT+XNAD_DCM_Params_NAVI_ID?` etc. — the navi's
  exact boot sequence is navi-side [?]).
- Modem-line management exists and the TCU can raise DCD/DSR/CTS for the AT
  ports (`SIO: DCD-ON`, `SIO: lines_set …`, 0xA010A8C0) [D]; whether the AV
  unit requires a DCD edge to consider the link up [?].
- **USB health / DTC**: `DiagContinuous` monitors the USB state — traces
  `DiagContinuous::onCheckUsbState: bUsbStateChanged`, `usbErrCounter
  exceed`, `usbFixCounter exceed`, `USB setHwError failed %d`,
  `DiagContinuous::onDtcDetectionUpdate: USB setHwError failed %d`,
  `DiagContinuous::onSetUsbState: usbState changed / usbState = %d`
  (@0xA02BB078–0xA02BB8C8) and `Update latest USB Comm Error Status:
  TRUE/FALSE` (@0xA02E9220/0xA02E924C) [D]. Persistent USB-state errors set a
  hardware error (DTC path) and a recovery counter clears it [I]. Exact DTC
  numbers are CAN/diag-side and not in this dump [?].
- There is **no inactivity timeout** in the XNAD layer that would drop or
  reset the link when the navi stays silent [D: none in the pump/handlers;
  absence argument]. Any such requirement would be navi-side [?].

## 6 Data bearer (does the navi get internet through the TCU?)

**Yes — the TCU is the NAD and the firmware carries a complete dial-up/PPP
modem surface** [D]:

| Evidence | Address(es) |
|---|---|
| PDP context commands: `AT+CGDCONT=`, `AT+CGDCONT?`, response `+CGDCONT: %d,"%s","%s",` | 0xA0337988, 0xA041F458, 0xA0122F58 |
| Activation: `AT+CGACT=1, `, `AT+CGACT?`, `AT+CGACT=%d,%d` | 0xA03FB160, 0xA03FB148, 0xA0453740 |
| GPRS attach: `AT+CGATT=1`, `AT+CGATT=0` | 0xA041F264, 0xA041F258 |
| DNS: `AT+XDNS=`, `AT+XDNS?`, response `+XDNS: %d, ` | 0xA041F33C, 0xA041F324, 0xA012323C |
| PPP dial strings: `*99*#`, `*99**#`, `*99***#` | 0xA0132448–0xA0132458 |
| GPRS status URC: `+XGPRSINFO: %d,%d,%d` / `%d,0` / `%d,1,%d` / `0` | 0xA01234A0–0xA01234E4 |
| ATC config names `cgdcont`, `cgdcont_parameter2..5`, `XGPRSINFO`, `CGACT` | 0xA0330FC4, 0xA055E13A–0xA055E601, 0xA0331280, 0xA0331070 |
| PPP in the SIO layer: `SIO: UL-PPP: chkerr and drop`, `SIO: UL-PPP: lenerr and drop`, `SIO: DL-PPP: FRAME DISCARDED`, `SIO: DL-IP_RAW: PACKET DISCARDED` | 0xA010AB80, 0xA0131B20, 0xA0131724 |
| TCP/IP stack above SIO: `lwip_sio_ipraw_handler`, `ipraw_output`, `gethostbyname`, `setnameservers` | 0xA02DCE0C, 0xA030C088, 0xA030C420, 0xA03ED934 |

Interpretation for the replacement: the navi expects a **standard modem AT
surface** on its port (or reaches other channels via `+XNADPIDAT`): PDP
define/activate/attach, DNS query, `ATD*99…`-style PPP dial, then raw PPP
frames on the same port; the TCU bridges them to the cellular stack and
reports `+XGPRSINFO` / `NO CARRIER`-class events. APN and carrier parameter
sets are coding items (1–15 per repo docs) [I]. A pragmatic replacement can
either (a) emulate this modem surface and hand the navi a real IP path
(NAT/APN to the internet), or (b) answer the bearer commands with errors and
keep only the `+XNAD` identity/navi-info traffic — sufficient only if the
AV unit tolerates losing online services [I].

## 7 USB descriptors

Recovered statically:
- Device composition (UTF-16LE string descriptors): Manufacturer
  `Comneon GmbH`, Product `Comneon: 2 CDC and 1 MS.`, interface strings
  `CDC Communication Interface`, `CDC Data Interface`, `CDC
  Communication-only Interface`, `Trc`; active configuration string
  `cfg1: ACM w/ BULK and Dbg/Trc` [D strings]. ⇒ composite 2× CDC-ACM
  (BULK data) + 1× Mass Storage; TCU = USB device (function stack:
  `usb/func/hal/...` strings) [D].
- Descriptor tree construction: 0xA00BE004 builds the object tree at boot —
  allocates nodes (sub_a024544C, 0x14/0x10 bytes), fills lengths from a
  config object's bytes +4/+5/+6, calls constructor sub_a0243454 (config)
  and sub_a0242270 (device object, Thumb: allocates 0x80-byte object, stores
  name 0xA0558A3C / string table 0xA0557950, registers with RAM globals
  0xB000ED48 / 0xB03BA7C4, callback 0xA0101081), then sub_a0245164(node,
  dev, 0x0E000000) [D]. These constructors are **generic C++ object
  plumbing — no `mov #imm` descriptor-byte fills (18/9/7-byte struct writes)
  are visible in them**; the numeric descriptor fields (idVendor, idProduct,
  bcdUSB, endpoint numbers/sizes) are filled deeper in the virtual-dispatch
  stack and are **not statically recovered** [?]. No `idVendor`/`idProduct`
  configuration strings exist and the RW-init image (which would hold
  initialised descriptor constants) is not recoverable per NOTES §11 [D/?].
- Working assumption (unchanged from repo docs): VID/PID likely Comneon/
  Infineon defaults and possibly irrelevant to a class-driven host — but
  **only a USB capture against the real AV unit settles it** [?].

## 8 Replacement checklist (what the ESP32-S3 device must implement)

USB device side:
1. CDC-ACM composite device; enumerate fast; consider that the host (AV
   unit) is master and may expect DCD asserted [?].
2. Respond to standard AT plumbing: `AT` → `OK`, `ATE0/1`, `ATV0/1`, `ATQ0/1`,
   `AT+CMEE?`; responses framed `\r\n…\r\n` + final `\r\nOK\r\n` /
   `\r\nERROR\r\n` [D framing].

`+XNAD` family (single `AT+XNAD…` entry; sub-command + `?`/`=`/`=?` forms):
3. Identity queries (read forms, exact response strings from §4.1):
   `_DCM_Params_NAVI_ID?`, `_DCM_Params_VIN?`, `_DCM_Params_DCM_ID?`,
   `_DCM_Params_DCM_VER?`, `_DICCIDSER?` — all values come from
   coding/NVM at runtime (no firmware defaults to hardcode; feed them from
   the car's coding data).
4. EV parameters: `_DCM_Params_CHG_HIST?` (0–3), `_DCM_Params_PRE_AC_HIST?`,
   `_DCM_Params_EV_SVC?` → `%d,%d,%d`; sets if the AV unit writes them.
5. `_DCM_Params_DCM_ID?` / `_DCM_VER?` must not error (the server-message
   validators check identity in order VIN → DCM_ID → NAVI_ID (only if coded
   as navi) → ICCID; NAVI_ID required only when `AUDIO_TYPE` coding selects
   `TYPE_NAVI_SYSTEM_USB`, decoded at 0xA02F8CC4) [D].
6. `AT+XNAD_NAVI_Info_sent=<14 params>` (§4.2) — accept, validate ranges,
   store position + timestamp; answer OK.
7. Call-control indications: emit `+XNAD_{Ecall,ACNcall,servicecall}_…`
   URC lines when eCall state changes (or never, if eCall is unused — but
   keep the strings known to the navi via `=?`-style answers where asked).
8. Misc commands the AV unit may poke: `+XNADPWRCNT`, `+XNADPIDCTRL`
   (accept set 0/1, echo read), `+XNADFS`, `+XNADTRACE` (accept enable;
   when enabled prefix echoed responses with `+XNADTRACE:`), `+XNADPIDAT`
   (implement the container write or answer the exact ERROR strings),
   `+XNADFOTA` (answer, never start).
9. Data bearer (only if online services are wanted): PDP
   `+CGDCONT/+CGACT/+CGATT`, `+XDNS`, `ATD*99…` → PPP; or consistent
   ERRORs if not provided [I].
10. Unknown `AT+XNAD…` names → `ERROR` (table lookup returns −1 → the pump
    sends result 2 [D: sub_a02db784 path / 0xA030C834 return 0xFFFFFFFF]).

Only a USB capture can settle: active +XSIO variant/port, VID/PID, bcdUSB,
endpoint map/speeds, the AV unit's exact boot-time command sequence and its
tolerance to missing data-bearer services.

## 9 Open items

- [?] Values of the 29-entry XNAD sub-command name table (RAM 0xB000F240,
  runtime-built; RW-init not recoverable). Name set inferred from handlers'
  response strings + public nissan-leaf-tcu string list.
- [?] Which CDC port the AV unit binds (active `+XSIO` variant) and whether
  the AV host matches by class or VID/PID.
- [?] VID/PID/bcdUSB/endpoint numbers (constructed, not static).
- [?] Receiver of XNADAT_INFO_IND type 1 (URC) in the ATC SDL environment
  (function not individually identified; behaviour = push line, standard).
- [?] Semantics of +XNADFS / +XNADPWRCNT values (read/write NVM-backed
  config objects; purposes inferred from names only).
- [?] The two `%02d` values in `+XNAD_DCM_Params_DCM_VER` (helpers
  0xA03EEFC / 0xA03EEED0) — runtime-derived, likely day/month.
- [?] Exact full test (`=?`) renderings for `+XNADFS` (constants 0/45/240/41).
- [?] AV unit's boot sequence and silence/keepalive tolerance (navi side).
- [?] DTC number for "USB comm" (CAN/diag side, not in this dump).

## 10 Evidence index (function → role)

| Address | Role |
|---|---|
| 0xA04A2C3C / 0xA04A309C | ATC command-name list / `ATC_XNAD` entry (name string 0xA055EBC4) |
| 0xA03735A0 | ATC_XNAD callback: queues {handle, text} to XNAD task |
| 0xA02AE588 | XNAD_TASK creation ("XNAD_TASK", "XNAD_mbox", "xnad abort") |
| 0xA02DB5E0 | XNAD pump: parse → lookup → dispatch switch 0–28 |
| 0xA030C740 | Line parser: sub-command name, action 0/1/2/3/4, params |
| 0xA030C834 / 0xA030CBD4 | Name-table lookup (29 entries @ RAM 0xB000F240) / bare-command echo-to-trace |
| 0xA030C8E8 | Generic family handler (+ form filters; flags[handle]=1) |
| 0xA033B638/654/668 → 0xA036B628/0xA036B560/0xA036B714 | Set / read / test dispatchers of the generic family |
| 0xA00F0BB0 / 0xA01079B4 | XNADAT_INFO_IND senders (response / URC type) |
| 0xA030C874 | Indication emitter (10-slot flags RAM 0xB0283638) |
| 0xA02CDDE4 (+0xA02F606C, 0xA02F65A0, 0xA02F6D68, 0xA02F73B4, 0xA02F9438, 0xA02F961C, 0xA02F9834, 0xA031E4D8) | Call-control URC emitters (EuEcall.cpp / AudioManagement.cpp) |
| 0xA038ED68 / 0xA038F4F0 | NAVI_ID get / set |
| 0xA038F0A4 / 0xA038FE18 | VIN get / set(=ERROR) |
| 0xA038EBF8 | DCM_ID get (0x5B+0x5A) |
| 0xA038EF48 | DCM_VER get (0x57) |
| 0xA038EA14 / 0xA038FC84 | CHG_HIST get (0x2C) / set (pid,pwd → coding 0x2A) |
| 0xA038EE54 | PRE_AC_HIST get (0x2D) |
| 0xA038F1B8 / 0xA038F29C | EV_SVC get (0x2B) / set |
| 0xA038EB04 | DICCIDSER get (SIM ICCID) |
| 0xA038F6CC | NAVI_Info_sent set (14-param navi info) |
| 0xA038FE40 / 0xA038FE80 | Index 27 execute / GSM-GPRS reset counters |
| 0xA02F3A10 / 0xA02F3E74 | EvAcpHandler: navi-info validation + position store; time-string parser |
| 0xA0309644 | +XNADPIDAT (AT proxy; containers 0xA0330B3C, writer 0xA0240758) |
| 0xA03098F8 | +XNADPIDCTRL |
| 0xA0309A10 / 0xA039F2F8 | TRACE state / +XNADTRACE URC emitter |
| 0xA0309A78 / 0xA0309CF8 / 0xA0309F40 | +XNADFS / +XNADPWRCNT / +XNADFOTA |
| 0xA02F8CC4 | AudioManagement: AUDIO_TYPE coding → system type (navi gating) |
| 0xA037F9B8 | +XSIO set-param parser / port-name resolver (/USBCDC/0→0 …) |
| 0xA0472CE0 region | +XSIO variant/port tables (variants 0–6) |
| 0xA0129C3C | `+XSIO: %d, *%d` response |
| 0xA00BE004 / 0xA0243454 / 0xA0242270 | USB descriptor object-tree constructors (no numeric immediates recovered) |
| 0xA02BB078–0xA02BB8C8, 0xA02E9220 | DiagContinuous USB-state monitoring / DTC path |
| ~0xA0232900 / 0xA00C2134 / 0xA01F1BD4 | ATC result-code framing strings |

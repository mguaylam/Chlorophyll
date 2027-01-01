# TCU ↔ navigation unit protocol (USB)

Internal link between the TCU and the AV (navigation) unit — the `+XNAD*`
AT family over a USB CDC serial port. This page describes the **stock TCU
behaviour** so the replacement (ESP32-S3 as USB **device**) can keep the
original AV unit working. Platform context: [stock-tcu-platform.md](stock-tcu-platform.md),
coding reference: [stock-tcu-coding.md](stock-tcu-coding.md), EV application
side: [stock-tcu-ev-apps.md](stock-tcu-ev-apps.md), connector: [pinout.md](../pinout.md),
[hardware.md](../hardware.md), general RE method: [firmware-findings.md](firmware-findings.md).

> **Update 2026-12.** The command layer is now fully recovered from the
> decompilation (SW 06.42R): dispatch structure, every `+XNAD` handler with
> parameter grammar and response format, the indication direction, and the
> data-bearer surface. Remaining unknowns are physical/electrical (USB
> descriptors, active port routing) and the AV unit's own behaviour — see
> "To verify". Markers: `[VERIFIED: decomp @0xA0xxxxxx]` = read in decompiled
> code (function entry address); `[VERIFIED: bytes @0x…]` / `[VERIFIED:
> firmware strings]` = read from the image; `[TO CONFIRM: inference — …]` =
> interpretation; `[TO MEASURE: …]` = needs hardware; `[TBD]` = unknown.

## 1 Physical layer

- USB through the M68 connector `[TO CONFIRM: service manual]` — pinout in
  [pinout.md](../pinout.md). Link speed: full speed, inferred from the endpoint sizes (§10)
  `[TO CONFIRM]`.
- **The USB peripheral is integral to the TCU's baseband SoC** (Infineon
  PMB8876 / SGOLD2): the firmware carries the full Comneon/Infineon USB
  **device** ("function") stack (`usb/func/hal/...` paths)
  `[VERIFIED: firmware strings]`. So the **TCU is the USB device and the AV
  unit is the host**; the ESP32-S3 must act as a USB **device**.
- USB class: a **CDC composite** — "Comneon: 2 CDC and 1 MS." with interface
  strings `CDC Communication Interface`, `CDC Data Interface`,
  `CDC Communication-only Interface`, `Trc`, active configuration string
  `cfg1: ACM w/ BULK and Dbg/Trc` `[VERIFIED: UTF-16LE string descriptors]`.
  CDC ports surface as `/USBCDC/0` and `/USBCDC/1` in the firmware
  `[VERIFIED: firmware strings @0xA037FAEC, @0xA037FAF8]`, plus OS device
  files `USBDev`, `USBCtrl`, `USBOtg`, `USBIfc0..5` `[VERIFIED: firmware
  strings]`.
- **Logical-channel routing is configurable (`+XSIO`)**: seven variants map
  the logical channels AT / Trace / Other onto physical ports `UART0..2`,
  `USB0`, `USB1` `[VERIFIED: firmware strings @0xA055C448–0xA055C544]`.
  Verbatim: Variant 0: AT=UART0,USB1; Trace=USB0; Other=UART1,UART2 ·
  Variant 1: AT=UART0,USB0,USB1; Trace=UART1; Other=UART2 · Variant 2:
  AT=UART0,UART2,USB1; Trace=USB0; Other=UART1 · Variant 3: AT=UART0,USB0,
  USB1; Trace=UART1; Other=UART2 · Variant 4: AT=UART0,UART2,USB0,USB1;
  Trace=UART1 · Variant 5: AT=USB0,USB1; Trace=UART0; Other=UART1,UART2 ·
  Variant 6: AT=USB0,USB1,UART1; Trace=UART0; Other=UART2. The port-name
  resolver maps `/USBCDC/0`→0, `/USBCDC/1`→1, `/app/1`→2, else 3
  `[VERIFIED: decomp @0xA037F9B8]`. `AT+XSIO?` answers `+XSIO: %d, *%d`
  `[VERIFIED: bytes @0xA0129C60]`.
- **Which CDC port carries the navi's AT traffic is not statically
  decidable.** The active variant is runtime state in RAM; it is **not** a
  coding item (no SIO/XSIO entry in the coding table — see
  [stock-tcu-coding.md](stock-tcu-coding.md)) `[TO CONFIRM: inference —
  absence of a coding-store hit; maybe set by an internal default]`. Settle
  with `AT+XSIO?` on a live TCU or a USB capture `[TO MEASURE: +XSIO? /
  capture]`.

## 2 Command layer structure

> **Update 2026-12 (corrects the earlier "one handler per command string"
> reading).** There is a **single ATC command `ATC_XNAD`** (name table entry
> @0xA04A309C, string `ATC_XNAD` @0xA055EBC4) `[VERIFIED: bytes + decomp]`.
> Its callback only queues the received line for a dedicated task; the
> sub-command (the text after `+XNAD`, e.g. `_DCM_Params_VIN`, `FS`,
> `PIDAT`) and the form (`?` read / `=` set / `=?` test / bare execute) are
> parsed there.

- The callback (0xA03735A0) enqueues `{handle, text}`; the **`XNAD_TASK`**
  (task `XNAD_TASK`, mailbox `XNAD_mbox`, created @0xA02AE588) drains the
  queue in a pump (0xA02DB5E0) that blocks forever when idle — no polling
  timer `[VERIFIED: decomp]`.
- Parsing (0xA030C740): sub-command name copied (≤63 chars), form determined
  (`=` → set, `?` → read, `=?` → test, bare → execute), parameters copied to
  a 250-byte buffer `[VERIFIED: decomp]`.
- Name→index lookup in a **29-entry table** (0xB000F240; lookup 0xA030C834,
  dispatch switch 0–28 in the pump) `[VERIFIED: decomp]`. The table is in the
  compressed RAM image that the start-up code expands; it was read from there
  (update 2026-12, `tools/tcu_re_scripts/fw_ram_image.py`)
  `[VERIFIED: bytes @0xB000F240]`. It is listed in §4.0.
- The stored names are lowercase and the comparison is exact, with no case
  folding in this path; since the TCU's own responses use mixed case, folding
  presumably happens earlier in the AT parser `[TO CONFIRM: inference]`.
- Results travel back to the AT layer as the signal **`XNADAT_INFO_IND`**
  (senders 0xA00F0BB0 for command responses, 0xA01079B4 for unsolicited
  lines; message carries handle, result, text; result 2 = error)
  `[VERIFIED: decomp]`. The AT layer frames them like any other response
  (next section). Handler-side result state: 1 = OK, 2 = error
  `[VERIFIED: decomp @0xA038C60C callers]`.
- Unknown sub-command names → `ERROR` (lookup returns −1 → error result)
  `[VERIFIED: decomp @0xA02DB784]`.

## 3 AT framing

Standard 3GPP AT behaviour over the CDC port `[VERIFIED: bytes — result-code
format strings "%c%cOK%c%c", "%c%cNO CARRIER%c%c", "0%c%c" @~0xA0232900,
literal "\r\nOK\r\n" @0xA00C2134, "+CME ERROR: %d"/"+CME ERROR: %s"
@0xA01F1BD4/@0xA01F1BE4]`:

- Command lines CR-terminated; echo controlled by `ATE0`/`ATE1` as usual (no
  navi-specific handling; an `ATE0\r` literal in app code shows the stack
  turns echo off programmatically elsewhere) `[VERIFIED: firmware strings]`.
- Information responses are wrapped `\r\n<line>\r\n`; final result
  `\r\nOK\r\n` or `\r\nERROR\r\n` (numeric `ATV0` forms via the `%c%c`
  parameterised strings).
- The `+XNAD` response texts themselves contain no CR/LF — the AT layer adds
  the framing. A few read-out formats embed terminators themselves
  (`+XNADPIDCTRL: <v>\r\n`, `+XNADPWRCNT: …`) `[VERIFIED: bytes @0xA0309A04,
  @0xA0309F1C region]`.
- Unsolicited lines (indications) are pushed without a final result code.
- When `+XNADTRACE` mode is enabled, command responses are additionally
  echoed as `+XNADTRACE: …` indication lines `[VERIFIED: decomp @0xA039F2F8]`.

## 4 Command catalogue

Directions: **→TCU** = navi sends, TCU answers; **TCU→** = unsolicited
indication from the TCU. Coding sources reference
[stock-tcu-coding.md](stock-tcu-coding.md) ids.

### 4.0 Complete sub-command table

As stored in the firmware (index: name after `+XNAD`)
`[VERIFIED: bytes @0xB000F240]`. "Works" lists the forms that reach a real
handler; everything else answers `ERROR`
`[VERIFIED: disasm @0xA030C8E8, @0xA036B560, @0xA036B628, @0xA036B714]`.

| Index | Name | Works |
|---|---|---|
| 0 / 1 | `fs` / `pwrcnt` | see §4.1 |
| 2 | `picdisable` | nothing |
| 3 | `t` | prints its parameters to the trace console |
| 4 / 5 / 6 / 7 | `fota` / `trace` / `pidctrl` / `pidat` | see §4.1 |
| 8 | `_dcm_status` | nothing |
| 9 / 10 | `_ecall_status` / `_ecall_start_acknowledge` | nothing |
| 11 / 12 | `_acncall_status` / `_acncall_start_acknowledge` | nothing |
| 13 / 14 | `_servicecall_status` / `_servicecall_start_acknowledge` | nothing |
| 15 | `_navi_info_sent` | set, test |
| 16 | `_dcm_params_navi_id` | read, set |
| 17 / 18 / 19 | `_dcm_params_vin` / `_dcm_params_dcm_id` / `_dcm_params_dcm_ver` | read |
| 20 | `_dcm_params_pin` | **set** (user id and password) |
| 21 | `_dcm_params_chg_hist` | read, test |
| 22 | `_dcm_params_pre_ac_hist` | read |
| 23 | `_dcm_params_ev_svc` | read, set, test |
| 24 / 25 | `_read_dtcs` / `_reset_dtcs` | nothing |
| 26 | `_diccidser` | read |
| 27 | `_driver_information_send_permission` | execute: OK + internal event |
| 28 | `_dcm_reset` | execute: checks a "GSM/GPRS reset enabled" flag first |

So the navi can be written to expect status, acknowledge and DTC commands that
this firmware (06.42R) recognises but refuses.

### 4.1 Commands (→TCU)

| Command | Forms | Parameters / grammar | Source / effect | Response |
|---|---|---|---|---|
| `AT+XNAD_DCM_Params_NAVI_ID?` / `=` | read, set | read: none · set: 1–12 chars | coding id 0x27, 14 B | read: `+XNAD_DCM_Params_NAVI_ID:"%s"` · set: OK ("Same navi id, not set" if unchanged) |
| `AT+XNAD_DCM_Params_VIN?` / `=` | read; set rejects | read: none | coding id 0x29, 17 B; all-0x0F fill = unset → empty string | `+XNAD_DCM_Params_VIN:"%s"`; set → ERROR |
| `AT+XNAD_DCM_Params_DCM_ID?` | read | none | coding id 0x5B (4 B) + 0x5A (8 B), concatenated | `+XNAD_DCM_Params_DCM_ID:"%s%s"` |
| `AT+XNAD_DCM_Params_DCM_VER?` | read | none | coding id 0x57, 3 B (0 bytes → space) + two runtime counters | `+XNAD_DCM_Params_DCM_VER:"%s000%02d%02d"` |
| `AT+XNAD_DCM_Params_PIN=` | set | `<pid>,<pwd>`, two strings ≤16 chars | writes coding id 0x2A, 34 B: the **login the TCU sends to the server** `[TO CONFIRM: inference]`. (Corrected 2026-12: this was attributed to `CHG_HIST=`) | OK |
| `AT+XNAD_DCM_Params_CHG_HIST?` / `=?` | read, test | none | coding id 0x2C, 1 B (0–3) | read: `+XNAD_DCM_Params_CHG_HIST:%d` · test: `+XNAD_DCM_Params_CHG_HIST=(0-3)` |
| `AT+XNAD_DCM_Params_PRE_AC_HIST?` | read (test) | none | coding id 0x2D, 1 B; read triggers an internal EV refresh event | `+XNAD_DCM_Params_PRE_AC_HIST:%d` |
| `AT+XNAD_DCM_Params_EV_SVC?` / `=` | read, set | `(0,1),(0-1440),(0,1)` — flag, minutes ≤1440, flag | coding id 0x2B, 12 B (flag, u32 minutes, flag); set also stores a "not-plug-in timer" value | read: `+XNAD_DCM_Params_EV_SVC:%d,%d,%d` |
| `AT+XNAD_DICCIDSER?` | read | none | SIM ICCID | `+XNAD_DICCIDSER:"%s"` |
| `AT+XNAD_NAVI_Info_sent=` / `=?` | set, test | 14 comma params — see §5 | stored; position/time re-used for server reports | test: ranges string (§5) |
| `AT+XNADFS` | read, set, test | set: 1–2 integers ≤240 | NVM-backed config pair | `+XNADFS: <a><sep><b>`; test prints a ranges list (constants 0/45/240/41) |
| `AT+XNADPWRCNT` | read, set, test | set: `<0|1>[,<count>]` | power-counter config (byte + dword, NVM-backed) | `+XNADPWRCNT: <v><sep><count>`; test: `+XNADPWRCNT: (0-1), (…` |
| `AT+XNADPIDCTRL` | read, set, test | set: `0` or `1` | PID-control enable flag | read: `+XNADPIDCTRL: <v>` · test: `+XNADPIDCTRL: (0,1)` |
| `AT+XNADPIDAT=<1|2>,"<ATCMD>"` | set | port 1–2, AT command in angle brackets ≤248 chars | proxies the command (CR appended) into AT channel 1/2's transmit stream | `+XNADPIDAT: VT_<n>: <cmd>`; errors: `ERROR: Enable XNADTRACE to see command response`, `ERROR: Incorrect number of parameters`, `ERROR: No command container found (<>)`, `ERROR: glue_write: SIO_STAT_ERROR` |
| `AT+XNADTRACE` | (enable via CID/PID) | — | toggles verbose echo of command responses as `+XNADTRACE:` lines (`cid_pid_enable_xnad_trace … enabled/disabled/failed/successfully`) | — |
| `AT+XNADFOTA…` | forms | package handling (`MyUpdatePackage`, `PkgInfoFile`, `lgr.bin`, …) | FOTA session control | `+XNADFOTA: <d>,<d>`; progress indications |

Handler addresses (SW 06.42R): NAVI_ID 0xA038ED68 / 0xA038F4F0 · VIN
0xA038F0A4 / 0xA038FE18 (always ERROR) · DCM_ID 0xA038EBF8 · DCM_VER
0xA038EF48 (set is a dead debug stub) · PIN 0xA038FC84 · CHG_HIST 0xA038EA14 ·
PRE_AC_HIST 0xA038EE54 · EV_SVC 0xA038F1B8 / 0xA038F29C · DICCIDSER
0xA038EB04 · NAVI_Info_sent 0xA038F6CC · FS 0xA0309A78 · PWRCNT 0xA0309CF8 ·
PIDCTRL 0xA03098F8 · PIDAT 0xA0309644 · TRACE 0xA0309A10 / 0xA039F2F8 ·
FOTA 0xA0309F40 `[VERIFIED: decomp]`. Set/read/test dispatchers 0xA036B628 /
0xA036B560 / 0xA036B714 behind wrappers 0xA033B638/0xA033B654/0xA033B668
`[VERIFIED: decomp]`.

Form availability (which of `?` / `=` / `=?` succeed per sub-command) is
enforced by per-index filters in the generic handler 0xA030C8E8
`[VERIFIED: decomp]`; the name↔index binding is §4.0.

### 4.2 Indications (TCU→navi, unsolicited)

> **Update 2026-12 (corrects the earlier "call-control commands" reading).**
> The twelve strings `+XNAD_{Ecall,ACNcall,servicecall}_{start_request,
> end_request,go_to_voice,go_to_data}` are **emitted by the TCU**, never
> parsed: the eCall state machine (source paths
> `…\rhapsody\model\Svt\Target\EuEcall.cpp`, `AudioManagement.cpp`) calls an
> emitter (0xA030C874) that fans the line out to the AT port(s)
> `[VERIFIED: decomp @0xA02CDDE4 and call sites 0xA02F606C…0xA02F9978,
> 0xA031E4D8]`. Nearby traces, verbatim: "Send E-Call Start Request to IT
> Master", "Send ACN Call Start Request to IT Master", "Send service Call
> Start Request to IT Master", "no need to wait for ACK from ITM".

| Indication | Meaning |
|---|---|
| `+XNAD_Ecall_start_request` / `+XNAD_ACNcall_start_request` / `+XNAD_servicecall_start_request` | an emergency / automatic-collision / service call session is starting |
| `+XNAD_…_end_request` (×3) | the session ended |
| `+XNAD_…_go_to_voice` (×3) | session switches data → voice |
| `+XNAD_…_go_to_data` (×3) | session switches voice → data |
| `+XNADTRACE: <line>` | verbose echo (when enabled) |
| `+XNADFOTA: …` | FOTA progress |

## 5 `+XNAD_NAVI_Info_sent` — the navi's info message

`AT+XNAD_NAVI_Info_sent=` takes 14 comma-separated parameters
(test string @0xA05062CC, verbatim:
`+XNAD_NAVI_Info_sent:(0,1),(0,1),(20000101000000-23001231235959),(0,1),(0,1),(0-90),(0-60),(0-6000),(0-180),(0-60),(0-6000),(0,1),(0-1023),(0-1023)`)
`[VERIFIED: bytes]`; parser 0xA038F6CC `[VERIFIED: decomp]`):

| # | Parameter | Range |
|---|---|---|
| 1 | datum flag | 0–1 |
| 2 | home flag | 0–1 |
| 3 | timestamp `YYYYMMDDHHMMSS` | 20000101000000–23001231235959 |
| 4 | flag | 0–1 |
| 5 | flag | 0–1 |
| 6 | latitude degrees | 0–90 |
| 7 | latitude minutes | 0–60 |
| 8 | latitude seconds | 0–6000 |
| 9 | longitude degrees | 0–180 |
| 10 | longitude minutes | 0–60 |
| 11 | longitude seconds | 0–6000 |
| 12 | flag | 0–1 |
| 13 | value | 0–1023 |
| 14 | value | 0–1023 |

A range violation aborts the parse and the command errors out
`[VERIFIED: decomp]`. The server-report side re-validates the same structure
field by field (parser 0xA02F3A10; traces verbatim: `EvAcpHandler: position:
%d`, `datum: %d`, `home: %d`, `latitude_mode: %d`, `longtiude_mode: %d`
(firmware typo), `latitude_deg: %d`, `latitude_min: %d`, `latitude_sec: %d`,
`longitude_deg: %d`, `longitude_min: %d`, `longitude_sec: %d`; on failure
"EvAcpHandler: wrong data in navi information") and stores the position —
selector 1 → current-position object, selector 3 → home object — with the
timestamp parsed by 0xA02F3E74 (trace "time string: %s"; year window check
1998–2060, month 1–12, day 1–31, hour ≤23, min/sec ≤59)
`[VERIFIED: decomp]`. Lat/lon seconds are stored as u16 alongside a packed
flag word `[VERIFIED: decomp @0xA03219C4/0xA032198C/0xA03219AC]`.

## 6 What the TCU does for the navi — and what it does NOT

Decompiling the navi data path settles the scope question: **rich content
(Google/POI search, charging-station lists, weather, traffic) does not pass
through this TCU and is not in the dump** — a strings sweep finds no such
handlers `[VERIFIED: strings — 0 content handlers]`. That content is handled
by the **navigation unit's own software** talking to the server; the TCU
plays two roles:

1. **Position reporter (navi → TCU → server).** `EvAcpHandler` (0xA02F3A10)
   validates the navi info delivered by `+XNAD_NAVI_Info_sent` — position,
   datum, home, latitude/longitude (mode/deg/min/sec) with the range checks
   above — and the report builder (0xA02D1DE0) assembles a CARWINGS message:
   vehicle descriptor + destination + source + time stamp + navi position +
   authentication `[VERIFIED: decomp @0xA02F3A10, @0xA02D1DE0]`.
2. **Data bearer / NAD (Network Access Device).** The navi opens its own IP
   session *through* the TCU's modem: `BspNwaDial` returns `IP/DNS1/DNS2`,
   APN and carrier parameter sets (1–15) are coded, and `+XNAD` literally
   means Network Access Device `[VERIFIED: strings + decomp]`. See §8.

Identity checks in the server-message validators run in a fixed order —
VIN → DCM_ID → (NAVI_ID *only if navi-type*) → ICCID — otherwise logging
"No need to check NAVI ID because the current audio type is not
TYPE_NAVI_SYSTEM_USB" `[VERIFIED: decomp @0xA02BF9DC, @0xA02ED610,
@0xA031A338]`. Error codes: **0x17** = no VIN, **0x05** = missing DCM_ID /
NAVI_ID / content error, **0x1B** = authentication failure
`[VERIFIED: decomp]`.

## 7 Navi presence is gated by the AUDIO_TYPE coding

The TCU only expects a navigation unit when its `AUDIO_TYPE` coding says so.
`AudioManagement` reads the `AUDIO_TYPE` value from the coding store
(getCodingItem call at 0xA02F8CC4) and decodes bits **[3:2]** (`(val & 0xf)
>> 2`) `[VERIFIED: decomp @0xA02F8CC4]`:

| Decoded value | System type (trace strings, verbatim) | Internal mode byte |
|---|---|---|
| 0 | `TYPE_NON_NAVI_SYSTEM` | 0 |
| 1 | audio system (no BTHF) | 3 |
| 2 | audio system (BTHF) | 1 |
| 3 | `TYPE_NAVI_SYSTEM_USB` (only if a BTHF flag reads 1, else falls back to non-navi) | 2 |

Consequently the **`NAVI_ID` is only required when the unit is coded as
`TYPE_NAVI_SYSTEM_USB`**. Coding details: [stock-tcu-coding.md](stock-tcu-coding.md).
A replacement that wants to omit the navi can leave `AUDIO_TYPE` non-navi and
the `NAVI_ID` check is skipped entirely `[VERIFIED: decomp]`.

## 8 Data bearer: the navi gets internet THROUGH the TCU

> **Update 2026-12 (resolves the earlier open question about PPP / second
> port).** The firmware carries the complete dial-up/GPRS modem surface, so
> the replacement must act as a **dial-up modem (NAD)** for the navi's data
> session — not just answer `+XNAD` queries.

Evidence, all `[VERIFIED: firmware strings]` unless noted:

| Surface | Strings (addresses) |
|---|---|
| PDP context | `AT+CGDCONT=` @0xA0337988, `AT+CGDCONT?` @0xA041F458, response `+CGDCONT: %d,"%s","%s",` @0xA0122F58 |
| Activation | `AT+CGACT=1, ` @0xA03FB160, `AT+CGACT?` @0xA03FB148, `AT+CGACT=%d,%d` @0xA0453740 |
| GPRS attach | `AT+CGATT=1` @0xA041F264, `AT+CGATT=0` @0xA041F258 |
| DNS | `AT+XDNS=` @0xA041F33C, `AT+XDNS?` @0xA041F324, `+XDNS: %d, ` @0xA012323C |
| PPP dial | `*99*#` @0xA0132448, `*99**#` @0xA0132450, `*99***#` @0xA0132458 |
| Status URC | `+XGPRSINFO: %d,%d,%d` / `%d,0` / `%d,1,%d` / `0` @0xA01234A0–0xA01234E4 |
| ATC config | `cgdcont`, `cgdcont_parameter2..5`, `XGPRSINFO`, `CGACT` (ATC config names) @0xA0330FC4, 0xA055E13A…0xA055E601, 0xA0331280, 0xA0331070 |
| PPP in the serial layer | `SIO: UL-PPP: chkerr and drop`, `SIO: DL-PPP: FRAME DISCARDED`, `SIO: DL-IP_RAW: PACKET DISCARDED` @0xA010AB80, 0xA0131B20, 0xA0131724 |
| IP stack | lwIP `ipraw`/`gethostbyname`/`setnameservers` @0xA02DCE0C, 0xA030C420, 0xA03ED934 `[VERIFIED: decomp]` |

So on its CDC port the navi sees a **standard modem AT surface**: define and
activate a PDP context, attach, query DNS, dial `ATD*99…`, then raw PPP
frames over the same port, with `+XGPRSINFO` status indications. The navi
can also drive modem-level AT commands on AT channels it does not own via
`AT+XNADPIDAT=<1|2>,"<ATCMD>"` (0xA0309644: the text is CR-terminated and
written into the target channel's transmit ring by 0xA0240758; per-channel
entries of 0xD8 bytes) `[VERIFIED: decomp]`. Whether the navi uses its own
port directly or the PIDAT proxy for the data call is
`[TO CONFIRM: capture]`.

Pragmatic replacement options: (a) emulate this modem surface and give the
navi a real IP path (NAT over the LTE module), or (b) answer the bearer
commands with consistent errors and keep only identity + navi-info traffic —
viable only if the AV unit tolerates losing online services
`[TO CONFIRM: bench test]`. Session-level behaviour (server endpoints the
navi targets) is covered by [stock-tcu-session.md](stock-tcu-session.md).

## 9 Handshake / keepalive

- **No banner, version string or "ready" indication is sent when the AT port
  opens.** The XNAD task and its queue exist from boot; the pump blocks
  forever when idle — there is no link poll timer and no inactivity timeout
  in the XNAD layer `[VERIFIED: decomp @0xA02AE588, @0xA02DB5E0; absence
  argument]`. The first exchange is driven by the navi
  `[TO CONFIRM: capture — the AV unit's boot sequence is not in this
  firmware]`.
- The SIO layer manages modem status lines and can assert DCD/DSR/CTS for
  the AT ports (traces `SIO: DCD-ON`, `SIO: DCD-OFF`, `SIO: lines_set 1:
  dsr=%d, cts=%d, dcd=%d, ri=%d, ul-fl=%d` @0xA010A8C0) `[VERIFIED: decomp]`.
  Whether the AV unit needs a DCD edge to consider the port up `[TBD]`.
- **USB health monitoring exists**: `DiagContinuous` tracks the USB state —
  traces `DiagContinuous::onCheckUsbState: bUsbStateChanged`, `usbErrCounter
  exceed`, `usbFixCounter exceed`, `USB setHwError failed %d`,
  `onSetUsbState: usbState = %d` (@0xA02BB078–0xA02BB8C8) and `Update latest
  USB Comm Error Status: TRUE/FALSE` (@0xA02E9220) `[VERIFIED: decomp /
  strings]`. Persistent USB-state errors raise a hardware error (the DTC
  path) and a recovery counter clears it `[TO CONFIRM: inference — DTC
  numbering lives on the CAN/diag side, not in this dump]`.

## 10 USB descriptors

- Composition: **2 × CDC + 1 × Mass Storage**, CDC-ACM with bulk data
  endpoints; manufacturer `Comneon GmbH` (Co KG), product
  `Comneon: 2 CDC and 1 MS.`, configuration `cfg1: ACM w/ BULK and Dbg/Trc`
  `[VERIFIED: UTF-16LE string descriptors]`.
- **Device descriptor values** (update 2026-12, corrects "not statically
  recoverable"): they are constants in the function that builds `cfg1`
  `[VERIFIED: disasm @0xA0146E50, device object constructor @0xA014C890]`:

  | Field | Value |
  |---|---|
  | idVendor | **0x1519** (Comneon) |
  | idProduct | **0x0015** |
  | bcdUSB | 2.00 |
  | bcdDevice | bytes 3, 0x26: 3.26 by analogy with bcdUSB `[TO CONFIRM]` |
  | Endpoint 0 packet | 64 bytes |

- **Endpoints** built by the same function: ACM with interrupt IN 0x83
  (16 bytes) and bulk OUT 0x02 / IN 0x81 (64 bytes). It also prepares 0x04,
  0x85, 0x87, 0x89 and 0x0A; how they map to the second CDC, trace and mass
  storage functions is `[TO CONFIRM: inference, partial reading]`. 64-byte bulk
  endpoints mean **full speed** (12 Mbit/s): high speed requires 512.
- Do not confuse these with 0x058B / 0x0015, the static descriptor of the
  factory **bootloader** `[VERIFIED: bytes @0xA0002B90]`.
- **Working hypothesis — VID/PID may not matter** `[TO CONFIRM — unverified]`:
  hosts that drive a modem typically bind by device class (CDC), so the navi
  *may* accept any CDC-composite device matching the layout above. Only a
  capture or a bench test against the real AV unit can confirm.

## 11 What the replacement must implement

Ordered as the AV unit would exercise it (USB device side, ESP32-S3 OTG):

1. **Enumerate as the CDC composite** (2× CDC-ACM + MS layout, §10).
   VID/PID 0x1519 / 0x0015 per §10; the full descriptor set stays
   `[TO MEASURE]`.
2. **Basic AT plumbing**: `AT` → `OK`; `ATE0/1`, `ATV0/1`, `ATQ0/1`,
   `AT+CMEE…`; responses framed `\r\n<line>\r\n` + final `\r\nOK\r\n` /
   `\r\nERROR\r\n` (§3).
3. **Identity queries** (values from coding/NVM at runtime — no firmware
   defaults to hardcode; feed from the car's coding data,
   [stock-tcu-coding.md](stock-tcu-coding.md)): `+XNAD_DCM_Params_VIN?`,
   `+XNAD_DCM_Params_DCM_ID?`, `+XNAD_DCM_Params_DCM_VER?`,
   `+XNAD_DCM_Params_NAVI_ID?`, `+XNAD_DICCIDSER?` — exact response strings
   in §4.1. NAVI_ID only when coded as navi (§7).
4. **EV parameters**: `+XNAD_DCM_Params_CHG_HIST?` (0–3),
   `_PRE_AC_HIST?`, `_EV_SVC?`; accept `_EV_SVC=` and `_PIN=` (login) if the
   AV unit writes them (EV app context: [stock-tcu-ev-apps.md](stock-tcu-ev-apps.md)).
5. **`AT+XNAD_NAVI_Info_sent=`** — accept, validate the 14 parameters (§5),
   store position + timestamp, answer OK; feed the position into the server
   report.
6. **Call-control indications**: emit `+XNAD_{Ecall,ACNcall,servicecall}_…`
   lines when eCall state changes (§4.2) — or never, if eCall is unused,
   while still answering `=?`-style queries with ERROR consistently.
7. **Misc commands**: `+XNADPWRCNT`, `+XNADPIDCTRL` (accept set 0/1, echo
   reads), `+XNADFS`, `+XNADTRACE` (accept enable; when enabled prefix
   echoed responses with `+XNADTRACE:`), `+XNADPIDAT` (implement the channel
   write or return the exact ERROR strings), `+XNADFOTA` (answer, never
   start).
8. **Data bearer** (§8) — only if online services are wanted: PDP
   `+CGDCONT/+CGACT/+CGATT`, `+XDNS`, `ATD*99…` → PPP bridge; otherwise
   consistent ERRORs.
9. **Unknown `AT+XNAD…` names → ERROR** (matching the stock lookup failure).

Only a capture can settle: active `+XSIO` variant/port, descriptors, the AV
unit's boot command sequence, and its tolerance to a missing data bearer.

## 12 Emulation strategy (Phase 2)

The ESP32-S3 has a native USB OTG controller (host or device)
`[VERIFIED: Espressif datasheet]`, which makes emulation plausible regardless
of the required role. The endpoint sizes point to full speed (§10), which that
controller supports.

Validation plan:

1. Sniff the USB link between the original TCU and the AV unit (logic
   analyzer or USB capture board) `[TO MEASURE]`.
2. Replay the init exchanges from the ESP32-S3.
3. Identify the minimal command subset that keeps the AV unit satisfied
   (§11 is the candidate list).

## 13 To verify

- [ ] Actual USB speed: full speed expected (§10) `[TO MEASURE: logic analyzer]`
- [x] Host side of the link — firmware uses the USB device (function) stack,
  so TCU = device / AV unit = host `[VERIFIED: firmware strings]`
- [x] Interface composition — **2× CDC + 1× Mass Storage**, a CDC composite
  `[VERIFIED: product string descriptor]`
- [x] VID/PID, bcdUSB, bcdDevice (§10) `[VERIFIED: disasm @0xA0146E50]`
  *(Update 2026-12)*
- [ ] Full interface and endpoint map `[TO MEASURE: USB capture]`
- [ ] Active `+XSIO` variant on a live unit — decides which CDC port carries
  the AT/navi channel; not a coding item `[TO MEASURE: +XSIO? on a running
  TCU]`
- [x] `+XNAD_*` command inventory, grammar and response formats — recovered
  from the decompilation (§4) `[VERIFIED: decomp]`
- [x] Direction of the call-control strings — TCU→navi indications
  `[VERIFIED: decomp @0xA030C874 emitters]` *(Update 2026-12: corrected from
  the earlier "commands" reading)*
- [x] What gates the `NAVI_ID` requirement — the `AUDIO_TYPE` coding
  `[VERIFIED: decomp @0xA02F8CC4]`
- [x] Data bearer — the navi dials through the TCU (PPP/GPRS AT surface in
  the firmware) `[VERIFIED: firmware strings]` *(Update 2026-12)*
- [x] The 29-entry XNAD sub-command name table (§4.0)
  `[VERIFIED: bytes @0xB000F240]` *(Update 2026-12)*
- [ ] AV unit behavior without a TCU / with the replacement (boot sequence,
  keepalive tolerance, missing-bearer behaviour) `[TO MEASURE]`
- [ ] Two `%02d` values in the `DCM_VER` response (runtime-derived, likely
  day/month) `[TBD]`

## 14 Decompilation note

The `+XNAD` references (SW 06.42R) confirm `XNAD` is a substantial subsystem
with its own task and mailbox (`XNAD_TASK`, `XNAD_mbox`, signal
`XNADAT_INFO_IND`) `[VERIFIED: decomp]`. Since NAD = Network Access Device,
the family mixes AV-unit-facing commands (`+XNAD_DCM_Params_*`,
`+XNAD_NAVI_Info_sent`) with modem/service control (`+XNADPIDAT`,
`+XNADFOTA`, call-control indications) — all of it reachable from the navi's
AT port. Method and tooling: [firmware-findings.md](firmware-findings.md).

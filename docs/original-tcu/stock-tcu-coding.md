# Original TCU — configuration parameters ("coding"), provisioning, re-pointing

How the original TCU stores its configuration, what each parameter is, how a
dealer tool / the open-source TCU configurator writes it over the car's CAN,
and what the factory defaults are. Chlorophyll hard-codes its own server
settings, so none of this is needed to *build* the replacement — it matters
(a) to read or re-point a **stock** TCU at another backend, (b) as the list of
knobs the factory power/wake and reporting model exposes (see
[stock-tcu-power-wake.md](stock-tcu-power-wake.md),
[stock-tcu-session.md](stock-tcu-session.md)).

Markers as in [reverse-engineering.md](reverse-engineering.md):
`[VERIFIED: decomp @0x…]` / `[VERIFIED: disasm @0x…]` = read in the firmware
(SW 06.42R); `[TO CONFIRM: …]` = claimed by the cited source only.

## 1. Data model

- 193 descriptors of 24 bytes (`id` u16, `offset`, `length`, value pointer,
  flags) built at start-up at RAM 0xB03B2660 by static-initialiser code
  0xA017AD88–0xA0180598 `[VERIFIED: disasm — scripts/parse_coding_init.py]`.
- Values live in RAM partitions: `PART[k] = *(0xB0013080 + 4k)`. **PART[0]** is
  the RAM copy of the `eep_cod` record (0xA54 bytes; a coding item's `offset`
  is its offset inside it), **PART[4]** a flags area and **PART[8]** the
  SIM/NVM area (SIM PIN, ICCID-like strings) `[VERIFIED: decomp @0xA0180598;
  storage in §6]`.
- Lookup: `getCodingItem(svc, id, out)` (entry 0xA03BEC0C) → hash map at
  `svc+0x6C`; result codes 1 = ok, 4 = not found, 8 = error; 9 = "a coding
  session is pending for another id" `[VERIFIED: decomp @0xA03BEC0C]`.
- 224 call sites read a parameter; 190 were resolved to a numeric id and 102
  ids carry a name (from the `CODING_ID_*` trace strings printed next to the
  lookup) `[VERIFIED: decomp — scripts/coding_site_ids.py, coding_id_names.py,
  coding_final.py]`. Confidence **A** = name read at the lookup's own trace
  string; **B** = inferred from the write path or a neighbour trace.
- IMEI (0x10E) and IMSI (0x117) are *dynamic*: their descriptors are empty and
  the value is served by the modem/SIM services (`CodingSrv__getIMEI`
  @0xA04335A8, `CodingSrv__getIMSI` @0xA043344C) `[VERIFIED: decomp]`.
- Changes go through a coding session: `startCodingSession` @0xA03D4F28
  (result 1 = ok) → `setValue` @0xA04388D8 → `commit` @0xA03D4DCC /
  `abort` @0xA03D4D3C `[VERIFIED: decomp @0xA0409284 write path]`.

## 2. Parameters relevant to Chlorophyll

| ID | Name | Len | Offset (PART) | Used by | Why it matters |
|---|---|---|---|---|---|
| 0x011 | `SVT_SESSION_ID` | 2 | 0x9FA (0) | SvtApp | stock only (tracking) |
| 0x061 | `APN` | 256 | 0x49A (0) | Nwa, FotaSrv | stock bearer setup |
| 0x062 | `GPRS_USER_ID` | 256 | 0x59A (0) | — | stock credentials |
| 0x063 | `GPRS_PASSWORD` | 256 | 0x69A (0) | — | stock credentials |
| 0x064 | `SERVER_HOST_NAME` | 256 | 0x192 (0) | ConnSrv::getHostName @0xA03D3CAC | **the server the stock TCU connects to** (by DNS name) |
| 0x065 | `SERVER_PORT` | 2 | 0x292 (0) | ConnSrv::getPortNumber @0xA03D3DCC | TCP port (OpenCARWINGS default 55230) |
| 0x146 | `POW_NAD_ALWAYS_ON_MAX_TIME` | 2 | 0x72 (0) | PwrMgmt | modem-on budget, minutes |
| 0x147 | `POW_MAX_NAD_ACTIVATIONS` | 2 | 0x74 (0) | PwrMgmt | wake-count budget |
| 0x14A | `POW_PERIODIC_WAKUP_TIME` | 2 | 0x76 (0) | PwrMgmt, AcpEvHisReporter | periodic wake, minutes |
| 0x14B | `PERIODIC_WAKEUP_FROM_OFF_MODE` | 1 | 0x9F6 (0) | PwrMgmt, GeoFencing | wake even with ignition off |
| 0x14C | `WAITING_TIME_FOR_SMS` | 1 | 0x9F7 (0) | PwrMgmt | time to wait for the wake SMS |
| 0x190 | `GPRS_IDLE_TIMEOUT` | 1 | 0x399 (0) | ConnSrv::onCodingSrvCodingChanged @0xA0259A30 | keepalive timeout, minutes ("keep alive timeout=%d min") |
| 0x186 | `EVT_HISTORY_REPORTING_INTERVAL_FACTOR_IGN_OFF` | 2 | 0x9FC (0) | AcpEvHisReporter @0xA02947E0 | parked: send on every *n*-th tick (a count, not a time) |
| 0x188 | `EVT_HISTORY_REPORTING_TIMEOUT_FACTOR` | 2 | 0x9FE (0) | AcpEvHisReporter | parked reporting window |
| 0x193 | `EVT_HISTORY_REPORTING_INTERVAL_IGN_ON` | 2 | 0xA04 (0) | AcpEvHisReporter | tick period, **seconds** (× 1000 → ms) |
| 0x1F1 | `TCU_ACTIVATED` | 1 | 0xA27 (0) | AcpConnSetupSrv::isTcuActivated | gate: the unit talks to the server only when activated |
| 0x1F3 | `AUDIO_TYPE` | 1 | 0xA2D (0) | AudioManagement @0xA02F8CC4 | navi present (bits 3:2) — see [protocol-navi-usb.md](protocol-navi-usb.md) |
| 0x1F5 | `ECHO_CANCEL` | 1 | 0xA2F (0) | audio | navi voice |
| 0x1F6 | `NOISE_CANCEL` | 1 | 0xA30 (0) | audio | navi voice |
| 0x1F7 | `POWER_MODE` | 1 | 0xA31 (0) | PwrMgmt | power mode |
| 0x1F8 | `NAD_POWER_ACT` | 1 | 0xA32 (0) | PwrMgmt | modem power activation |
| 0x1F9 | `AUDIO_MODE` | 1 | 0xA33 (0) | audio | `[TO CONFIRM: inference]` |
| 0x1FA | `UNIT_MODE` | 1 | 0xA34 (0) | audio | |
| 0x1FB | `TEL_NUMBER` | 16 | 0xA35 (0) | call service | |
| 0x1FC | `CALL_SWITCH` | 1 | 0xA45 (0) | call service | |
| 0x200 | `ECALL_NUMBER` | 21 | 0x86 (0) | ECALL | stock only |
| 0x201 | `BCALL_NUMBER` | 21 | 0xB0 (0) | e-call breakdown | stock only |
| 0x202 | `SMS_NUMBER` | 21 | 0x104 (0) | SvtApp | SVT SMS source number |
| 0x20D | `SMS_SENDING_TIMEOUT` | 1 | 0x172 (0) | — | SMS, see [stock-tcu-session.md](stock-tcu-session.md) |
| 0x211 | `MAX_SMS_RETRIES` | 1 | 0x176 (0) | — | SMS |
| 0x212 | `ACP_REPLY_TIMEOUT` | 2 | 0x178 (0) | ConnSrv (B) | server reply timeout |
| 0x11E | `GPS_INTERNAL_GPS_EQUIPPED` | 1 | 0x22 (0) | PositioningSrv | internal GPS present |
| 0x143 | `VEHICLE_BATTERY_UNDERVOLTAGE` | 1 | 0x9F5 (0) | DiagContinuous | 12 V under-voltage threshold |
| 0x144 | `BAT_UNDERVOLTAGE_TEST_INTERVAL_FACTOR` | 2 | 0xA24 (0) | DiagContinuous | test interval |
| 0x1F0 | `TRACKING_MIN_TIME_FOR_OFM` | 2 | 0xA22 (0) | PwrMgmt | min time in off-mode |

The complete catalogue (191 items, including anti-theft, back-up-battery and
diagnostics parameters that are out of scope) is in the appendix. Units and
rules of the power/wake items are detailed in
[stock-tcu-power-wake.md](stock-tcu-power-wake.md).

## 3. Write path (how a tool changes a parameter)

A tool reaches the configuration through the TCU's diagnostic service, which
forwards to the S12 and back over IPC ("DiagControlRequest"):

```
UDS on CAN  ──► S12 ──IPC──► "IPC setRequestMessage" 0xA0409284 ──► coding store / NVM
```

The decoder function was read from disassembly because the decompiler stops at
its switch table (26-entry `b` table at 0xA04092EC)
`[VERIFIED: disasm @0xA0409284 — scripts/switch_cases.py, ipc_set_trace.py]`.

IPC request (`r5 = msg`): `msg[3]` = service byte (echoed in the reply),
`msg[4]` = IPC diag id, `msg[5]` = data length / marker, `msg[6]` = connection
SET number (1…15), `msg[7…]` = data. Trace: `IPC setRequestMessage id%d s%d`.
Reply: `82 <msg[3]> <msg[4]> 80 <echo of the stored data (len+1 bytes)>`.

| IPC id | Name | `msg[5]` must be | Data | Stored as |
|---|---|---|---|---|
| 4 | ECU configuration | 2 | byte 0: bits 3–2 → `ECHO_CANCEL` (0x1F5), bits 0–1 → `NOISE_CANCEL` (0x1F6); byte 1: `POWER_MODE` (0x1F7) | coding items |
| 5 | Activation | 1 | byte 0 bit 0 → `NAD_POWER_ACT` (0x1F8) | coding item |
| 6…20 | Connection set 1…15 (`CONNECTION_NO1…15`) | 0x81 | see next table | per-SET connection record, **and for SET 1 only** the coding items |
| 22 | Audio / unit / call | — | `AUDIO_MODE` (0x1F9), `UNIT_MODE` (0x1FA), `TEL_NUMBER` (0x1FB, 16 B), `CALL_SWITCH` (0x1FC) | coding items |
| 27 | Parts number | n | trace "Size of data to write is: %d" | NVM |
| 28 | VIN | 17 | rejected with "VIN Not Programmed(17*Fh)" if all 0xFF | NVM / coding |
| 3, 21, 23…26 | — | — | "Invalid Diag message" | — |

Connection-set items (data starts at `msg[7]`, length per item):

| SET item | IPC id | Content | Length | Coding item |
|---|---|---|---|---|
| NO1 | 6 | APN dial string (e.g. `*99#`) | 32 | — (connection record only) |
| NO2 | 7 | user id | 32 | `GPRS_USER_ID` 0x62 |
| NO3 | 8 | password | 32 | `GPRS_PASSWORD` 0x63 |
| NO4 | 9 | APN | 48 | `APN` 0x61 |
| NO5 | 10 | DNS 1 | 32 | `GPRS_DNS1` 0x19A |
| NO6 | 11 | DNS 2 | 32 | `GPRS_DNS2` 0x19B |
| NO7 | 12 | proxy host | 128 | — |
| NO8 | 13 | proxy port | 5 | — |
| NO9 | 14 | connection type | 3 | — |
| NO10 | 15 | **server host name** (used by `ConnSrv::getHostName`) | 128 | `SERVER_HOST_NAME` 0x64 |
| NO11 | 16 | e-call number | 20 | `ECALL_NUMBER` 0x200 |
| NO12 | 17 | breakdown-call number | 20 | `BCALL_NUMBER` 0x201 |
| NO13/14/15 | 18/19/20 | per-set parameters | 1 | 0x20C / 0x20E / 0x210 `[TO CONFIRM: inference B]` |

Each item is copied, the trace `Saving connectionN data` printed, and — only
when the SET number is **1** — a coding session writes the coding item; failures
log `<NAME> start coding session failed!` or `failed (written: %d)`
`[VERIFIED: disasm @0xA0409284]`.

## 4. UDS on CAN (what the configurator sends)

From the public TCU-configurator (nissan-leaf-tcu `CAN.md` and
`profiles/Continental2012.kt`) `[TO CONFIRM: nissan-leaf-tcu@0839d9de]`,
consistent with the IPC ids above `[VERIFIED: disasm @0xA0409284]`:

- Request CAN id **0x746**, response id **0x783** (hexadecimal, 11-bit); extended
  session `10 C0`; clear DTC `14 FF FF`.
- Read: `21 <cfgId>` → response `61 <cfgId> <set number> <data>` (upstream
  `CAN.md`; 0x61 is the positive response to service 0x21) `[TO CONFIRM: sniff —
  the configurator profile was previously noted here as sending 22 21 <cfgId>]`; write:
  `3B <cfgId> 01 <data…>` (`01` = SET number). Connection-profile fields are
  128 bytes wide: unused bytes must be padded with `00` (global fields need no
  padding).
- **cfgId = connection item + 0xF**, i.e. IPC *write* id = cfgId − 0xA. The
  IPC *read* ids form their own table (one less than the write ids for 3…21):

Only the connection rows (0x10…0x1E) follow the upstream notes. The rows 0x0E,
0x0F, 0x1F, 0x25 and 0x26 merely extend the same arithmetic
`[TO CONFIRM: inference]`; for the activation and the VIN, upstream uses other
ids (`3B 04`, `3B 81`), which argues against the extension.

| cfgId (UDS) | IPC write id | IPC read id | Item | Example write |
|---|---|---|---|---|
| 0x10 | 6 | 5 | NO1 dial string | e.g. `3B 10 01 2A 39 39 23 00…` (`*99#`) |
| 0x11 | 7 | 6 | NO2 user id | `3B 11 01 <32 B, zero-padded to 128>` |
| 0x12 | 8 | 7 | NO3 password | `3B 12 01 …` |
| 0x13 | 9 | 8 | NO4 APN | `3B 13 01 69 6E 74 65 72 6E 65 74 00…` (upstream example, "internet") |
| 0x14 / 0x15 | 10 / 11 | 9 / 10 | NO5 / NO6 DNS | — |
| 0x16 / 0x17 / 0x18 | 12 / 13 / 14 | 11 / 12 / 13 | NO7 proxy host / NO8 port / NO9 type | — |
| **0x19** | 15 | 14 | **NO10 server host name** | `3B 19 01 <host, zero-padded to 128>` |
| 0x1A / 0x1B | 16 / 17 | 15 / 16 | NO11 e-call / NO12 breakdown number | — |
| 0x1C…0x1E | 18…20 | 17…19 | NO13…15 | — |
| 0x0E | 4 | 3 | ECU configuration | — |
| 0x0F | 5 | 4 | Activation | — |
| 0x1F | 22 | 21 | audio / unit / call | — |
| 0x25 | 27 | 26 | Parts number | — |
| 0x26 | 28 | 28 | VIN | `3B 81 <17 B VIN> 00 00 00` (upstream notation `[TO CONFIRM]`) |
| — | — | 1 | USER_COLLATION (NAVI_ID, DCM id, ECU serial, SIM id, MSN) | read-only |
| — | — | 23, 25, 27 | GSM radio status, System ID, "supported read" bitmap | read-only |
| 0x04 | — | — | activation (upstream notation) | `3B 04 01` / `3B 04 00` `[TO CONFIRM]` |

**To re-point a stock TCU at another server** (e.g. a self-hosted
OpenCARWINGS): write cfgId 0x19 (host name) with SET 1, then 0x13 (APN),
0x11/0x12 (credentials) and 0x14/0x15 (DNS) as the new network requires; make
sure the unit is activated (0x1F1 `TCU_ACTIVATED`). All of this is stock-only:
the replacement never runs this path.

## 5. Read path

Decoded from disassembly: one ARM function, "IPC getRequestMessage", at
**0xA0407014** (0x2270 bytes; 29-entry `b` table at 0xA040708C, switch on
`msg[4]`) `[VERIFIED: disasm @0xA0407014 — scripts/ipc_read_cases.py,
ipc_read_trace.py]`.

- Request: `msg[2] = 1` (get), `msg[3]` = service (echoed), `msg[4]` = IPC
  read id; `msg[5]`/`msg[6]` unused.
- Reply: `81 <service> <id> <status> <len> <data…>`, sent with `ipc_send`
  @0xA038E90C as `len + 7` bytes. Status **0x00 = ok, 0x80 = read failed**
  (empty data), **0x09 = "Invalid Diag message"**. Data area pre-filled with
  spaces (0x20).
- Connection reads always return **SET 1** and use the constant length byte
  `0x81` (a marker echoing the write request's `msg[5]`, not a length): the
  reply is always 136 bytes = header + SET byte + 128 bytes (field + padding).
- Sources: items that have a coding counterpart are read from the coding store
  (user 0x62, password 0x63, APN 0x61, DNS 0x19A/0x19B, host 0x64, e-call /
  breakdown numbers 0x200/0x201, ECU configuration 0x1F5/0x1F6/0x1F7 packed as
  `(ECHO&0x0C)|(NOISE&0x03)` then `POWER_MODE&3`, activation 0x1F8 bit 0,
  audio 0x1F9…0x1FC); NO1/NO7/NO8/NO9/NO13–15 come from the per-SET
  connection record (one indicator byte before each field: NO1 @0 (32 B),
  NO7 @214 (128 B), NO8 @343 (5 B), NO9 @349 (3 B), NO13/14/15 @524/526/528);
  VIN (id 28) is 19 bytes from the identity provider (17 characters + 2
  trailing bytes `[TBD]`); USER_COLLATION (id 1) is a fixed 100-byte record
  (NAVI_ID at 20..31, DCM id prefix at 40..43, ECU serial at 44..51, SIM id
  at 60.., MSN at 80..); id 27 returns the fixed `B2 81 FF 9C`
  `[VERIFIED: disasm @0xA0407014]`.
- How the S12 translates a UDS read (`21 <cfgId>`) into an IPC read id is
  in the S12 firmware, which is not available — the cfgId column above is
  proven for writes only `[TO CONFIRM: inference]`.

## 6. Storage and factory defaults

- The parameters live in the flash **EEP zone** as a chain of 0x200-byte
  sectors; each record starts with `F0 FF` + an 8-character name: `eep_con`
  (console parameters, one sector, blank in the image), `eep_cod` (the coding
  parameters, 6 sectors = 0xA54 bytes of content), `eep_nvm` (17 sectors,
  record-based NVM items) `[VERIFIED: bytes @ upper bank +0x71D724 …, slot 2
  identical]`. Records may be continued over several sectors (only the 2-byte
  marker is skipped) `[VERIFIED: bytes — byte-fitted against the template]`.
- `eep_cod` content **is** PART[0]: items sit at **fixed offsets** (no
  id/length tags in flash), the id → offset map being the 193 descriptors
  compiled into the application `[VERIFIED: decomp — descriptors
  0xA017AD88–0xA0180598, partition table @0xA04F8D54, NVM allocation table
  @0xA04F8844]`. Content starts with `06 00` + a 16-bit check value
  (`1C 19` in the image, zero in the template — algorithm `[TBD]`), then the
  VIN placeholder at content offset 4.
- A compile-time **factory template** of `eep_cod` + `eep_nvm` (0x2B74 bytes)
  is embedded in the application at 0xA04F5CD0 and installed by the
  diagnostic command `f49` "Program all factory data" (handler @0xA042DCA0 →
  writer @0xA03D3BB4) `[VERIFIED: decomp @0xA03D3BB4]`. The `eep_cod` record in
  the published dump is byte-identical to that template except the check
  value and one byte (0x1F8) — so the dump carries the factory defaults
  `[VERIFIED: bytes]`.
- **Defaults of the parameters that matter** (little-endian; unit/rule as
  applied by the consumers — see [stock-tcu-power-wake.md](stock-tcu-power-wake.md)
  and [stock-tcu-session.md](stock-tcu-session.md)):

| ID | Name | Default | Unit / rule | Evidence |
|---|---|---|---|---|
| 0x065 | `SERVER_PORT` | **55230** (`BE D7`) | u16; endianness of the consumer `[TO CONFIRM: inference]` | `[VERIFIED: bytes — eep_cod content 0x292]` |
| 0x064 / 0x061 / 0x062 / 0x063 / 0x19A / 0x19B | host name / APN / user id / password / DNS 1 / DNS 2 | **empty** | written by dealer coding or the provisioning SMS | `[VERIFIED: bytes]` |
| 0x200 / 0x201 / 0x202 | e-call / breakdown / SMS numbers | empty | strings | `[VERIFIED: bytes]` |
| 0x146 | `POW_NAD_ALWAYS_ON_MAX_TIME` | 65535 (0xFFFF) | minutes; 0xFFFF is **not** unlimited: it selects the `POWER_MODE` table, i.e. **14 days** with the default mode 0 (update 2026-12, see [stock-tcu-power-wake.md](stock-tcu-power-wake.md)) | `[VERIFIED: bytes; disasm @0xA02E6BE0]` |
| 0x147 | `POW_MAX_NAD_ACTIVATIONS` | 120 | activations; values > 120 are clamped to 120 | `[VERIFIED: bytes; decomp @0xA02E6A50]` |
| 0x14A | `POW_PERIODIC_WAKUP_TIME` | 65535 (0xFFFF) | minutes; periodic wake-up effectively **off** | `[VERIFIED: bytes; decomp @0xA02E6A50]` |
| 0x14B | `PERIODIC_WAKEUP_FROM_OFF_MODE` | 1 | enabled (fallback on read failure also 1) | `[VERIFIED: bytes; decomp @0xA02E6A50]` |
| 0x14C | `WAITING_TIME_FOR_SMS` | 3 | minutes; accepted range 1..120, unreadable or out of range → 120 (0x78) | `[VERIFIED: bytes; decomp @0xA02E6A50]` |
| 0x1EF | (min time for NAOM) | 60 | `[TBD]` | `[VERIFIED: bytes]` |
| 0x1F0 | `TRACKING_MIN_TIME_FOR_OFM` | 30 | minutes (× 60 s; fallback 1800 s) | `[VERIFIED: bytes; decomp @0xA02E6A50]` |
| 0x190 | `GPRS_IDLE_TIMEOUT` | 3 | minutes ("keep alive timeout=%d min") | `[VERIFIED: bytes; decomp @0xA0259A30]` |
| 0x186 / 0x188 / 0x193 | reporting interval factor (ign. off) / timeout factor / interval (ign. on) | 4 / 28 / 300 | see [stock-tcu-session.md](stock-tcu-session.md) | `[VERIFIED: bytes; decomp @0xA02947E0]` |
| 0x212 / 0x213 | `ACP_REPLY_TIMEOUT` / `VAS_CHKTMR_THRESHOLD` | 300 / 300 | 0x212 in seconds (× 1000 → ms); 0x213 unit `[TBD]` | `[VERIFIED: bytes; decomp @0xA02EF5E0]` |
| 0x20D / 0x211 | `SMS_SENDING_TIMEOUT` / `MAX_SMS_RETRIES` | 20 / 3 | seconds / count | `[VERIFIED: bytes]` |
| 0x143 / 0x144 | `VEHICLE_BATTERY_UNDERVOLTAGE` / test interval factor | 10 / 1 | unit `[TBD]` | `[VERIFIED: bytes]` |
| 0x1F1 | `TCU_ACTIVATED` | 1 | unit is activated | `[VERIFIED: bytes]` |
| 0x1F3 | `AUDIO_TYPE` | 0 | no navigation unit (`TYPE_NON_NAVI_SYSTEM`) | `[VERIFIED: bytes; decomp @0xA02F8CC4]` |
| 0x1F7 / 0x1F8 | `POWER_MODE` / `NAD_POWER_ACT` | 0 / 1 (template) — 0 / 0 in the dump's record | | `[VERIFIED: bytes]` |
| 0x11E | `GPS_INTERNAL_GPS_EQUIPPED` | 1 | internal GPS fitted | `[VERIFIED: bytes]` |
| 0x137 / 0x132 | `IML_OUTPUT_ENABLED` / `BUB_EQUIPPED` | 1 / 0 | immobilizer line enabled, no back-up battery | `[VERIFIED: bytes]` |

- Not defaulted there: IMEI/IMSI (dynamic), the identity items of the
  USER_COLLATION record (NAVI_ID, DCM id), the SIM/NVM items 0x101–0x105 and
  the SIM PIN (0x1B3) which live in the `eep_nvm`/SIM partitions
  `[VERIFIED: decomp — allocation table @0xA04F8844]`.
- The data zone additionally holds a factory *connection record* for the EU
  MY2013 unit with the **APN `gdc.nissan.cxn`** and the stock server **host
  name `nissan-eu-dcm-biz.viaaq.eu`** `[VERIFIED: bytes — in the connection
  record they sit at the NO4 (APN) and NO10 (server host) positions, +100 and
  +354 from the start of the record; same assignment in upstream CAN.md]`; these
  are deployment values, not coding defaults. (Corrected 2026-12: an earlier
  version of this page had the two swapped.)

## Appendix — complete coding catalogue

`A`/`B` = naming confidence (§1); `dyn.` = served dynamically; part 0x4/0x8 =
flags / SIM-NVM partitions, everything else PART[0]. "Consumers" lists the
classes whose trace strings sit at a lookup of the item.

| ID | Name | Conf | Len | Offset | Part | Consumers |
|---|---|---|---|---|---|---|
| `0x101` | — |  | 1 | `0x0` | 0x4 |  |
| `0x102` | — |  | 11 | `0x79` | 0x8 |  |
| `0x103` | — |  | 1 | `0x1` | 0x4 |  |
| `0x104` | — |  | 1 | `0x2` | 0x4 |  |
| `0x105` | — |  | 20 | `0x18` | 0x8 |  |
| `0x10a` | — |  | 1 | `0x19` | 0x0 |  |
| `0x10b` | CODING_ID_NAD_GSM_MAIN_ANT_ENABLED | A | 1 | `0x2a` | 0x0 |  |
| `0x10c` | — |  | 1 | `0x2b` | 0x0 |  |
| `0x10d` | — |  | 1 | `0x1a` | 0x0 |  |
| `0x10e` | IMEI (dynamic, Imei service) | A | dyn. | `—` | — |  |
| `0x10f` | CODING_ID_OPEN_CIRCUIT_DETECT_ENABLED | A | 1 | `0x2c` | 0x0 | GsmAntennaDiag |
| `0x110` | CODING_ID_GSM_ANTENNA_TEST_INTERVAL_FACTOR | A | 2 | `0x2e` | 0x0 |  |
| `0x111` | — |  | 1 | `0x9f2` | 0x0 |  |
| `0x112` | CODING_ID_TCU_OVERTEMPERATURE | B | 1 | `0x9f3` | 0x0 | DiagContinuous |
| `0x113` | CODING_ID_TCU_TEMP_TEST_INTERVAL_FACTOR | B | 2 | `0xa1c` | 0x0 | DiagContinuous |
| `0x114` | — |  | 1 | `0x1d` | 0x0 |  |
| `0x115` | — |  | 1 | `0x1e` | 0x0 |  |
| `0x116` | — |  | 1 | `0x1f` | 0x0 |  |
| `0x117` | IMSI (dynamic, simMgmt) | A | dyn. | `—` | — |  |
| `0x118` | — |  | 2 | `0x20` | 0x0 |  |
| `0x11d` | CODING_ID_GPS_ANTENNA_TEST_INTERVAL_FACTOR | A | 2 | `0x28` | 0x0 | GpsAntennaDiag |
| `0x11e` | CODING_ID_GPS_INTERNAL_GPS_EQUIPPED | A | 1 | `0x22` | 0x0 | PositioningSrv; Time |
| `0x11f` | CODING_ID_GPS_MAIN_ANT_ENABLED | A | 1 | `0x23` | 0x0 | GpsAntennaDiag |
| `0x120` | — |  | 1 | `0x24` | 0x0 |  |
| `0x121` | — |  | 1 | `0x26` | 0x0 |  |
| `0x122` | CODING_ID_GPS_OPEN_CIRCUIT_DETECTION_ENABLED | A | 1 | `0x25` | 0x0 | GpsAntennaDiag |
| `0x123` | — |  | 1 | `0x6a` | 0x0 |  |
| `0x124` | GEOFENCE_RADIUS_PARAM | B | 2 | `0x68` | 0x0 |  |
| `0x125` | GEOFENCE_INTERVAL_FACTOR_PARAM | B | 1 | `0x6c` | 0x0 |  |
| `0x126` | — |  | 1 | `0xa1e` | 0x0 |  |
| `0x127` | — |  | 1 | `0x9a3` | 0x0 |  |
| `0x128` | CODING_ID_ACC_EQUIPPED | A | 1 | `0x30` | 0x0 | MotionSrv |
| `0x129` | — |  | 1 | `0x31` | 0x0 |  |
| `0x12a` | CODING_ID_ACC_SVT_ALARM_T | B | 2 | `0x36` | 0x0 |  |
| `0x12b` | CODING_ID_ACC_SVT_ALARM_T | B | 1 | `0x38` | 0x0 |  |
| `0x12c` | CODING_ID_ACC_SVT_ALARM_DDIT | B | 2 | `0x3a` | 0x0 |  |
| `0x12d` | CODING_ID_ACC_SVT_ALARM_DDET | A | 2 | `0x3c` | 0x0 | MotionSrv |
| `0x12e` | CODING_ID_ACC_CONFIG_PARAM | B | 1 | `0x32` | 0x0 |  |
| `0x12f` | CODING_ID_ACC_OUTPUT_RANGE | B | 2 | `0x34` | 0x0 |  |
| `0x132` | CODING_ID_BUB_EQUIPPED | A | 1 | `0x48` | 0x0 | BubDiag; BubSrv |
| `0x133` | — |  | 1 | `0x49` | 0x0 |  |
| `0x134` | CODING_ID_BUB_OVER_TEMPERATURE | B | 1 | `0x4a` | 0x0 | BubSrv |
| `0x135` | CODING_ID_BUB_TEMP_TEST_PERIOD | B | 1 | `0x4b` | 0x0 | BubSrv |
| `0x136` | CODING_ID_BUB_COOL_DOWN_TIME | A | 1 | `0x4c` | 0x0 | BubSrv |
| `0x137` | CODING_ID_IML_OUTPUT_ENABLED | A | 1 | `0x4d` | 0x0 | CImmobSrv |
| `0x138` | — |  | 1 | `0x4e` | 0x0 |  |
| `0x139` | CODING_ID_HIJ_BUTTON_ENABLED | A | 1 | `0x4f` | 0x0 |  |
| `0x13a` | CODING_ID_HIJ_DTCS_ENABLED | B | 1 | `0x50` | 0x0 |  |
| `0x13c` | — |  | 1 | `0x61` | 0x0 |  |
| `0x13d` | — |  | 1 | `0x62` | 0x0 |  |
| `0x13e` | — |  | 1 | `0x63` | 0x0 |  |
| `0x141` | CODING_ID_BUB_UNDERVOLTAGE | B | 1 | `0x9f4` | 0x0 | BubSrv |
| `0x142` | CODING_ID_BUB_UNDERVOLTAGE_TEST_INTERVAL_FACTOR | B | 2 | `0xa1a` | 0x0 | BubSrv |
| `0x143` | CODING_ID_VEHICLE_BATTERY_UNDERVOLTAGE | B | 1 | `0x9f5` | 0x0 | DiagContinuous |
| `0x144` | CODING_ID_BAT_UNDERVOLTAGE_TEST_INTERVAL_FACTOR | A | 2 | `0xa24` | 0x0 | DiagContinuous |
| `0x146` | CODING_ID_POW_NAD_ALWAYS_ON_MAX_TIME | B | 2 | `0x72` | 0x0 |  |
| `0x147` | CODING_ID_POW_MAX_NAD_ACTIVATIONS | B | 2 | `0x74` | 0x0 |  |
| `0x148` | — |  | 1 | `0x78` | 0x0 |  |
| `0x149` | — |  | 1 | `0x79` | 0x0 |  |
| `0x14a` | CODING_ID_POW_PERIODIC_WAKUP_TIME | A | 2 | `0x76` | 0x0 | AcpEvHisReporter |
| `0x14b` | CODING_ID_PERIODIC_WAKEUP_FROM_OFF_MODE | A | 1 | `0x9f6` | 0x0 | GeoFencing |
| `0x14c` | CODING_ID_WAITING_TIME_FOR_SMS | B | 1 | `0x9f7` | 0x0 |  |
| `0x150` | — |  | 1 | `0x7a` | 0x0 |  |
| `0x151` | — |  | 1 | `0xa06` | 0x0 |  |
| `0x152` | — |  | 1 | `0xa07` | 0x0 |  |
| `0x153` | — |  | 4 | `0xa08` | 0x0 |  |
| `0x154` | CODING_ID_GPS_UNAVAILABLE_TIMEOUT | A | 2 | `0xa28` | 0x0 | IpcSrvImmobilzer |
| `0x155` | — |  | 1 | `0x7b` | 0x0 |  |
| `0x15a` | — |  | 1 | `0x7c` | 0x0 |  |
| `0x15f` | CODING_ID_ALARM_HIJ_BUTTOM_ENABLED | B | 1 | `0x51` | 0x0 | AcpWarningReporter |
| `0x160` | CODING_ID_ALARM_MIN_HIJACK_BUTTON_ACTIVATION | B | 1 | `0x52` | 0x0 |  |
| `0x161` | CODING_ID_SPEED_SIGNAL_LOST_ALARM_WARNING | B | 1 | `0xa0c` | 0x0 | AcpWarningReporter |
| `0x162` | CODING_ID_EVENT_CANCEL_REQUEST_WARNING | B | 1 | `0xa0d` | 0x0 | AcpWarningReporter |
| `0x164` | — |  | 1 | `0x67` | 0x0 |  |
| `0x165` | CODING_ID_ALARM_GEO_FENCE_ENABLED | B | 1 | `0x6b` | 0x0 | AcpWarningReporter |
| `0x166` | CODING_ID_TCU_OVER_TEMP_ALARM_WARNING | B | 1 | `0xa0e` | 0x0 | AcpWarningReporter |
| `0x167` | CODING_ID_TCU_BAD_GPS_COVERAGE_ALARM_WARNING | B | 1 | `0xa0f` | 0x0 | AcpWarningReporter |
| `0x169` | CODING_ID_ALARM_ANTI_THEFT_MONITORED | B | 1 | `0x6d` | 0x0 | AcpWarningReporter |
| `0x16a` | CODING_ID_ALARM_MIN_ALARM_SYSTEM_ACTIVATION | B | 1 | `0x6e` | 0x0 | AntiTheftSrv |
| `0x16b` | CODING_ID_AUTONOMOUS_BLOCKING_ALARM_WARNING | B | 1 | `0xa10` | 0x0 | AcpWarningReporter |
| `0x16c` | — |  | 1 | `0xa2a` | 0x0 |  |
| `0x16d` | — |  | 1 | `0xa2b` | 0x0 |  |
| `0x16e` | CODING_ID_ALARM_TEMPERING_ENABLED | B | 1 | `0x6f` | 0x0 | AcpWarningReporter |
| `0x16f` | CODING_ID_MIN_TAMP_ALARM_ACTIVATION | A | 1 | `0x70` | 0x0 | TamperingSrv |
| `0x170` | CODING_ID_TAMPERING_EXT_GSM_ANT_ALARM_WARNING | B | 1 | `0xa11` | 0x0 | AcpWarningReporter |
| `0x171` | CODING_ID_MIN_GSM_ANT_TAMP_ALARM_ACT | A | 1 | `0xa12` | 0x0 | GsmAntennaDiag |
| `0x172` | CODING_ID_TAMPERING_ALARM_EXT_GPS_ANT | B | 1 | `0xa13` | 0x0 | AcpWarningReporter |
| `0x173` | CODING_ID_MIN_GPS_ANT_TAMP_ALARM_ACT | A | 1 | `0xa14` | 0x0 | GpsAntennaDiag |
| `0x174` | CODING_ID_LOW_MAIN_BATTERY_ALARM_WARNING | B | 1 | `0xa15` | 0x0 | AcpWarningReporter |
| `0x175` | CODING_ID_LOW_BUB_ALARM_WARNING | B | 1 | `0xa16` | 0x0 | AcpWarningReporter |
| `0x176` | CODING_ID_BUB_FAULT_ALARM_WARNING | B | 1 | `0xa17` | 0x0 | AcpWarningReporter |
| `0x177` | CODING_ID_BUB_EOL_ALARM_WARNING | B | 1 | `0xa18` | 0x0 | AcpWarningReporter |
| `0x178` | — |  | 1 | `0x7e` | 0x0 |  |
| `0x179` | — |  | 1 | `0x7f` | 0x0 |  |
| `0x17a` | — |  | 1 | `0x9f8` | 0x0 | SvtApp |
| `0x17b` | — |  | 1 | `0x9f9` | 0x0 |  |
| `0x11` | SVT_SESSION_ID | A | 2 | `0x9fa` | 0x0 | SvtApp |
| `0x17d` | — |  | 1 | `0x80` | 0x0 |  |
| `0x182` | — |  | 1 | `0x81` | 0x0 |  |
| `0x183` | — |  | 1 | `0x82` | 0x0 |  |
| `0x184` | — |  | 1 | `0x84` | 0x0 |  |
| `0x185` | — |  | 1 | `0x85` | 0x0 |  |
| `0x186` | CODING_ID_EVT_HISTORY_REPORTING_INTERVAL_FACTOR_IGN_OFF | B | 2 | `0x9fc` | 0x0 | AcpEvHisReporter |
| `0x187` | — |  | 1 | `0x83` | 0x0 |  |
| `0x188` | CODING_ID_EVT_HISTORY_REPORTING_TIMEOUT_FACTOR | B | 2 | `0x9fe` | 0x0 | AcpEvHisReporter |
| `0x189` | GEOFENCE_RADIUS | B | 2 | `0xa00` | 0x0 |  |
| `0x18a` | GEOFENCE_INTERVAL_FACTOR | B | 2 | `0xa02` | 0x0 |  |
| `0x64` | SERVER_HOST_NAME | A | 256 | `0x192` | 0x0 | ConnSrv |
| `0x65` | SERVER_PORT | A | 2 | `0x292` | 0x0 | ConnSrv |
| `0x18e` | — |  | 5 | `0x394` | 0x0 | AcpSmsClient |
| `0x190` | CODING_ID_GPRS_IDLE_TIMEOUT | A | 1 | `0x399` | 0x0 | ConnSrv |
| `0x193` | CODING_ID_EVT_HISTORY_REPORTING_INTERVAL_IGN_ON | B | 2 | `0xa04` | 0x0 | AcpEvHisReporter |
| `0x196` | — |  | 256 | `0x39a` | 0x0 |  |
| `0x61` | APN | A | 256 | `0x49a` | 0x0 | FotaSrv; Nwa |
| `0x62` | GPRS_USER_ID | A | 256 | `0x59a` | 0x0 |  |
| `0x63` | GPRS_PASSWORD | A | 256 | `0x69a` | 0x0 |  |
| `0x19a` | GPRS_DNS1 | A | 256 | `0x79a` | 0x0 |  |
| `0x19b` | GPRS_DNS2 | A | 256 | `0x89a` | 0x0 |  |
| `0x1aa` | CODING_ID_ACC_ACT_DELAY | B | 2 | `0x3e` | 0x0 |  |
| `0x1ab` | CODING_ID_ACC_CHECK_PERIOD | B | 2 | `0x40` | 0x0 |  |
| `0x1ac` | CODING_ID_ACC_PROF1_NUM_OF_PEAKS | B | 2 | `0x42` | 0x0 |  |
| `0x1ad` | CODING_ID_ACC_PROF1_AVERAGE_SPEED | B | 2 | `0x44` | 0x0 |  |
| `0x1ae` | CODING_ID_ACC_PROF1_MAX_PER_OVER_THRESHOLD | B | 1 | `0x46` | 0x0 |  |
| `0x1af` | CODING_ID_ACC_PROF1_TOT_PER_OVER_THRESHOLD | B | 1 | `0x47` | 0x0 |  |
| `0x1b3` | — |  | 9 | `0x0` | 0x8 | eep_read_sim_pin |
| `0x1e6` | — |  | 1 | `0x9a4` | 0x0 |  |
| `0x1e7` | — |  | 1 | `0x9a5` | 0x0 |  |
| `0x1e8` | — |  | 1 | `0x9a6` | 0x0 |  |
| `0x1e9` | — |  | 1 | `0x9a6` | 0x0 |  |
| `0x1ea` | — |  | 1 | `0x9a7` | 0x0 |  |
| `0x1eb` | — |  | 1 | `0x9a8` | 0x0 |  |
| `0x1ec` | — |  | 1 | `0x9a9` | 0x0 |  |
| `0x1ed` | — |  | 1 | `0x9b0` | 0x0 |  |
| `0x1ee` | — |  | 1 | `0x9a4` | 0x0 |  |
| `0x1ef` | — |  | 2 | `0xa20` | 0x0 |  |
| `0x1f0` | CODING_ID_TRACKING_MIN_TIME_FOR_OFM | B | 2 | `0xa22` | 0x0 |  |
| `0x1f1` | CODING_ID_TCU_ACTIVATED | A | 1 | `0xa27` | 0x0 | AcpConnSetupSrv |
| `0x1f2` | BTHF_TYPE | A | 1 | `0xa2c` | 0x0 | AudioManagement |
| `0x1f3` | AUDIO_TYPE | A | 1 | `0xa2d` | 0x0 | AudioManagement |
| `0x1f4` | SW_TYPE | A | 1 | `0xa2e` | 0x0 |  |
| `0x1f5` | ECHO_CANCEL | A | 1 | `0xa2f` | 0x0 |  |
| `0x1f6` | NOISE_CANCEL | A | 1 | `0xa30` | 0x0 |  |
| `0x1f7` | POWER_MODE | A | 1 | `0xa31` | 0x0 |  |
| `0x1f8` | NAD_POWER_ACT | A | 1 | `0xa32` | 0x0 |  |
| `0x1f9` | AUDIO_MODE | I | 1 | `0xa33` | 0x0 |  |
| `0x1fa` | UNIT_MODE | A | 1 | `0xa34` | 0x0 |  |
| `0x1fb` | TEL_NUMBER | A | 16 | `0xa35` | 0x0 |  |
| `0x1fc` | CALL_SWITCH | A | 1 | `0xa45` | 0x0 |  |
| `0x1fd` | — |  | 2 | `0xa47` | 0x0 |  |
| `0x1fe` | — |  | 4 | `0xa49` | 0x0 |  |
| `0x46` | — |  | 1 | `0xa26` | 0x0 |  |
| `0x1ff` | — |  | 1 | `0xa46` | 0x0 |  |
| `0x200` | ECALL_NUMBER | A | 21 | `0x86` | 0x0 |  |
| `0x201` | BCALL_NUMBER | A | 21 | `0xb0` | 0x0 |  |
| `0x202` | SMS_NUMBER | A | 21 | `0x104` | 0x0 | SVTApp |
| `0x203` | — |  | 21 | `0x12e` | 0x0 |  |
| `0x204` | — |  | 1 | `0x53` | 0x0 |  |
| `0x205` | — |  | 1 | `0x58` | 0x0 |  |
| `0x206` | — |  | 1 | `0x56` | 0x0 |  |
| `0x207` | — |  | 1 | `0x5b` | 0x0 |  |
| `0x208` | — |  | 1 | `0x16d` | 0x0 |  |
| `0x209` | — |  | 1 | `0x16e` | 0x0 |  |
| `0x20a` | — |  | 1 | `0x16f` | 0x0 |  |
| `0x20b` | — |  | 1 | `0x170` | 0x0 |  |
| `0x20c` | CONNECTION_NO13_PARAM | B | 1 | `0x171` | 0x0 |  |
| `0x20d` | SMS_SENDING_TIMEOUT | A | 1 | `0x172` | 0x0 |  |
| `0x20e` | CONNECTION_NO14_PARAM | B | 1 | `0x173` | 0x0 |  |
| `0x20f` | — |  | 21 | `0x158` | 0x0 |  |
| `0x210` | CONNECTION_NO15_PARAM | B | 1 | `0x175` | 0x0 |  |
| `0x211` | MAX_SMS_RETRIES | A | 1 | `0x176` | 0x0 |  |
| `0x212` | ACP_REPLY_TIMEOUT | B | 2 | `0x178` | 0x0 | SVTApp |
| `0x213` | VAS_CHKTMR_THRESHOLD | A | 2 | `0xa4e` | 0x0 | AcpWarningReporter |
| `0x214` | — |  | 1 | `0x9ac` | 0x0 |  |
| `0x215` | — |  | 1 | `0x9ad` | 0x0 |  |
| `0x216` | — |  | 1 | `0x9ae` | 0x0 |  |
| `0x217` | — |  | 1 | `0x9af` | 0x0 | SvtApp |
| `0x218` | — |  | 1 | `0x9b0` | 0x0 |  |
| `0x219` | — |  | 1 | `0x9b1` | 0x0 |  |
| `0x21a` | CODING_ID_ECALL_GPS_TRACE_ENABLE | B | 1 | `0x17e` | 0x0 |  |
| `0x21b` | — |  | 1 | `0x174` | 0x0 |  |
| `0x21c` | — |  | 1 | `0x17b` | 0x0 |  |
| `0x21d` | — |  | 1 | `0x17c` | 0x0 |  |
| `0x21e` | — |  | 1 | `0x17d` | 0x0 |  |
| `0x21f` | CODING_ID_SESSION_ID_VAS | B | 4 | `0x180` | 0x0 | AcpWarningReporter |
| `0x220` | — |  | 4 | `0x184` | 0x0 |  |
| `0x221` | — |  | 4 | `0x188` | 0x0 |  |
| `0x222` | — |  | 4 | `0x18c` | 0x0 |  |
| `0x223` | — |  | 1 | `0x17a` | 0x0 |  |
| `0x224` | — |  | 1 | `0x190` | 0x0 |  |
| `0x225` | — |  | 1 | `0xa50` | 0x0 |  |
| `0x226` | — |  | 1 | `0x191` | 0x0 | SVTApp |

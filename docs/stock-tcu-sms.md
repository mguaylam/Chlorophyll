# Original TCU — SMS wake-up trigger and provisioning messages

How the **original** TCU (Continental "Novanto", SW 06.42R) uses SMS: which SMS
wake it up, how configuration/provisioning messages are framed, which SMS
timers exist, and what it sends itself. Companion to
[stock-tcu-power-wake.md](stock-tcu-power-wake.md) (power states around the
wake), [stock-tcu-session.md](stock-tcu-session.md) (what the TCU does after
connecting), [stock-tcu-coding.md](stock-tcu-coding.md) (the coding items
referenced below) and [protocol-server.md](protocol-server.md) (the server
side of the wake). Analysis method and marker rules:
[reverse-engineering.md](reverse-engineering.md). Marker `[VERIFIED: decomp
@0xA0xxxxxx]` = read in decompiled code (function entry, SW 06.42R), `disasm`
= read in disassembly, `bytes` = read from the image.

**Summary — the project's open question answered.** The real TCU *does* look
at the SMS content: it wakes only when the message payload starts with the
exact, case-sensitive 29-byte ASCII prefix `NISSAN_EVIT_TELEMATICS_CENTER`
`[VERIFIED: decomp @0xA02B3A68]`. There is **no sender-number check** anywhere
in that path `[VERIFIED: decomp @0xA02B3A68]` — the function never touches the
sender address or any configured number. A non-matching SMS is logged and
ignored; it is not replied to, forwarded or deleted by this code path
`[VERIFIED: decomp @0xA02B3A68]`. Extra bytes after the 29-byte prefix are
ignored (a plain `strncmp` against 29 bytes) `[VERIFIED: decomp @0xA02B3A68]`,
so the stock server may append payload. All SMS application clients register
for **binary-format** SMS only, so the stock trigger message is delivered by
the modem as a binary SMS whose bytes are the ASCII text
`[VERIFIED: disasm @0xA0258998]`, `[TO CONFIRM: inference — no text-format
client exists; how the network/modem classify the message is modem-side]`.
Separately, a *second* SMS channel exists: multi-part binary "ACP SMS" messages
that carry provisioning/activation data — that machinery is stock-TCU-only and
the replacement does not need it.

## 1. Inbound path

| Stage | What happens | Evidence |
|---|---|---|
| Modem entry | Each SMS entry carries a format byte: **1 = text, 2 = binary** (`+0x1A1`), a sender-address string (`+0x04`), and a 32-bit payload length (`+0x1A4`) | `[VERIFIED: decomp @0xA030FD8C, @0xA030FD94, @0xA03F6CEC]`, use `[VERIFIED: disasm @0xA02E7F6C]` |
| Storage | Managed by the platform AT stack (`+CPMS`/`+CMGR` parsers, `AT+CMGD=` delete); which storage (SIM/ME) is selected at runtime | `[VERIFIED: bytes — AT parse strings in the image]`; selection `[TBD]` |
| `SmsSrv::onSmsEntryReceived` | Copies text payloads as `strlen+1` bytes (NUL included), binary payloads raw; stores a copy as an `AcpSms` object in a **20-slot rotating history** inside `SmsSrv` (slot stride 0x1A8, slot counter at `SmsSrv+0x2188`, wraps at 20); unexpected format → trace `"SmsSrv::onSmsEntryReceived  unexpected SMS format at loc=%u"`, no notification | `[VERIFIED: decomp @0xA02E7F6C]`, slots/counter `[VERIFIED: disasm @0xA02E7F6C]` |
| `AcpSms` object | u16 capacity `+0x22` (0x21 here), u32 length `+0x24`, data bytes `+0x28` (NUL appended after copy), sender address copied (≤ 0x21 chars) | `[VERIFIED: decomp @0xA02E8698, @0xA0314A18, @0xA0314A28]` |
| Client dispatch | `SmsSrv::registerClient` keeps `{client, mask}` nodes; a client is notified when `(format & ~mask) == 0`. Matched clients receive a virtual call with Rhapsody event **0x6594** whose payload is the `AcpSms*` | register `[VERIFIED: decomp @0xA02842FC]`; mask builder `[VERIFIED: disasm @0xA0284398]`; match `[VERIFIED: decomp @0xA03149F0]`; event ctor `[VERIFIED: decomp @0xA02B09CC]`, id word `[VERIFIED: bytes @0xA02B0A08]`; notify loop `[VERIFIED: disasm @0xA02E7F6C]` |
| Registered clients | `AcpSmsClient` (mask 2), ECALL SMS-ack waiter (mask 2), several Bsp/diag services (mask 2), one Bsp-level service with mask 3 (text+binary). **No text-only client.** | `[VERIFIED: disasm @0xA0258998, @0xA02F89B8, @0xA018AEDC, @0xA018EB6C, @0xA024E304, @0xA024E3FC, @0xA026305C, @0xA026329C, @0xA0263674, @0xA028A8FC, @0xA0294328, @0xA0249ADC]` |
| Status events | `SmsSrv::onSmsStatusChanged` distinguishes `SMS_STORAGE_READY` (2), `SMS_NEW_MSG` (3), `SMS_MSG_STORAGE_FULL` (4) and forwards them to a single observer object at `SmsSrv+0x218C` | `[VERIFIED: decomp @0xA02E8364]`; observer identity and its reaction to storage-full `[TBD]` |

Event ids seen on this path (Rhapsody type ids from literal pools): 0x6594 =
"SMS entry received", 0x5913 = second SMS event handled identically, 0x5911 =
"MSG received" (activation message), 0x5916 = wake-SMS verdict, 0x4971 =
shutdown `[VERIFIED: bytes @0xA027CB70, @0xA027CB74, @0xA027CB78, @0xA02B3C94, @0xA0279244]`,
dispatch `[VERIFIED: disasm @0xA027CA4C]`.

## 2. Wake trigger (the rule)

The handler is `AcpConnSetupSrv::onSmsReceived` (22 lines, fully recovered):

1. Reject a null SMS pointer (trace `"AcpConnSetupSrv::onSmsReceived: invalid
   SMS received; pointer=0"`); otherwise log `"AcpConnSetupSrv::EV:
   onSmsReceived: SMS received"`, `"SMS data: %s"`, `"SMS length: %d"`.
2. `ok = (strncmp(data, "NISSAN_EVIT_TELEMATICS_CENTER", 29) == 0)` — the
   constant is exactly 29 bytes, at 0xA02B3BC8 `[VERIFIED: decomp @0xA02B3A68]`,
   string `[VERIFIED: bytes @0xA02B3BC8]`. The comparison helper is a bytewise
   strncmp: it stops at a NUL in the SMS data or after 29 bytes, and is
   case-sensitive `[VERIFIED: decomp @0xA0247A88]`.
3. Log `"valid EV SMS received"` / `"Invalid EV SMS received"`, then send
   event **0x5916** with a one-byte payload = ok (1/0) to the object at
   `this+0x4AC` (EvApp) `[VERIFIED: decomp @0xA02B3A68]`, event id word
   `[VERIFIED: bytes @0xA0279244]`.

**Exact rule:** the payload must be at least 29 bytes and equal
`NISSAN_EVIT_TELEMATICS_CENTER` in its first 29 bytes; anything after byte 29
is ignored; a NUL-terminated shorter payload never matches. **The sender
address is not consulted** — not against coding 0x202 `SMS_NUMBER` nor any
other number.

On a **match** `[VERIFIED: disasm @0xA026F60C]` (block inside the EvApp state
handler, gated on EvApp state field == 5):

- Trace `"--------- EvApp: permissionReceived: %d, controlledVersion: %d"`
  with two global RAM bytes (0xB02E7D89 "permissionReceived",
  0xB000FF94 "controlledVersion"), then `"--------- EvApp: valid ev sms
  received"`.
- If additionally `(controlledVersion & ~permissionReceived) == 0`, EvApp sets
  its trigger flag (`EvApp+0x252 = 1`) and a global byte at 0xB02E7D8B = 1;
  otherwise it logs `"--------- EvApp: not trigger"`. Either way the state
  fields are set to 5 and the event is consumed. The two flags are written by
  other EvApp code (`"--------- EvApp: permission received"`,
  `"--------- EvApp: Idle"`); their exact semantics `[TBD]`.
- What follows (strings of the next EvApp step): `"--------- EvApp: other app
  is running, wait"`, `"--------- EvApp: wait for send result"`,
  `"--------- EvApp: send RFN message"`, `"--------- EvApp: send result:
  success"`, `"--------- EvApp: wait for RFC message"` — i.e. EvApp waits for
  exclusive connection access (the PrioActivationSrv arbiter; its clients
  SvtApp, AcpEvHisReporter, EventPositionLoggingSrv, ECALL, AcpSmsClient,
  MaintModeApp, TeleDiagApp all call `startRequest` `[VERIFIED: decomp
  @0xA033E848]` callers list) and then reports over the ACP connection. The
  exact chain from the trigger flag to the TCP connect `[TBD]` — upstream
  repo documents connect → INIT → command response with a ~20–30 s timeout
  `[TO CONFIRM: opencarwings, protocol-server.md]`; server address/port come
  from coding 0x64/0x65 (see [stock-tcu-coding.md](stock-tcu-coding.md)).

On a **non-match**: the same event with payload 0
(`"--------- EvApp: invalid ev sms received"`), no trigger flag, no reply, no
delete, no forwarding. (`BspSms::deleteSmsMsg` exists but is invoked only on
explicit client requests `[VERIFIED: decomp @0xA0184248]`; whether the modem
stack itself auto-deletes read messages `[TBD]`.)

Note the wake SMS carries **no** VDE header and passes **no** identity check —
the check is purely the 29-byte content compare. (The VDE validation described
in §4 applies to the AcpSmsClient provisioning channel, not to this path.)

## 3. Timers and counters

| Item | Coding id | Facts |
|---|---|---|
| `WAITING_TIME_FOR_SMS` | 0x14C | u8 at EEP offset 0x9F7. Reader accepts values 1…120 (0x78); on read failure or out-of-range value it **falls back to 0x78** and traces `"CODING_ID_WAITING_TIME_FOR_SMS: Read failed (%d)."` `[VERIFIED: decomp @0xA02E6A50]`. Unit `[TBD]` (minutes most likely — a 120-unit post-ignition-off window). Consumed via a power-coding holder object. |
| SMS timer state machine | — | States 7/8/9 with a one-shot timer: start → `"SMS timer started."`; expiry → state 9, flag set, `"SMS timer expired."`; ignition-on events stop it → `"IGN ON, Running, stop SMS timer"` / `"IGN ON, expired, stop SMS timer"`, `"SMS timer inactive."`. Timeout value taken from the holder object `[VERIFIED: decomp @0xA025D924]`; wiring of the 0x14C value into that object `[TBD]`. This is the "modem stays SMS-reachable after ignition-off" window — see [stock-tcu-power-wake.md](stock-tcu-power-wake.md). |
| `SMS_SENDING_TIMEOUT` | 0x20D | u8; read by the SVT app block (traces `"SVTApp: Read of SMS sending timeout failed (%d)!"`) and by FOTA-region code `[VERIFIED: decomp @0xA02F0D4C]`; unit/usage per consumer `[TBD]` |
| `MAX_SMS_RETRIES` | 0x211 | u8; same SVT block (`"maximum SMS retry times"`) `[VERIFIED: decomp @0xA02F0D4C]` |
| `ACP_REPLY_TIMEOUT` / ACP retries | 0x212 / (same block) | read together with the above `[VERIFIED: decomp @0xA02F0D4C]` |

## 4. Provisioning SMS formats (stock TCU only)

This section describes the factory activation/provisioning channel. **The
replacement does not need any of it** — it hardcodes its own server (see
[protocol-server.md](protocol-server.md)); this is documentation of the stock
behaviour.

Transport: multi-part **binary** ACP SMSes handled by `AcpSmsClient` (fragment
reassembly) and delivered to `AcpConnSetupSrv` as "MSG" events (0x5911).

### 4.1 Framing

Each fragment payload `[VERIFIED: decomp @0xA02FB568, @0xA02FB558, @0xA0321764]`:

| Offset | Content |
|---|---|
| 0 | sessionId (u8) |
| 1 | seqNr (bits 0–6) + "more fragments" flag (bit 0x80) |
| 2… | one TLV field: the **VDE** (vehicle descriptor), then the message body |

TLV encoding (one byte carries type in bits 7–5 and length in bits 4–0; bit 5
set extends the length over 1–2 more bytes) `[VERIFIED: decomp @0xA03216B8,
@0xA0345300]`; the VDE field's total size is header+payload length
`[VERIFIED: decomp @0xA03453D8]`, and the **message body starts at
2 + VDE-size** as a sequence of length-prefixed fields `[u8 len][len bytes]`
(field walk `[VERIFIED: decomp @0xA036D974]`).

VDE validation (`AcpSms::isVdeCorrect`): a bitmap byte (extended bitmap when
bit 0x80), then sub-TLVs compared against the TCU's own identity — `0x51` +
17-byte VIN, `0x48` + 8-byte serial (coding 0x102), `0x88` + 8-byte numeric,
`0x8A` + 10-byte string. Any mismatch rejects the whole SMS
(`"AcpSmsClient::isValidSms: SMS with invalid VDE received"`, reply
`"Invalid SMS received"`) `[VERIFIED: decomp @0xA02FB580]`; identity getters
`[VERIFIED: decomp @0xA031A090, @0xA03BEFA4]`, serial coding id word
`[VERIFIED: bytes @0xA03BF014]`.

### 4.2 First SMS — authentication key

The first fragment (seqNr 0) must carry, directly at the body start, the
4-byte authentication key — no length prefix — which is stored into coding
**0x18E** `[VERIFIED: decomp @0xA0310D68]`, extractor
`[VERIFIED: decomp @0xA0344F78]`, id word `[VERIFIED: bytes @0xA0310E40]`,
store helper `[VERIFIED: decomp @0xA033B790]`. Traces:
`"AcpSmsClient::procFirstSms: authentication key = %s"`,
`"AcpSmsClient::procFirstSms: startCodingSession() failed; error=%d"` (the
store is wrapped in a coding session).

### 4.3 Second SMS — server and GPRS configuration

Read from the reassembled buffer, fields by number
`[VERIFIED: decomp @0xA0310898]`, extractors
`[VERIFIED: decomp @0xA034512C, @0xA0345184, @0xA03450E0, @0xA0344FAC, @0xA0345094, @0xA0345048, @0xA0344FF8, @0xA03451D8]`:

| # | Length | Content | Trace | Coding id |
|---|---|---|---|---|
| 1 | any ≠ 0 | server host name | `"received host name = %s"` | 0x64 |
| 2 | **must be 2** | server port (u16) | `"received port number = %d"` | 0x65 |
| 3 | any ≠ 0 | GSM provider | `"received gsm provider = %s"` | 0x196 |
| 4 | any ≠ 0 | APN | `"received apn = %s"` | 0x61 |
| 5 | any ≠ 0 | GPRS username | `"received gprs username = %s"` | 0x62 |
| 6 | any ≠ 0 | GPRS password | `"received gprs password = %s"` | 0x63 |
| 7 | **must be 4** | first DNS (u32, printed dotted) | `"received first DNS = %s"` | 0x19A |
| 8 | **must be 4** | second DNS (u32, dotted) | `"received second DNS = %s"` | 0x19B |

Byte order of the 2/4-byte fields on the wire `[TBD]` (little-endian assumed).
Coding-item descriptions: [stock-tcu-coding.md](stock-tcu-coding.md).

### 4.4 Activation / deactivation request

- Validity: total length ≥ 0x2A (42), declared VDE length must match, VDE must
  parse, plus a charset/format check `[VERIFIED: decomp @0xA02FBD80]`.
- **Deactivation flag: byte at message offset +0xBC** — non-zero means
  deactivation request `[VERIFIED: decomp @0xA02FBD58]`.
- Processing (`AcpConnSetupSrv::onMsgReceived`): deactivation requires the TCU
  to be activated (`"procDeactReq: TCU must be activated before"`) and allowed
  (`"deactivation not allowed"`), re-checks the authentication key
  (`"received authentication key invalid"`); failures reply
  `"invalid deactivation SMS received"` / `"invalid deactivation MSG received"`
  `[VERIFIED: decomp @0xA02B3840, @0xA02E1354 + trace strings]`.
- Activation path: format check (`isRecGprsDataFormatOk`), key check
  (`isRecAuthKeyOk` — prints the received key as 8 hex bytes; the decompiled
  function returns success unconditionally, the compare against stored 0x18E
  `[TO CONFIRM: inference — comparison not visible in the decompiled body]`),
  activated-state check, then the GPRS/server values are stored
  (`"AcpConnSetupSrv::storeRecGprsData: received APN address = %s"` etc.;
  APN/login/password/ip address/port) `[VERIFIED: decomp @0xA0310FC8,
  @0xA0310F20, @0xA0311018, @0xA0311094]`. Activation persists via
  `setTcuActivated` writing a one-byte coding item
  (`CODING_TCU_ACTIVATED`, 0x1F1 per [stock-tcu-coding.md](stock-tcu-coding.md))
  `[VERIFIED: decomp @0xA02B3644]`, id `[TO CONFIRM: inference — coding table]`.
- Fragment sessions: sessionId must equal the receiver's current session
  (else `"SMS with sesId=%d/seqNr=%d is outdated"` + error reply); on
  completion the fragments are combined, both processors run, fragments are
  cleared and the session id rolls over (id+1) mod 256
  `[VERIFIED: decomp @0xA027C4A0, @0xA02B33A8, @0xA02B3460, @0xA02E1120]`.

## 5. Outbound SMS

The TCU sends SMS through `BspSms::sendSmsMsg` (PID **0x66**): destination
number (≤ 0x21 chars), payload (≤ 0x17C = 380 bytes) with a format byte, and a
second number (≤ 0x20 — service centre); success trace
`"sendSmsMsg sucessful"`, failure `"Fail to send SMS(response_id=%d)"`
`[VERIFIED: decomp @0xA0278694, trace strings @0xA0278778, @0xA02E84F8]`.

Senders found: `AcpSmsClient::sendAuthMsg` (reads coding items including the
0x18E key, `"wait for send result"`) `[VERIFIED: decomp @0xA027C630]`; SVT
tracking SMS (retry/timeout per §3) `[VERIFIED: decomp @0xA02F0D4C]`; eCall
SMS (`"ECALL::smsSendStatus sms status %d"`, a binary-SMS ack waiter registers
with SmsSrv) `[VERIFIED: bytes @0xA0255D8C, disasm @0xA02F89B8]`; FOTA-region
senders `[VERIFIED: decomp @0xA02C01D0, @0xA02EF5E0]`. Destination numbers
come from coding 0x200 `ECALL_NUMBER` / 0x201 `BCALL_NUMBER` / 0x202
`SMS_NUMBER` (str[21] each, see [stock-tcu-coding.md](stock-tcu-coding.md));
the diagnostic dump prints `"SMS1  Number: %s"` / `"SMS2  Number: %s"`
`[VERIFIED: bytes @0xA02A2D38]`. Exact consumer↔number pairing beyond eCall
`[TBD]`.

## 6. What the replacement must implement

Checklist for the ESP32-S3 + LTE replacement:

- [ ] Wake detection: accept any inbound SMS whose payload **starts with the
      exact ASCII bytes `NISSAN_EVIT_TELEMATICS_CENTER`** (29 bytes,
      case-sensitive, no NUL required, trailing content ignored, sender
      ignored). Software compare — the stock text/binary format split does not
      need to be reproduced on the LTE modem.
      `[VERIFIED: decomp @0xA02B3A68]`
- [ ] After the wake: connect to the configured server host/port, send the
      INIT/logon packet, execute the command response, close — per
      [protocol-server.md](protocol-server.md) /
      [stock-tcu-session.md](stock-tcu-session.md).
- [ ] An ignition-off "SMS reachability window" analogous to
      `WAITING_TIME_FOR_SMS` (stock range 1…120, fallback 120, unit minutes — see
[stock-tcu-power-wake.md](stock-tcu-power-wake.md))
      if SMS wake is kept — coordinate with the power budget in
      [stock-tcu-power-wake.md](stock-tcu-power-wake.md) /
      [hardware.md](hardware.md).
- [ ] Nothing else from this page: VDE headers, fragmentation, provisioning,
      ACP-SMS replies and all outbound SMS classes are stock-only.
- If a future backend ever needs to wake an *unmodified* stock TCU: send a
  binary-format SMS (8-bit data coding) whose payload bytes are exactly
  `NISSAN_EVIT_TELEMATICS_CENTER` (nothing else required; appending data is
  tolerated by the prefix compare). The TCU will then connect to *its*
  provisioned server — which for a stock TCU is the Nissan backend, so this
  only matters for hybrid setups.

## 7. Stock-TCU-only notes

Not needed by the replacement, documented for completeness:

- VDE identity header and validation binding every ACP SMS to VIN/serial data.
- First/second provisioning SMS, activation/deactivation requests, persisted
  activated flag.
- Fragment sessions with sessionId/seqNr/moreBit and (id+1) mod 256 rollover.
- ACP-SMS error replies (`"Invalid SMS received"`, outdated-session notices).
- Outbound SVT/eCall/FOTA SMS with retry and timeout coding items.
- `SmsSrv` 20-slot SMS history and the BspSms PID surface
  (list/read/delete/send, `BspSms::pidResponse`).

## 8. Open items

1. Which object receives event 0x6594 for the `AcpConnSetupSrv` instance — own
   registration vs. derivation from `AcpSmsClient` (shared init function calls
   the AcpSmsClient initialiser then sets up its own state
   `[VERIFIED: decomp @0xA0249838, @0xA0258ED0]`; derivation is
   `[TO CONFIRM: inference — shared +0x58 flag cluster and initialiser]`).
2. Chain from the EvApp trigger flag to the TCP connect; where the ~20–30 s
   command timeout lives `[TBD]`.
3. `WAITING_TIME_FOR_SMS` unit; which event arms the SMS timer.
4. Byte order of the u16 port / u32 DNS fields; the real authentication-key
   comparison in the activation path.
5. VDE extended-bitmap semantics; identity of the 0x88 (8 B numeric) and
   0x8A (10 B) fields.
6. SMS storage (SIM/ME) selection; behaviour on `SMS_MSG_STORAGE_FULL` beyond
   forwarding to the observer.
7. Whether the first-SMS key field really has no length byte on the wire.
8. Semantics of the EvApp "permissionReceived"/"controlledVersion" flags.

## 9. Evidence index (function → role)

| Address | Role |
|---|---|
| 0xA02B3A68 | `AcpConnSetupSrv::onSmsReceived` — the wake trigger (strncmp, 29 bytes) |
| 0xA02B3BC8 | the `NISSAN_EVIT_TELEMATICS_CENTER` constant |
| 0xA0247A88 | strncmp helper (case-sensitive, stops at NUL / n bytes) |
| 0xA0279210 / 0xA0279244 | wake-verdict event ctor / id 0x5916 |
| 0xA026F5F0 (block 0xA026F60C) | EvApp state handler consuming 0x5916 (trigger flag) |
| 0xA02E7F6C | `SmsSrv::onSmsEntryReceived` — format split, AcpSms copy, 20-slot history, client notify |
| 0xA02E8364 | `SmsSrv::onSmsStatusChanged` — storage status forwarding |
| 0xA02842FC / 0xA0284398 / 0xA03149F0 | registerClient / format-mask builder / mask match |
| 0xA02B09CC / 0xA02B0A08 | event 0x6594 ctor / its id word |
| 0xA02BA528 | `SmsSrv` event dispatch (entry-received / status-changed) |
| 0xA0258964 / 0xA0258ED0 / 0xA0249838 | `AcpSmsClient` init (mask 2, arbiter client id 15) / state init / shared init |
| 0xA0258DFC / 0xA027C4A0 | `AcpSmsClient` dispatch / `onSmsReceived` (fragment sessions) |
| 0xA02B33A8 / 0xA02B3460 / 0xA03107B4 / 0xA02E1040 / 0xA02E1120 | first/second fragment handling, combine, clear, complete-message processor |
| 0xA02B3294 / 0xA02FB580 | `isValidSms` / `AcpSms::isVdeCorrect` |
| 0xA03216B8 / 0xA0345300 / 0xA03453D8 / 0xA0321764 / 0xA02FB558 / 0xA02FB568 | TLV header size / TLV length / VDE size / more-flag / seqNr / sessionId |
| 0xA0310D68 / 0xA0344F78 | procFirstSms / key extractor |
| 0xA0310898 + 0xA034… extractors | procSecondSms and the field walk |
| 0xA033B790 / 0xA033BA40 | coding-item store helpers (string / numeric) |
| 0xA02B3840 / 0xA02FBD80 / 0xA02FBD58 / 0xA02E1354 | onMsgReceived / activation-msg validity / deactivation flag / procDeactReq |
| 0xA0310F20 / 0xA0310FC8 / 0xA0311018 / 0xA0311094 / 0xA02B3644 | key check / GPRS-format check / activated check / GPRS store / setTcuActivated |
| 0xA027C630 / 0xA027C34C | sendAuthMsg / send-result handler |
| 0xA02E6A50 / 0xA025D924 | WAITING_TIME_FOR_SMS reader / SMS-timer state machine |
| 0xA0278694 / 0xA0184248 | BspSms sendSmsMsg (PID 0x66) / deleteSmsMsg |
| 0xA02F86B8 | ECALL SMS-ack waiter (binary-SMS client) |
| 0xA02F0D4C | SVT coding block (0x20D timeout, 0x211 retries, 0x212 reply timeout) |
| 0xA033E848 / 0xA03F74EC / 0xA02BDAE4 | PrioActivationSrv startRequest / getClientState / registerClient |

# SMS handling — Nissan Leaf TCU firmware SW 06.42R

Scope: SmsSrv, BspSms, AcpSmsClient, AcpSms, PrioActivationSrv, AcpConnSetupSrv SMS paths.
Evidence markers: [D] = read in pseudocode/disassembly (address given), [I] = inferred (from what), [?] = not determined.

## 1 Summary

- **The TCU reacts to SMS content, not to the sender**: `AcpConnSetupSrv::onSmsReceived` (0xa02b3a68) fires
  when the SMS payload starts with the exact 29 ASCII bytes `NISSAN_EVIT_TELEMATICS_CENTER` (strncmp,
  case-sensitive, prefix match, longer payloads OK). **No sender-number check exists in this path.** [D]
- Every inbound SMS (text or binary format) is wrapped by `SmsSrv` into an `AcpSms` object (payload +
  sender address) and delivered to all registered clients whose format mask matches; all application
  clients register for **binary (mask 2)** only, so the wake SMS must be delivered by the modem in binary
  format with the ASCII bytes as payload. [D]
- On a match, AcpConnSetupSrv posts Rhapsody event 0x5916 (u8 payload = 1) to EvApp, which validates two
  "permission" RAM flags and sets a trigger flag; on a non-match it posts 0 with payload 0 and the SMS is
  otherwise ignored. The SMS is not deleted by this path. [D]
- Separately, `AcpSmsClient` reassembles **multi-part binary ACP SMSes** carrying provisioning/activation
  messages (VDE identity header, sessionId/seqNr transport header, length-prefixed fields) — stock-TCU-only. [D]
- The TCU does send SMS (ACP auth messages, SVT tracking with retries, eCall SMS, FOTA) via
  `BspSms::sendSmsMsg` (PID 0x66). [D]

## 2 Inbound path

### 2.1 Objects and entry format [D]
- `BspSmsEntry` fields used by SmsSrv (getter addresses): +0x04 = sender address string (printed %s,
  sub_a03f6cec), +0x1a1 = u8 format: **1 = text, 2 = binary** (sub_a030fd8c), +0x1a4 = u32 payload length
  (sub_a030fd94), payload pointer via sub_a03f6cf4. Seen in the disassembly of 0xa02e7f6c.
- SMS storage location (SIM vs ME) is managed by the platform AT stack: `+CPMS: "%s",%d,…` parse strings
  (platform_strings 0xa0126898), `+CMGR:` parse family, `AT+CMGD=` (app_strings 0xa0309594). Which storage
  is selected at runtime: [?].
- `SmsSrv::onSmsEntryReceived` (0xa02e7f6c + disasm): for text copies `strlen+1` bytes (NUL included),
  for binary copies the raw length; builds an `AcpSms` in a **20-slot rotating history array inside SmsSrv**
  (slot = SmsSrv + idx*0x1A8 + 0x68; idx counter at SmsSrv+0x2188, wraps mod 20), then notifies clients.
  Other format → trace "SmsSrv::onSmsEntryReceived  unexpected SMS format at loc=%u", no notification.
- `AcpSms` layout [D: setter sub_a02e8698, getters sub_a0314a18/sub_a0314a28]: +0x22 u16 capacity (0x21
  here), +0x24 u32 length, +0x28 byte[] data, NUL appended after copy; sender address copied (≤ 0x21 chars,
  sub_a02421e8).

### 2.2 Client registration and notify [D]
- `SmsSrv::registerClient` (0xa02842fc): node {vptr, client*, mask} appended at SmsSrv+8; type 0 rejected
  ("client not registered because no SMS type specified").
- Mask builder sub_a0284398: bit0=text(1), bit1=binary(2), bits 2/3/4 = other flags; ≥0x1f → 0xff.
- Match test sub_a03149f0 = `(requested & ~clientMask) == 0`. Matched client gets virtual call
  (client vtable+8) with event **0x6594** (ctor sub_a02b09cc, payload = AcpSms* at event+0x14).
- Registered clients (all 0xa02842fc call sites, mask from disasm): AcpSmsClient init 0xa0258964 (mask 2,
  SmsSrv at obj+0x4d4), ECALL waitForAckSms 0xa02f89b8 (2), a class with SmsSrv at +0xb8c also registering
  PrioActivationSrv clientId 2 (0xa018eb6c, mask 2), Bsp/diag classes (SmsSrv at +0xa50 / +0x7b0 / +0x834,
  mask 2), one Bsp-level class with computed mask **1|2=3** (0xa0249adc). **No text-only client.**

### 2.3 Event dispatch [D]
- Rhapsody event ids (literal-pool words): 0x6594 = SMS entry received (payload AcpSms*); 0x5913 = second
  SMS-related event, handled identically; 0x5911 = "MSG received" (activation, payload = AcpMsg);
  0x5916 = wake-SMS verdict (payload u8); 0x4971 = shutdown.
- `AcpConnSetupSrv` takeEvent 0xa027ca4c (state-4 wrapper 0xa02590f0): 0x5911 → onMsgReceived 0xa02b3840;
  0x6594/0x5913 → onSmsReceived 0xa02b3a68; default 0xa02b3c18 (only 0x4971 acts).
- `AcpSmsClient` takeEvent 0xa0258dfc (state 0xc at obj+0x4f8): 0x6594/0x5913 → onSmsReceived 0xa027c4a0
  (fragment logic). Which object receives 0x6594 for AcpConnSetupSrv instances: [I] AcpConnSetupSrv is
  AcpSmsClient-derived — the shared init behavior sub_a0249838 calls AcpSmsClient::x (0xa0258964) then
  0xa0258ed0 (state init: +0x4dc=2, +0x4f8=0xc, +0x4e8=4), and the flag cluster obj+0x58/59/5a is shared;
  its takeEvent override then handles 0x6594 (wake check) so the wake SMS does **not** need the VDE
  header. Not 100% proven [?] — see §9.1.

### 2.4 Status changes [D]
- `SmsSrv::onSmsStatusChanged` (0xa02e8364): status u8: 2 → "SMS_STORAGE_READY", 3 → "SMS_NEW_MSG",
  4 → "SMS_MSG_STORAGE_FULL", other → default event; statuses are forwarded to a single observer object at
  SmsSrv+0x218c via its vtable+0x10. Observer identity and any reaction to STORAGE_FULL (e.g. deleting
  old messages): [?].

## 3 Wake trigger (key finding)

### 3.1 The check [D: 0xa02b3a68 (22 lines) + sub_a0247a88 disasm]
```
onSmsReceived(this, sms /*AcpSms**/):
    this+0x5a = 1; this+0x59 = 0
    if (!sms): error "AcpConnSetupSrv::onSmsReceived: invalid SMS received; pointer=0"; return
    info "AcpConnSetupSrv::EV: onSmsReceived: SMS received"
    info "SMS data: %s" (sms->data = sms+0x28); info "SMS length: %d" (u16 of sms->len)
    ok = strncmp(sms->data, "NISSAN_EVIT_TELEMATICS_CENTER" @0xa02b3bc8, 29) == 0
    info ok ? "valid EV SMS received" : "Invalid EV SMS received"
    send event 0x5916 (payload u8 = ok) to *(this+0x4ac)   /* EvApp */
```
- strncmp (sub_a0247a88): bytewise, stops at a NUL in the SMS data or after 29 bytes; equal only if all 29
  bytes match and none was NUL.
- **Trigger condition**: payload ≥ 29 bytes AND payload[0..28] == `NISSAN_EVIT_TELEMATICS_CENTER`
  (ASCII, case-sensitive). Bytes after 29 are ignored; no NUL required at exactly 29. A shorter
  (NUL-terminated) payload never matches.
- **Sender address is not consulted** — the function never touches the AcpSms address field, nor coding
  0x202 SMS_NUMBER, nor any other number. (SMS_NUMBER is read elsewhere, for outbound SMS: sites
  0xa028987c, 0xa02a2190 diag dump, 0xa02c01d0, 0xa02ef5e0.)
- 29 == strlen("NISSAN_EVIT_TELEMATICS_CENTER"); the string constant is exactly these 29 chars.
- No validity/VDE check, no state precondition in this function; the event is sent for every SMS that
  reaches it, matching or not.

### 3.2 What happens on a match [D]
- Consumer of 0x5916: EvApp state handler (0xa026f5f0 block at 0xa026f60c..0xa026f6f0, gate
  EvApp+0x28c == 5):
  - trace "--------- EvApp: permissionReceived: %d, controlledVersion: %d" — the two RAM bytes
    0xb02e7d89 (permissionReceived) and 0xb000ff94 (controlledVersion).
  - payload 1 → "--------- EvApp: valid ev sms received"; payload 0 → "--------- EvApp: invalid ev sms
    received".
  - payload != 0 **and** `(controlledVersion & ~permissionReceived) == 0` → EvApp+0x252 = 1 (trigger flag)
    and RAM 0xb02e7d8b = 1; else → "--------- EvApp: not trigger" (RAM 0xb02e7d8b is also written by the
    test helper "--------- EvApp: simulation: receive SMS" at 0xa044231c, and read by EvApp code near
    0xa026fb04).
  - Either way EvApp+0x288/+0x28c = 5 and the event is consumed.
- The two RAM flags are set by other EvApp code ("--------- EvApp: permission received" 0xa029d4ac writes
  0xb02e7d89; "EvApp: Idle" writes 0xb000ff94) — semantics (vehicle permissioning / controlled version)
  [?].
- After the trigger: EvApp flow strings in the following function (0xa026f772 area): "--------- EvApp:
  other app is running, wait" / "wait for send result" / "send RFN message" / "send result: success" /
  "wait for RFC message" — i.e. EvApp waits for exclusive access (PrioActivationSrv arbitrating the
  connection; clients SvtApp, AcpEvHisReporter, EventPositionLoggingSrv, ECALL, AcpSmsClient, MaintModeApp,
  TeleDiagApp all call startRequest 0xa033e848) and then reports/commands over the ACP connection. The
  exact call chain from the trigger flag to the TCP connect (and the ~20–30 s upstream-observed timeout)
  is not fully resolved [?]; EvApp function 0xa026f772 decompiles poorly (thumb). Upstream repo documents
  the behavior: connect to provisioned server:port, send INIT, wait for command response.
- Server address/port used for the connection = coding 0x64/0x65 (provisioned; factory default in flash
  data zone: `nissan-eu-dcm-biz.viaaq.eu`, APN `gdc.nissan.cxn`, port 55230 per repo docs) [I: NOTES §7/§13 + repo docs].

### 3.3 Non-matching SMS [D]
- 0x5916 with payload 0 → "invalid ev sms received", no trigger flag. The SMS is not deleted, replied to,
  or forwarded by this path (BspSms::deleteSmsMsg 0xa0184248 exists but is invoked per explicit client
  request; AcpSmsClient::clearRecSmsFragments 0xa02e1040 only clears RAM copies). Whether the platform
  modem stack auto-deletes read messages: [?].

## 4 Provisioning / activation SMS formats [stock-TCU-only]

Transport = binary ACP SMSes via AcpSmsClient (fragments) and delivery as event 0x5911 to
AcpConnSetupSrv::onMsgReceived.

### 4.1 Framing [D]
- Each fragment SMS payload: `[0] u8 sessionId`, `[1] u8 seqNr (bits 0..6) | moreBit (bit 0x80)`
  (getters sub_a02fb568/sub_a02fb558/sub_a0321764; "more" bit clear = last fragment).
- At offset 2 begins a TLV field (the VDE): header size decoded by sub_a03216b8 — byte b: `(b & 0x20)==0`
  → 1-byte header; else next byte b2: `(b2 & 0x80)==0` → 2-byte header; else 3. Length decoded by
  sub_a0345300: `b & 0x1f`, extended: `(b2 & 0x7f) | ((b&0x1f)<<7)`, further `(b3 & 0x7f)<<14`. So one
  byte encodes type (bits 7..5) and length (bits 4..0) when bit 5 clear. 0xffff = out-of-bounds marker.
- `sub_a03453d8` = total VDE field size (header+payload) ⇒ ACP **body starts at offset 2+VDEsize**.
- VDE content (isVdeCorrect 0xa02fb580): payload starts with a bitmap byte (extended: second bitmap byte
  if bit 0x80); bit 0x20 → VIN sub-TLV `0x51` + 17 bytes (string-compared with the TCU's VIN, getter
  sub_a031a090); bit 0x10 → `0x48` + 8 bytes SERIALNC (coding 0x102, getter sub_a03befa4); remaining bit
  → `0x88` + 8 bytes numeric (getter sub_a02ee734); extended bitmap bit 0x10 → `0x8A` + 10 bytes (getter
  sub_a036b00c, "invalid ICCID" trace if the numeric field was absent). Any mismatch ⇒ whole SMS rejected
  ("AcpSmsClient::isValidSms: SMS with invalid VDE received" + reply "Invalid SMS received"). [D]
- Body fields (readAcpSms field walk sub_a036d974): sequence of `[u8 len][len bytes]`; getField(buf, n)
  returns the nth field. [D]

### 4.2 First SMS — authentication key [D: procFirstSms 0xa0310d68]
- Key = **4 raw bytes at body start** of the stored first-SMS payload (obj+0x15c) (getter sub_a0344f78 —
  no length prefix is skipped); trace "AcpSmsClient::procFirstSms: authentication key = %s".
- Stored into coding **0x18E** (EEP 0x394, descriptor len 5) via AcpSmsClient::storeCodingParam (0xa033b790)
  with length argument 4.
- Wrapped in a coding session: startCodingSession (sub_a03d4f28, svc at obj+0x31c) / endCodingSession
  (sub_a03d4dcc); failure → "startCodingSession() failed; error=%d".

### 4.3 Second SMS — server/GPRS configuration [D: procSecondSms 0xa0310898]
Read from the combined buffer (obj+0x328) with getField(); stored via storeCodingParam (strings, max
0xFF) / storeCodingParam_2 (u16):

| field | length | content | trace (verbatim) | coding id |
|---|---|---|---|---|
| 1 | any ≠0 | server host name (str) | "received host name = %s" | 0x64 (str[256] @0x192) |
| 2 | must be 2 | server port (u16) | "received port number = %d" | 0x65 (u16 @0x292) |
| 3 | any ≠0 | GSM provider (str) | "received gsm provider = %s" | 0x196 |
| 4 | any ≠0 | APN (str) | "received apn = %s" | 0x61 (str[256] @0x49a) |
| 5 | any ≠0 | GPRS username (str) | "received gprs username = %s" | 0x62 (str[256] @0x59a) |
| 6 | any ≠0 | GPRS password (str) | "received gprs password = %s" | 0x63 (str[256] @0x69a) |
| 7 | must be 4 | first DNS (u32, printed dotted) | "received first DNS = %s" | 0x19A (str[256] @0x79a) |
| 8 | must be 4 | second DNS (u32, dotted) | "received second DNS = %s" | 0x19B (str[256] @0x89a) |

(DNS u32 → dotted string by sub_a036d9dc; port by sub_a036daa4 — byte order of the 2/4-byte values on the
wire: [?] assume little-endian.)

### 4.4 Activation / deactivation requests [D]
- `ActivationRequestMsg::isValid` (0xa02fbd80): total length ≥ 0x2A (42); declared VDE length must equal
  actual (sub_a03218e4 vs vtable+0x2c length); VDE parse non-zero (sub_a03218c4); a charset/format check
  (sub_a02fa754, bounds 0x80/0x30) must pass.
- **Deactivation flag = byte at msg+0xBC** (sub_a02fbd58) — non-zero ⇒ deactivation request.
- onMsgReceived (0xa02b3840): invalid → "AcpConnSetupSrv::onMsgReceived: invalid MSG received" + error
  reply; deact → procDeactReq path: requires activated TCU ("procDeactReq: TCU must be activated before"),
  allowed state ("deactivation not allowed"), key check ("received authentication key invalid"), replies
  "invalid deactivation SMS received"/"invalid deactivation MSG received" (sent via sub_a033d534 with
  type 0xf, ctrl 7).
- act → isRecGprsDataFormatOk (0xa0310fc8) → isRecAuthKeyOk (0xa0310f20: extracts the key field, prints
  8 bytes as hex — "AcpConnSetupSrv::isRecAuthKeyOk: received authKey: %s"; note: the decompiled function
  returns 1 unconditionally, the actual compare against stored coding 0x18E was not visible [?]) →
  isTcuActivated (0xa0311018, coding 0x1F1) → obj+0x58 = 1 → storeRecGprsData (0xa0311094) stores APN
  address / APN login / APN password / ip address / port number (traces "AcpConnSetupSrv::storeRecGprsData:
  received APN address = %s" etc.).
- setTcuActivated (0xa02b3644) writes coding (0x1F1 CODING_ID_TCU_ACTIVATED) — activation persists.

### 4.5 Fragment session handling [D]
- AcpSmsClient::onSmsReceived (0xa027c4a0): sessionId must equal obj+0x154, else "SMS with sesId=%d/seqNr=%d
  is outdated" + error reply. seqNr 0 → first SMS (onFirstSmsReceived 0xa02b33a8: appended to obj+0x160,
  flag obj+0x158; duplicate → clear fragments first). seqNr > 0 → fragment (onSecondSmsReceived 0xa02b3460:
  stored in map obj+0x308, payload after the 2-byte transport header; "too less memory!" on failure).
- Completion check sub_a02e0f9c → sub_a02e1120: procFirstSms; if combineRecSmsFragments (0xa03107b4) ≠ 0 →
  procSecondSms; clearRecSmsFragments (0xa02e1040); sessionId obj+0x154 = (id+1) & 0xFF; event posted to
  obj+0x320.

## 5 Timers / counters

| item | coding id | type | facts |
|---|---|---|---|
| WAITING_TIME_FOR_SMS | 0x14c | u8 | EEP 0x9f7; read by 0xa02e6a50: accepted range 1..120 (0x78); read failure or out-of-range ⇒ **0x78** with error "CODING_ID_WAITING_TIME_FOR_SMS: Read failed (%d)." (info) / "CODING_ID_WAITING_TIME_FOR_SMS: …" error trace; consumed by the power coding holder (obj+0xec). Unit: [?] (minutes most likely, 120 = 2 h window). |
| SMS timer machine | — | states 7/8/9 | 0xa025d924: state 7 + timer-expired event (0xfffffffe) → state 9, flag obj+0x12c = 1, "SMS timer expired."; IGN-ON events (payload 1) stop it → "IGN ON, Running, stop SMS timer" / "IGN ON, expired, stop SMS timer", "SMS timer inactive."; starting → "SMS timer started." with timeout from obj+0x138. Wiring of the 0x14c value into obj+0x138: [?]. This is the "modem stays SMS-reachable after ignition-off" window. |
| SMS_SENDING_TIMEOUT | 0x20d | u8 | readers: SVTApp block 0xa02f0d4c ("SVTApp: Read of SMS sending timeout failed (%d)!"), FOTA-region 0xa02c01d0, 0xa02ef5e0, 0xa028987c. Units/usage per consumer: [?] |
| MAX_SMS_RETRIES | 0x211 | u8 | same SVTApp block ("maximum SMS retry times") |
| ACP_REPLY_TIMEOUT | 0x212 | | same block ("Read of ACP reply timeout failed") |
| MAX_ACP_RETRIES | (same block) | | "Read of maximum ACP retry times failed" |
| SMS_MSG_STORAGE_FULL | event | | see §2.4; forwarded to observer at SmsSrv+0x218c; downstream reaction [?] |

## 6 Outbound SMS

- `BspSms::sendSmsMsg` (0xa0278694): builds PID **0x66** request: destination number (≤ 0x21 chars),
  payload (≤ 0x17c = 380 bytes) with format byte (sub_a02b0168), length u16, plus a second number
  (≤ 0x20 — SMSC/service center); "sendSmsMsg sucessful" trace; "Fail to send SMS(response_id=%d)"
  (0xa02e84f8) / "BspSms::pidResponse fail to send SMS(rqstId=%d)" on failure. [D]
- Senders found: AcpSmsClient::sendAuthMsg (0xa027c630 — reads coding items incl. 0x18E auth key, "wait
  for send result"), SVT tracking SMS (SvtApp, retries/timeouts §5), eCall SMS ("ECALL::smsSendStatus sms
  status %d" 0xa0255d8c; waitForAckSms registers for binary SMS), FOTA (reads 0x20d/0x211 in its region).
- Numbers: coding 0x200 ECALL_NUMBER / 0x201 BCALL_NUMBER / 0x202 SMS_NUMBER (str[21] each); readers
  0xa02a2190 (diag dump "SMS1  Number: %s"/"SMS2  Number: %s"), 0xa02b7a18, 0xa02c01d0, 0xa02ef5e0.
  Exact pairing consumer↔number for SVT/FOTA: [?] (SVTApp's SMS target is the most likely 0x202 user).

## 7 Replacement checklist (Chlorophyll)

1. Wake trigger: accept any inbound SMS whose payload starts with the exact ASCII bytes
   `NISSAN_EVIT_TELEMATICS_CENTER` (29 bytes, case-sensitive, no NUL needed, trailing content ignored).
   Sender number and SMS format do not matter for the stock logic — but the stock modem delivers it as
   binary-format SMS; the ESP32 replacement compares in software, so any format is fine. [D]
2. After the wake: connect to the provisioned server host/port, send the INIT/logon packet, execute the
   command response, close — as documented in protocol-server.md; the firmware-side trigger chain ends at
   the EvApp trigger flag (§3.2).
3. Implement an ignition-off "SMS reachability window" analogous to WAITING_TIME_FOR_SMS (stock 1..120,
   default 120; unit [?]) if SMS wake is kept.
4. Do NOT implement: VDE headers, sessionId/seqNr fragmentation, first/second provisioning SMS, act/deact
   requests, ACP-SMS replies, SVT/eCall/FOTA SMS senders, the 20-slot SMS history.
5. Deleting received wake SMSes is optional (stock leaves them to the modem stack).

## 8 Stock-TCU-only notes

- VDE identity header and validation (§4.1) — every ACP SMS is bound to VIN/SERIALNC/ICCID-class data.
- First SMS (4-byte auth key → coding 0x18E), second SMS (host/port/provider/APN/user/pass/DNS ×2) (§4.2/4.3).
- Activation/deactivation requests (msg+0xBC flag), TCU_ACTIVATED 0x1F1, storeRecGprsData (§4.4).
- Fragment sessions with sessionId/seqNr/moreBit and (id+1) mod 256 rollover (§4.5).
- ACP-SMS error replies ("Invalid SMS received", outdated-session notices).
- Outbound: SVT tracking SMS with SMS_SENDING_TIMEOUT/MAX_SMS_RETRIES, eCall SMS to 0x200/0x201, FOTA SMS.
- SmsSrv 20-slot SMS history, BspSms PID surface (list/read/delete/send, dumpPidSms 0xa04128f4).

## 9 Open items

1. Proof of how AcpConnSetupSrv instances receive event 0x6594 (own registration vs AcpSmsClient base
   class; inheritance is [I] from the shared init 0xa0249838 → 0xa0258964 + 0xa0258ed0 and the shared
   +0x58 flag cluster). If a pure AcpSmsClient (with VDE check) also sees the wake SMS, it would reject it
   ("invalid VDE") — harmless but noisy.
2. Chain EvApp trigger flag (+0x252, RAM 0xb02e7d8b) → PrioActivationSrv → ConnSrv TCP connect; the
   ~20–30 s command-response timeout is upstream documentation, not located in this dump yet.
3. Meaning/unit of WAITING_TIME_FOR_SMS (0x14c) and its wiring into the SMS-timer machine (0xa025d924);
   which event starts it (ACC-off path assumed).
4. Byte order of the u16 port / u32 DNS fields on the wire; auth-key compare in the activation path
   (isRecAuthKeyOk returns 1 unconditionally as decompiled).
5. VDE extended bitmap byte (0x80 branch) exact semantics; identity of the 0x88 (8 B numeric) and
   0x8A (10 B) fields (ICCID/IMSI/MSISDN?).
6. SMS storage (SM/ME) selection; behavior on storage-full beyond forwarding to the SmsSrv+0x218c observer.
7. Body grammar of the first SMS: 4 raw key bytes (as coded) — whether a length byte precedes them on the
   real wire is [?].
8. EvApp RAM flags 0xb000ff94 / 0xb02e7d89 semantics ("controlledVersion" / "permissionReceived").

## 10 Evidence index (function → role)

| address | name / role |
|---|---|
| 0xa02e7f6c | SmsSrv::onSmsEntryReceived — format split (text/binary), AcpSms copy, 20-slot history, client notify (event 0x6594) |
| 0xa02e8364 | SmsSrv::onSmsStatusChanged — STORAGE_READY/NEW_MSG/STORAGE_FULL forwarding |
| 0xa02842fc / 0xa0284398 / 0xa03149f0 | SmsSrv::registerClient / mask builder / mask match |
| 0xa02b09cc | event 0x6594 ctor (payload = AcpSms*) |
| 0xa02ba528 | SmsSrv takeEvent (states 6/7: entry-received / status-changed) |
| 0xa0258964 / 0xa0258ed0 / 0xa0249838 | AcpSmsClient init (SmsSrv mask 2, PrioActivation id 0xf) / state init / shared init behavior |
| 0xa0258dfc | AcpSmsClient takeEvent (0x6594/0x5913 → fragment logic) |
| 0xa027c4a0 / 0xa02b33a8 / 0xa02b3460 / 0xa03107b4 / 0xa02e1040 / 0xa02e1120 | onSmsReceived / onFirstSmsReceived / onSecondSmsReceived / combineRecSmsFragments / clearRecSmsFragments / complete-message processor |
| 0xa02b3294 / 0xa02fb580 | isValidSms / AcpSms::isVdeCorrect (VDE TLV validation) |
| 0xa03216b8 / 0xa0345300 / 0xa03453d8 / 0xa0321764 / 0xa02fb558 / 0xa02fb568 | TLV header size / TLV length / VDE total size / moreBit / seqNr / sessionId getters |
| 0xa0310d68 / 0xa0344f78 | procFirstSms / auth-key extractor (4 raw bytes at body start) |
| 0xa0310898 / 0xa034512c / 0xa0345184 / 0xa03450e0 / 0xa0344fac / 0xa0345094 / 0xa0345048 / 0xa0344ff8 / 0xa03451d8 / 0xa036d974 / 0xa036d9dc | procSecondSms + field extractors (host f1, port f2 u16, provider f3, APN f4, user f5, pass f6, DNS1 f7 u32, DNS2 f8 u32) / field walk / dotted-IP formatter |
| 0xa033b790 / 0xa033ba40 | AcpSmsClient::storeCodingParam (string / numeric) |
| 0xa02b3840 / 0xa02fbd80 / 0xa02fbd58 / 0xa02e1354 | onMsgReceived / ActivationRequestMsg::isValid / deact flag (msg+0xBC) / procDeactReq |
| 0xa02b3a68 | **AcpConnSetupSrv::onSmsReceived — wake trigger (strncmp 29 bytes, no sender check)** |
| 0xa0279210 / 0xa0279244 | wake-verdict event ctor (id 0x5916) |
| 0xa02b3c18 / 0xa02e1608 | AcpConnSetupSrv default dispatch / onShutdown |
| 0xa0310f20 / 0xa0310fc8 / 0xa0311018 / 0xa0311094 / 0xa02b3644 | isRecAuthKeyOk / isRecGprsDataFormatOk / isTcuActivated / storeRecGprsData / setTcuActivated |
| 0xa027c630 / 0xa027c34c | sendAuthMsg / onAcpMsgSendResult |
| 0xa02e6a50 | power-coding reader incl. WAITING_TIME_FOR_SMS (0x14c, default 0x78) |
| 0xa025d924 | SMS-timer state machine (7/8/9, "SMS timer started/expired", IGN ON stops) |
| 0xa026f5f0 (0xa026f60c block) | EvApp takeEvent + wake-SMS handler (0x5916 consumer, trigger flag +0x252) |
| 0xa02f86b8 | ECALL::waitForAckSms (binary SMS client) |
| 0xa0278694 / 0xa0184248 / 0xa03efeac / 0xa03fd448 / 0xa04128f4 | BspSms sendSmsMsg (PID 0x66) / deleteSmsMsg / pidResponse / copySmsEntry / dumpPidSms |
| 0xa033e848 / 0xa03f74ec / 0xa0315b2c / 0xa0405b98 / 0xa02bdae4 / 0xa02eb4b4 | PrioActivationSrv startRequest / getClientState / actionFinished / pwrClientRequest / registerClient / unregisterClient |
| 0xa02f0d4c | SVTApp coding block: 0x20d timeout, 0x211 retries, 0x212 reply timeout |

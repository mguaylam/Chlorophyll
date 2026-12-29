# Original TCU — server session (client behaviour)

How the stock TCU (SW 06.42R) talks to the telematics server over TCP: what makes it
connect, what it sends first, how it parses the server's command responses, which timers
and retry bounds apply, when it reports on its own, and where every byte of the outgoing
packets comes from. This is the client-side companion to [protocol-server.md](protocol-server.md)
(the wire contract, from the server's point of view) and [stock-tcu-platform.md](stock-tcu-platform.md)
(the platform it runs on). Configuration values named here live in the coding/NVM store —
see [stock-tcu-coding.md](stock-tcu-coding.md); the wake/SMS trigger side is in
[stock-tcu-power-wake.md](stock-tcu-power-wake.md) and [stock-tcu-sms.md](stock-tcu-sms.md).

> **Provenance.** Like [stock-tcu-platform.md](stock-tcu-platform.md): full-image static
> analysis of the public dump `nissan-leaf-tcu` → `firmware-06.42/`, done locally with the
> Zword decompiler and radare2. Markers: `[VERIFIED: decomp @0x…]` = read in decompiled
> code, `[VERIFIED: disasm @0x…]` = read in raw disassembly, `[VERIFIED: firmware strings]`
> = from the image's own debug strings, `[TO CONFIRM: …]` = interpretation, `[TBD]` =
> unknown. Addresses are function entries (SW 06.42R). No firmware bytes and no captures
> with personal identifiers are reproduced here.

**Summary.** The TCU is always the TCP client; the server only listens
`[VERIFIED: opencarwings code]`. Before anything is sent, the requesting application must
win a priority-manager request and GPRS must be available `[VERIFIED: decomp @0xA0294540]`.
The first packet after connect is a type-1 logon (INIT) carrying the vehicle identity, a
GPS placeholder and the PIN/password block `[VERIFIED: decomp @0xA02A5ED4]`. Every server
response is parsed by one dispatcher: only 8-byte type-2 command responses with **bit 7 set**
in byte 7 are executed; bit 7 clear is treated as an authentication failure
`[VERIFIED: disasm @0xA0270048]`. Commands are (destination, command) pairs: 0x28/0x01
charge status, 0x2B/0x02 charge request, 0x2C/0x03 A/C on, 0x2C/0x04 A/C off, 0x2D/0x2E
configuration, 0x27 common/logon `[VERIFIED: decomp @0xA0270048, @0xA02CAE08]`. The session
closes itself after 180 s without a send and then polls with a keepalive whose period is a
coding item in minutes `[VERIFIED: decomp @0xA03A9FA0, @0xA03675F4]`. Reporting is a
bounded schedule: a coding-defined interval while driving, and after ignition-off only for
a coding-defined window, then silence `[VERIFIED: decomp @0xA02945CC]`. Send failures allow
exactly two retries before a session reset `[VERIFIED: disasm @0xA02E30CC]`.

Related pages: [stock-tcu-platform.md](stock-tcu-platform.md) ·
[stock-tcu-coding.md](stock-tcu-coding.md) · [stock-tcu-power-wake.md](stock-tcu-power-wake.md) ·
[stock-tcu-ev-apps.md](stock-tcu-ev-apps.md) · [stock-tcu-sms.md](stock-tcu-sms.md) ·
[protocol-server.md](protocol-server.md) · [firmware-findings.md](firmware-findings.md).

## Connection triggers

Nothing connects "by itself". Applications (event-history reporter, EV command apps,
SMS/provisioning client) register with a priority manager (`PrioActivationSrv`) at startup —
the reporter uses priority 0x11 — and must win a `startRequest` before the connection
service dials `[VERIFIED: decomp @0xA0251F94, @0xA0294540]`. `isReadyToSend` then requires,
in order:

1. the connection service's *GPRS available* flag set, else it logs
   `AcpEvHisReporter::isReadyToSend: GPRS not available; wait for GPRS`
   `[VERIFIED: decomp @0xA0294540 — string]`;
2. a granted priority request (result 7 = granted); any other result logs
   `startRequest failed - error=%d; wait for msg from prio-mgmt` and waits
   `[VERIFIED: decomp @0xA0294540 — string]`. The full result-code table is `[TBD]`.

Trigger sources observed in the image:

| Trigger | Path | Evidence |
|---|---|---|
| Periodic report tick | reporter's own timer (see Reporting logic below) | `[VERIFIED: decomp @0xA02953D4]` |
| Ignition-off | reporter switches to its polled state; ignition transitions logged as `curIgnState=%d; newIgnState=%d` | `[VERIFIED: decomp @0xA02C5C20, @0xA02953D4]` |
| Remote command (wake SMS → connect) | wake SMS handling → activation client → priority request (SMS side: [stock-tcu-sms.md](stock-tcu-sms.md)) | the SMS is matched on its content `[VERIFIED: disasm @0xA02B3A68]`; chain from there to the connect `[TO CONFIRM: inference]` |
| Periodic wake from off mode | power manager budget (`POW_PERIODIC_WAKUP_TIME`, `POW_MAX_NAD_ACTIVATIONS`); it also defers to the connection service: `isNADAlwaysOnOK … false because of ConnSrv hold time` | `[VERIFIED: firmware strings]` — details in [stock-tcu-power-wake.md](stock-tcu-power-wake.md) |
| `TCU_ACTIVATED` coding gate | activation service writes coding 0x1F1 (`setTcuActivated: activated=%d`); whether 0x1F1 also gates ordinary connects is `[TBD]` | `[VERIFIED: decomp @0xA02B3644, @0xA0311018 — strings]` |

The connection service's own view of the network is event-driven. It logs, verbatim:
`ConnSrv: receive m_gsmCoverage %d`, `ConnSrv: receive GPRS connect failure, m_RetryCount %d`
(on which it sets its GPRS-failed flag), `ConnSrv: GPRS registered: %d`,
`ConnSrv: GPRS available: %d` `[VERIFIED: decomp @0xA027BD84 / @0xA0311EEC]`. On the
connect path it clears the failure flag (`ConnSrv: clear GPRS connect failure`), dials
(`Nwa::connect`), and on "NWA connected" opens the TCP socket to the coded host and port
(`ConnSrv::getHostName` / `ConnSrv::getPortNumber`; failures logged as
`getHostName: getCodingItem(%d) failed; error=%d`) `[VERIFIED: decomp @0xA031236C,
@0xA0311EB4, @0xA03D3CAC, @0xA03D3DCC]`. The APN comes from coding item 0x61
`[VERIFIED: decomp @0xA040510C]`; the full GPRS parameter set is in
[stock-tcu-coding.md](stock-tcu-coding.md). Dial/PPP support strings:
`Nwa::GprsConfig OK/FAILED`, `Nwa::StartIpRaw OK`, `Nwa::GPRS lost during call setup -
disconnect!`, and socket-level `BspSocket: connected successfully`,
`Socket connection failure: %d`, `NovSocket:GetHostByName FAILED`,
`check_socket_timeout_handler` `[VERIFIED: firmware strings]` — host names (DNS) are
supported, not just IP literals.

## Session exchange and response handling

Sending is a FIFO queue in the connection service: applications enqueue one message
(`sendNovMsg: clientId=%d`), and the queue is drained by serializing the head message and
writing it to the socket, one write pending at a time
`[VERIFIED: decomp @0xA03A9FA0, @0xA033CDB0, @0xA03678A8]`. Every enqueue (re)arms the
*session timer* with **180 000 ms**; after a disconnect the value is **10 000 ms**
`[VERIFIED: decomp @0xA03A9FA0, @0xA02E3190]`.

The received-data path delivers each server message to one registered application (fixed
client id 0x21) `[VERIFIED: disasm @0xA0311D44 — trace "ConnSrv::onSocketRead: clientId=%d"]`.
That application is the EV command dispatcher; its parser, in the "online" state:

| Step | Rule | Evidence |
|---|---|---|
| Copy first 8 bytes of the packet | header is inspected as one 8-byte unit | `[VERIFIED: decomp @0xA0270048]` |
| Message type | `byte[0] & 0x1F`; logged as `received message type: %d`; only 2, 4 and 6 are handled, anything else logs `message type not recognized` | `[VERIFIED: decomp @0xA0270048]` |
| Length | `(byte[2] << 8) | byte[3]` (big-endian); wrong lengths log `message length is invalid: %d` | `[VERIFIED: decomp @0xA0270048]` |
| **Bit-7 gate** (type 2) | `byte[7] >> 7` must be **1**; if it is 0 the parser logs `--------- EvApp: authentication result: NG` and no command runs | `[VERIFIED: disasm @0xA0270048 @0xA027014C–0xA02701A0]` |
| Destination | `byte[4]`; 0x27 logs `desination is common` (logon accepted); unknown values log `destination is unknown, ignore` | `[VERIFIED: decomp @0xA0270048]` |
| Command | `(byte[7] & 0x70) >> 4`; logged as `destination: %d, commnad: %d`, then dispatched | `[VERIFIED: disasm @0xA0270048 @0xA0270170]` |

**The bit-7 gate — three independent sources agree.**

1. Firmware: the parser stores `byte[7] >> 7` and takes the "command" branch only when it
   is 1; the zero branch prints the NG trace and stops
   `[VERIFIED: disasm @0xA0270048 @0xA027014C–0xA02701A0]`.
2. Upstream capture notes (`nissan-leaf-tcu`, `communication/GDC-command-packet.md`):
   byte 7 bit 7 described as MSB, "`0` triggers NG (auth failure)"; the confirmed command
   bytes are `0x90` (charge status), `0xA0` (charge request), `0xB0` (A/C on), `0xC0`
   (A/C stop) — i.e. MSB=1 with the command in bits 4–6; and "MSB = 1 in Byte 7 keeps the
   connection alive; MSB = 0 closes it (auth termination)"
   `[TO CONFIRM: upstream capture notes, 06.27-era unit]`.
3. OpenCARWINGS (`responses.py`): `create_gdc_response` documents "MSB 0=success", but
   every `create_*_response` wrapper passes `not success` into that parameter, and
   `tcuserver.py` sends the True variants for real commands and the False variant only for
   errors/no-command replies `[TO CONFIRM: opencarwings code]`.

Conclusion: **on the wire, bit 7 means "authenticated / command valid"**; OpenCARWINGS'
parameter name (`failure`) is misleading — its code path is nonetheless correct. The
Chlorophyll wire contract remains OpenCARWINGS unchanged. This repo's
`tools/carwings/protocol.py` used the same misleading name until 2026-12; it now
exposes the bit as `ServerResponse.accepted`.

Command dispatch after the gate `[VERIFIED: decomp @0xA02CAE08]`:

| Dest | Cmd | Firmware trace | Action |
|---|---|---|---|
| 0x2B | 0x02 | `--------- EvApp: charge request received` | notify charge app, start its flow |
| 0x28 | 0x01 | `--------- EvApp: charge status monitor received` | request charge-status report |
| 0x2C | 0x03 | `--------- EvApp: AC setting received` | notify A/C app |
| 0x2C | 0x04 | `--------- EvApp: AC stop received` | notify A/C app |
| other | — | `--------- EvApp: invalid command, send out ACP error` | negative result |
| — | — | (another app still busy) | `other app is running, wait` |

Type 4 messages: destination 0x2D is a *configuration change* whose payload must be
exactly **501 bytes**; `byte[7] >> 6` is the target (only target 3, "network operator
parameter", is accepted) and `(byte[7] >> 4) & 3` the carrier count (trace
`target: %d, numberOfCarrier: %d`). Destination 0x2E with length 8 is a configuration
read confirm. Type 6 destination 0x2D with length 8 is a configuration notification
`[VERIFIED: decomp @0xA0270048]`.

After accepting a command the dispatcher waits for the corresponding result ("RFC")
message; if that wait timer expires it logs `not receive RFC message and timeout`,
moves to its "disconnect connection if necessary" state and requests a disconnect
`[VERIFIED: decomp @0xA029D854]`. The wait duration is `[TBD]` (the arming code is in
unrecovered Thumb).

**Send failure handling.** The send gate, in order: not allowed to send → return;
disconnect already called → return; GPRS not failed → reset retry counter and return;
retries < **2** → increment and send; otherwise log `ConnSrv::send reset request` and post
a session-reset request `[VERIFIED: disasm @0xA02E30CC]`. On disconnect
(`ConnSrv::onNotConnected`) the flags are cleared, the retry counter reset, the session
timer set to 10 000 ms and the queued (unsent) messages are freed
`[VERIFIED: decomp @0xA02E3190]`. Per-write results are logged as
`onSocketWriteResult: result=%d` `[VERIFIED: decomp @0xA0311DC8]`.

## Timers, retries and keepalive

| Coding id | Name (firmware trace) | Unit | Rule | Where read |
|---|---|---|---|---|
| 0x190 | `GPRS_IDLE_TIMEOUT` — `ConnSrv: keep alive timeout=%d min` | minutes | ×60 000 → ms; period of the keepalive poll after the socket closes; a change cancels and restarts the poll | `[VERIFIED: decomp @0xA0259A30, @0xA03675F4, @0xA0367778]` |
| — | session timer | ms | 180 000 ms re-armed by every enqueue; 10 000 ms after disconnect; expiry notifies all apps "not connected" | `[VERIFIED: decomp @0xA03A9FA0, @0xA02E0DD8, @0xA033D114]` |
| — | send retries | count | max 2 after a GPRS failure, then session reset | `[VERIFIED: disasm @0xA02E30CC]` |
| 0x212 | `ACP_REPLY_TIMEOUT` — `ACP warning message reply timeout: %d` | seconds (×1000 → ms) | reply timeout of the SMS/ACP warning channel; max retries 0x223 (`maximum ACP retry times: %d`), SMS timeout 0x20D (`SMS sending timeout: %d`, ×1000 → ms), SMS retries 0x211 | `[VERIFIED: decomp @0xA02EF5E0]` |
| — | command result ("RFC") wait | ms `[TBD]` | expiry → disconnect request | `[VERIFIED: decomp @0xA029D854]` |
| — | TCP stack keepalive | lwIP defaults `[TBD]` | `tcp_keepalive` / `tcp_slowtmr: KEEPALIVE timeout. Aborting connection` | `[VERIFIED: firmware strings]` |

Keepalive mechanics: after the disconnecting state, if the keepalive interval is non-zero
the service enters a keepalive state and every interval posts a "send keepalive request"
event; the keepalive object logs `AcpKeepAlive request received before result for previous
message!` if one is still outstanding, then `AcpKeepAlive send OK!` / `AcpKeepAlive send
FAILED!`; the reply is validated against the vehicle descriptor (`AcpKeepAliveReply:
invalid VD, error %d` / `AcpKeepAliveReply received`)
`[VERIFIED: decomp @0xA03675F4, @0xA0367778, @0xA0258FA0, @0xA0258F08, @0xA027C8BC — strings]`.
The exact bytes of the keepalive request/reply are `[TBD]`. Because the poll runs while the
socket is down, each tick effectively produces a fresh connect + logon cycle — a
replacement that simply re-connects and sends a logon every `GPRS_IDLE_TIMEOUT` minutes is
behaviour-equivalent `[TO CONFIRM: inference — keepalive message not isolated]`.

## Reporting logic (AcpEvHisReporter)

Coding inputs, read on startup and on every coding change
`[VERIFIED: decomp @0xA02947E0 — error traces name the coding ids]`:

| Coding id | Firmware trace | Unit | Stored as |
|---|---|---|---|
| 0x14A | `perWakeupTime=%d` | minutes | ×60 → seconds |
| 0x186 | `repIntervalFactIgnOff=%d` | count | 16-bit factor |
| 0x193 | `repIntervalIgnOn=%d` | seconds | ×1000 → milliseconds (tick timer period) |
| 0x188 | `repTimeoutFact=%d` | factor | 16-bit factor |

`isTimeToSend` decision, in order `[VERIFIED: decomp @0xA02945CC]`:

1. log `periodic tick timer = %d; report interval factor = %d` (elapsed tick, 0x186);
2. factor 0 → `no - report interval factor <= 0`;
3. `tick % factor != 0` → `no - report interval factor not reached` — i.e. it sends only on
   every factor-th tick (the test is on the division's remainder, in r1)
   `[VERIFIED: disasm @0xA0294608]`;
4. if either the current or the last-ignition-off timestamp is invalid →
   `yes - even if at least one date is invalid` → send;
5. else send only while `now − lastIgnOffTime ≤ perWakeupTime × repTimeoutFact` seconds
   (logs `time_diff (sec) = %d, timeout (sec) = %d`); past that window:
   `no - timeout` — **reporting stops for the parked car** (battery protection).

Sending walks the event-history record buffer oldest-first, one record per send
(`getOldestEventLog() failed; retVal=%d` on failure); `onEventSent: numberOfSentEvents=%d`
counts the sends of a session and chains the next record; `onSendOk` / `onSendFailed` /
`onSendStopped` all release the priority request with the same result code, so a failed
record stays queued for the next session `[VERIFIED: decomp @0xA02C5D3C, @0xA02C5BE8,
@0xA02C5CBC, @0xA02C5C7C, @0xA02C5CFC]`. What is sent here is the *event history*; the
live telemetry / command-result packets are built by the EV applications — see
[stock-tcu-ev-apps.md](stock-tcu-ev-apps.md). Numeric defaults of all four coding items
come from the factory template (update 2026-12): 0x14A = 65535 min, 0x186 = 4, 0x193 = 300 s,
0x188 = 28 — a 5-minute tick, a send every 4th tick and a parked window that effectively
never expires; see [stock-tcu-coding.md](stock-tcu-coding.md) §6
`[VERIFIED: bytes — factory template]`.

## Packet fields and their sources (INIT / DATA / CONFIG)

Header, identical for all TCU→server types `[VERIFIED: decomp @0xA02D2128]`:

| Offset | Size | Content |
|---|---|---|
| 0 | 1 | message type: 1 logon, 3 data, 5 configuration |
| 1 | 1 | vehicle descriptor = `(flag << 7) | (model << 4) | base` — AZE0 encodes **0x92** |
| 2–3 | 2 | payload length, big-endian |

Block order and total length: header + vehicle descriptor + destination + source + time
stamp + navi position + authentication; data packets additionally append mileage,
application info and the EV block `[VERIFIED: decomp @0xA02D1DE0 — per-block traces
"add vehicle descriptor / destination / source / time stamp / navi position /
authentication"]`. The logon serializer fills exactly header, source, time stamp, navi
position, authentication `[VERIFIED: decomp @0xA02A5ED4]`; the data serializer adds
mileage, application info and the EV block `[VERIFIED: decomp @0xA02A6054]`.

| Block | Layout | Source of the values | Evidence |
|---|---|---|---|
| Vehicle descriptor (identity) | ~96 bytes: vehicle codes, VIN (17), TCU ID (12), MSN (15), unit ID (12), ICCID (20), SW version (9), NUL-padded ASCII | EEP user-collation area (VIN, navi ID, DCM ID prefix, ECU serial, SIM ID, MSN — dealer-provisioned) + modem-served IMEI/IMSI; `VIN DTC OK, VIN OK` / `NO VIN` checks | layout `[VERIFIED: opencarwings code]`; sources `[VERIFIED: firmware strings + decomp @0xA04335A8 (IMEI), @0xA043344C (IMSI)]`; per-field copy `[TBD]` |
| Destination / source | short fixed blocks; source is one byte | message builder fields | `[VERIFIED: decomp @0xA02D2104 — "add destination: %d"]` |
| Time stamp | `[len][4 packed bytes]` packed from six time fields | clock source (TCU RTC vs navi time) `[TBD]`; navi time is validated elsewhere (`Invalid time value…`) | `[VERIFIED: decomp @0xA02D0F5C — packing: p0=(b5<<2)\|((b3&0xC)>>2), p1=(b3<<6)\|(b0<<1)\|((b1&0x10)>>4), p2=(b1<<4)\|((b2&0x3C)>>2), p3=b4\|(b2<<6)]`; not read by OpenCARWINGS |
| Navi position | `[len][flags][lat deg][lat min][lat sec×100 BE u16][lon …]` (10 bytes) | GPS: internal modem GPS or navi feed — see [firmware-findings.md](firmware-findings.md) | `[VERIFIED: decomp @0xA02D10BC]` |
| Authentication | `[0x20][len][0x50][PIN 16][0x50][PWD 16]` | user id / password codings (see Authentication) | `[VERIFIED: decomp @0xA02D1394 — traces "PIN data: %s", "PWD data: %s"]` |
| Application info | `[body type][flags][length][payload]` — body type = OpenCARWINGS byte 100 (0x27 logon, 0x28 charge status, 0x29 charge reminder, 0x2A remote stop, 0x2B charge result, 0x2C A/C result, 0x2E config read, 0x2F battery heat) | message builder | `[VERIFIED: decomp @0xA02D1794 — traces "1/2/3: 0x%02x"]` |
| EV block | `[0x0D][13 bytes]` bit-packed telemetry (SOC, GIDs, SOH, plug/charge/A/C/ignition, ranges, heater) | EV-CAN signal store via the EV apps | `[VERIFIED: decomp @0xA02D1900]` — bit layout in [stock-tcu-ev-apps.md](stock-tcu-ev-apps.md) §4; divergence note below |

Reconciling the logon layout with the one real upstream capture
(`nissan-leaf-tcu`, `communication/GDC-response-captures.md`, type-1 logon from a **06.27
ZE0** unit): byte 100 is `0x27` followed by `00 04` and sixteen `FF` bytes, then the
`20 22 50 … 50 …` authentication block `[TO CONFIRM: upstream capture 06.27]`. The
`27 00 04` triplet matches the application-info encoder (body type, flags, length); the
sixteen `FF` are the no-fix GPS fill. The 06.42R decompilation shows the logon serializer
*not* calling the application-info filler `[VERIFIED: decomp @0xA02A5ED4]`, while the
capture shows the triplet present on the wire. Both facts stand as stated; the difference
is `[TBD: capture from a 06.42R unit]` — it may be a firmware-version difference or a
second, unexamined logon serializer.

## CONFIG packet

The type-5 configuration packet is a dump of the connection provisioning. Its serializer
fills header, source, a *config result* block (`[len][flags]`) and a *carrier parameter*
block, and — unlike logon/data — **no authentication block**
`[VERIFIED: decomp @0xA02A6368, @0xA02D2AC8, @0xA02D2BC4]`, which is why the server can
skip the auth check for type 5 `[VERIFIED: opencarwings code]`. The carrier-parameter block
opens with the same `[0x20][len]` extended header as the authentication block, a flags byte
carrying the carrier count, then per-carrier tagged records: `[0x60][0x20][32-byte field]`,
`[0x60][0x30][48-byte field]`, `[0x61][0x00][128-byte field]`, repeated per parameter
`[VERIFIED: decomp @0xA02D2BC4]`. The parameters are the provisioned values — APN (coding
0x61, ≤ 48 chars), user id (0x62, ≤ 32), password (0x63), DNS1/DNS2, server name — with
exactly those length limits enforced when they are written
(`apn length too long: %d`, `dns1 too long: %d`, `server name too long: %d`)
`[VERIFIED: decomp @0xA03E7610, @0xA02C9A24 — strings]`. A record-by-record field map and
the send trigger (config request vs config change) are `[TBD]` — only a capture settles the
byte-for-byte layout (the server side documents 597 bytes, `[VERIFIED: opencarwings code]`).

## Authentication

Two layers exist; only the first is required.

1. **In-message PIN/PWD block** (every logon/data packet): `[0x20][0x22][0x50][PIN 16
   bytes][0x50][PWD 16 bytes]`. The 0x20/0x22 pair is a two-byte extended length (content
   length 34), the 0x50s are field tags — OpenCARWINGS ignores these framing bytes and
   reads the two 15–16-byte fields `[VERIFIED: decomp @0xA02D1394; framing ignored per
   opencarwings parser]`. The values come from the user-id and password codings (0x62 /
   0x63) provisioned by the dealer or the activation SMS; the provisioning path stores
   `received APN login = %s` / `received APN password = %s` and an authentication key
   (`procFirstSms: authentication key = %s`) `[VERIFIED: decomp @0xA0311094,
   @0xA02B3840, @0xA0310F20 — strings]`; the exact copy into the message fields is
   `[TBD]`.
   **Password transform:** OpenCARWINGS verifies `CRC-32(password + b"evtelematics")`
   rendered as 8 uppercase hex characters (reflected polynomial 0xEDB88320, init
   0xFFFFFFFF, final XOR) `[VERIFIED: opencarwings code + test]`. The string
   `evtelematics` is **absent** from the TCU firmware. The firmware does hold a standard
   CRC-32 table `[VERIFIED: bytes @0xA0539498, 256 entries]`, but the only direct call
   chain found to it starts in the e-call message builder `[VERIFIED: disasm @0xA036CAD0 ←
   0xA036CB30 ← ECALL::assembleEcallData @0xA031D16C]`, not in the login path. So the TCU
   most likely transmits the provisioned password field verbatim, and for OpenCARWINGS
   interop the provisioned value must already *be* the 8-hex hash `[TO CONFIRM: inference]`.
   Upstream says the same: the navi head unit hashes, the TCU stores the result.
2. **Optional per-message HMAC** (`isAuthOK`): stage 1 derives a 32-byte session key from a
   20-byte auth key and a 14-byte server/client nonce block (constant 0x7DA mixed in);
   stage 2 compares the first 8 bytes of a keyed hash over the message. It is feature
   gated: `The feature to check authentication key is disabled`,
   `Get/Set Authentication Key is not supported in this build!`,
   `isAuthOK: No authentication key in ACP message`
   `[VERIFIED: decomp @0xA02ECE70 + firmware strings — summarised in
   firmware-findings.md]`. OpenCARWINGS never enforces it; the replacement does not need it.

## Deviations from OpenCARWINGS

| # | Item | Stock TCU | OpenCARWINGS | Consequence |
|---|---|---|---|---|
| 1 | Response bit 7 | 1 = command valid; 0 → NG, ignored `[VERIFIED: disasm @0xA0270048]` | parameter *named* "failure" but code always sends bit 7 = 1 for real commands `[TO CONFIRM: opencarwings code]` | none on the wire; naming trap only — see the three-source note above |
| 2 | Auth block framing | sends the `20 22 50 … 50 …` tag bytes `[VERIFIED: decomp @0xA02D1394]` | parser skips them; server *emits* zeros there | none |
| 3 | Logon byte 100 | decomp shows no application-info fill in the logon serializer `[VERIFIED: decomp @0xA02A5ED4]` | expects body type at byte 100; the 06.27 capture shows `27 00 04` there `[TO CONFIRM: upstream capture 06.27]` | `[TBD: capture from a 06.42R unit]` |
| 4 | EV block packing | 13 data bytes; GIDs and SOC are 10-bit fields spanning two bytes each `[VERIFIED: disasm @0xA02D1900 — layout in stock-tcu-ev-apps.md §4]` | same GID field; reads SOC as 11 bits, the last one being an A/C-voltage bit | low — bit positions known, see stock-tcu-ev-apps.md §5 |
| 5 | Keepalive | dedicated keepalive request/reply with vehicle-descriptor check `[VERIFIED: decomp @0xA027C8BC]` | no keepalive endpoint; plain TCP | replacement should poll (logon) instead |
| 6 | Password field | transmits provisioned coding verbatim (suffix string absent; CRC-32 only reached from e-call code) `[VERIFIED: bytes + disasm @0xA036CAD0]` | verifies CRC-32 of password + suffix | provision the hash, not the plaintext |

## What the replacement must implement

- [ ] TCP client to the provisioned host:port (55230 for OpenCARWINGS), DNS by name
      supported `[VERIFIED: opencarwings code + firmware strings]`.
- [ ] On connect, send the logon packet: header `01 92 <len:BE u16>`, identity block,
      GPS block, application-info triplet `27 00 04`, auth block
      `20 22 50 <user> 50 <pwdhash>` `[VERIFIED: decomp @0xA02A5ED4, @0xA02D1394]`.
- [ ] Execute a server command only when byte 7 bit 7 = 1; ignore otherwise
      `[VERIFIED: disasm @0xA0270048]`.
- [ ] Parse 8-byte type-2 responses `02 00 <len> <dest> 02 00 <cmd|bit7|cmd<<4>` and act on
      (0x28,0x01), (0x2B,0x02), (0x2C,0x03), (0x2C,0x04); treat dest 0x27 as logon OK
      `[VERIFIED: decomp @0xA0270048]`.
- [ ] Reply with type-3 data packets, body type per command (0x28/0x29/0x2A/0x2B/0x2C/0x2F),
      EV bitfield per [stock-tcu-ev-apps.md](stock-tcu-ev-apps.md) §4
      `[VERIFIED: decomp @0xA02A6054, @0xA02D1900]`.
- [ ] Handle type-4/6 configuration messages (501-byte change, target 3; 8-byte confirm and
      notification) `[VERIFIED: decomp @0xA0270048]`.
- [ ] Periodic reporting: interval coding 0x193 (seconds) while driving; ignition-off
      factor 0x186 against the tick; stop after 0x14A × 60 × 0x188 seconds parked
      `[VERIFIED: decomp @0xA02945CC, @0xA02947E0]`.
- [ ] Poll (logon) every `GPRS_IDLE_TIMEOUT` (0x190, minutes) while idle; close after
      180 s without a send, 10 s grace after a disconnect
      `[VERIFIED: decomp @0xA0367778, @0xA03A9FA0, @0xA02E3190]`.
- [ ] Retry a send at most twice on GPRS failure, then reset the session; on command-result
      timeout, disconnect `[VERIFIED: disasm @0xA02E30CC, decomp @0xA029D854]`.
- [ ] Provision the password field as `format(crc32(password + b"evtelematics"), "08X")`
      for OpenCARWINGS, or match the backend's convention
      `[TO CONFIRM: opencarwings code]`.
- [ ] No HMAC/session-key layer needed `[VERIFIED: decomp @0xA02ECE70 — feature-gated]`.

## Open items (what only a capture can settle)

- Keepalive request/reply wire bytes `[TBD]`.
- The logon byte-100 question on a 06.42R unit (deviation 3) `[TBD]`.
- EV-block bit positions (deviation 4): resolved (update 2026-12), see
  [stock-tcu-ev-apps.md](stock-tcu-ev-apps.md) §4.
- CONFIG packet record-by-record field map, 597-byte total layout, send trigger `[TBD]`.
- Identity-block writer: which EEP field feeds VIN / TCU ID / MSN / unit ID / ICCID / SW
  version, and their padding `[TBD]` (EEP layout: [stock-tcu-coding.md](stock-tcu-coding.md)).
- Time-stamp block: meaning of the six packed source bytes; RTC vs navi clock `[TBD]`.
- "RFC" command-result wait duration `[TBD]`.
- Whether the wake SMS is filtered by content: resolved (update 2026-12), yes, by an exact
  29-byte prefix — see [stock-tcu-sms.md](stock-tcu-sms.md).
- Priority-manager result codes beyond 7 = granted `[TBD]`.
- Whether the 0xEDB88320 table feeds any CRC-32 in the application code: resolved (update
  2026-12), yes, for the e-call message; no use found in the login path.

## Evidence index (function → role)

| Address | Role |
|---|---|
| 0xA0251F94 | reporter init: registers with the priority manager (priority 0x11) |
| 0xA0294540 | `isReadyToSend`: GPRS-available flag + priority request gate |
| 0xA02945CC | `isTimeToSend`: tick % factor rule, ignition-off window |
| 0xA02947E0 | reads report codings 0x14A/0x186/0x193/0x188, unit conversions |
| 0xA02953D4 | reporter state handler: arms tick timer (0x193 × 1000 ms), ignition events |
| 0xA02C5D3C | send oldest event-history record, arm result wait |
| 0xA02C5BE8 / 0xA02C5CBC / 0xA02C5C7C / 0xA02C5CFC | record sent / send OK / send failed / send stopped |
| 0xA02C5C20 | ignition state tracking |
| 0xA0311D44 | socket read → deliver to registered application (client id 0x21) |
| 0xA0311DC8 | socket write result |
| 0xA02E30CC | send gate: flags, 2 retries, session reset request |
| 0xA02E3190 | disconnect: clear flags, 10 s session value, free queue |
| 0xA03A9FA0 | enqueue message, arm 180 s session value |
| 0xA033CDB0 | dequeue head, serialize, socket write |
| 0xA033CA20 | connection-state change notifier to all applications |
| 0xA02E0DD8 / 0xA03675A0 | connected-state entry: notify, arm session timer |
| 0xA033D114 / 0xA02B3054 | session timer expiry → disconnected |
| 0xA03675F4 | disconnecting → keepalive state (interval from coding 0x190) |
| 0xA0367778 / 0xA02E0E84 | keepalive tick → post keepalive request, re-arm |
| 0xA03676E8 | keepalive coding changed → restart |
| 0xA0259A30 | read coding 0x190, log `keep alive timeout=%d min` |
| 0xA027C080 / 0xA03121E8 | connect states: clear GPRS failure, dial |
| 0xA0311EB4 | open socket to coded host/port |
| 0xA033D388 | socket open |
| 0xA03678A8 | socket write (one write pending) |
| 0xA031236C / 0xA033CE90 | socket up/down event handling |
| 0xA027BD84 / 0xA0311EEC | GPRS/coverage/read event handlers |
| 0xA03127E4 | dial (NWA connect) |
| 0xA040510C | read APN coding 0x61 |
| 0xA0258FA0 / 0xA0258F08 / 0xA027C89C / 0xA027C8BC | keepalive request FSM / reply FSM / send result / vehicle-descriptor check |
| 0xA0270048 | server-packet parser (types 2/4/6, bit-7 gate, dest/command) |
| 0xA02CAE08 | command dispatch (charge status/request, A/C on/off) |
| 0xA029D854 | command-result wait timeout → disconnect |
| 0xA02A5ED4 | logon serializer |
| 0xA02A6054 | data serializer |
| 0xA02A6368 | configuration (type 5) serializer — no auth block |
| 0xA02D1DE0 | message length calculation (block order) |
| 0xA02D2128 | header (type, vehicle descriptor 0x92, BE length) |
| 0xA02D2104 | source block |
| 0xA02D0F5C | time-stamp block |
| 0xA02D10BC | navi-position (GPS) block |
| 0xA02D1394 | authentication block (`20 22 50 … 50 …`) |
| 0xA02D1794 | application-info block (body type + flags + length) |
| 0xA02D2AC8 | config-result block |
| 0xA02D2BC4 | carrier-parameter block (TLV records) |
| 0xA02D1900 | EV telemetry block |
| 0xA02D15EC | mileage block |
| 0xA02ECE70 | optional per-message HMAC check |
| 0xA02B3644 / 0xA0311018 | write / read `TCU_ACTIVATED` coding 0x1F1 |
| 0xA0311094 | store GPRS provisioning received from the server |
| 0xA02B3840 / 0xA02E1354 | provisioning message handling / deactivation request |
| 0xA0310F20 / 0xA0310FC8 | validate received authentication key / GPRS data |
| 0xA04335A8 / 0xA043344C | IMEI / IMSI getters (modem-served) |
| 0xA02EF5E0 | warning-channel codings 0x20D/0x211/0x212/0x223 |
| 0xA03D3CAC / 0xA03D3DCC | server host name / port from coding 0x64/0x65 |

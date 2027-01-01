# ACP / CARWINGS(GDC) client session — Nissan Leaf TCU SW 06.42R

Targeted reading of the TCU-side client session (ConnSrv, AcpConnSetupSrv, AcpEvHisReporter,
AcpMsg, NovSocket, NovMsgBuffer, BufferData, NetworkAccessSrv/Nwa, SessionID, AcpKeepAlive*).
Evidence markers: [D] read directly in pseudocode/disassembly (address given), [I] inferred,
[?] not determined. Coding values are read from NVM at runtime — no numeric default is
invented anywhere in this document.

## 1 Summary

- The TCU is the TCP client; the server only listens (OpenCARWINGS: port 55230). The TCU's
  host and port are **coding items read at runtime**: `ConnSrv::getHostName` 0xa03d3cac /
  `ConnSrv::getPortNumber` 0xa03d3dcc (traces `ConnSrv::getHostName: getCodingItem(%d)
  failed; error=%d`) [D]; per the coding table the host is a 256-byte string (id 0x64) and
  the port a u16 (id 0x65) [D: NOTES §7]; runtime defaults [?].
- Packet = one AcpMsg per TCP write. TCU→server types: 1 INIT (logon/poll), 3 DATA
  (telemetry/report), 5 CONFIG (config dump). Server→TCU types parsed by the TCU: 2 command
  response, 4 config request/change/confirm, 6 config notification [D: EvApp parser
  0xa0270048].
- Header [D: `AcpMsg::fillHeader` 0xa02d2128]: `[0]=type`, `[1]=(flag<<7)|(model<<4)|base`
  (AZE0 = 0x92), `[2..3]=payload length big-endian`.
- The server response command byte bit7 must be **1** for the TCU to execute a command;
  bit7==0 is logged `--------- EvApp: authentication result: NG` and ignored
  [D: 0xa027014c–0xa02701a0]. Commands: (dest,cmd) = (0x28,1) charge status monitor,
  (0x2B,2) charge request, (0x2C,3) A/C on, (0x2C,4) A/C off, dest 0x27 = common/logon OK,
  0x2D config change (501 B), 0x2E config confirm, 0x2D type-6 config notification [D].
- Session timers: session timer 180000 ms (re-armed by every `ConnSrv::sendNovMsg`), 10000 ms
  after a disconnect; keepalive request every GPRS_IDLE_TIMEOUT (coding 0x190, minutes) after
  the socket closes [D].
- Reporting: periodic event-history pushes governed by coding 0x193 (ign-on interval, s),
  0x186 (ign-off interval factor), 0x188 (timeout factor), 0x14A (periodic wakeup, min);
  bounded park window then silence [D].
- Auth: 16-byte PIN + 16-byte PWD block in every INIT/DATA; password hash = CRC-32 style
  8-hex value per OpenCARWINGS (`password + "evtelematics"`, poly 0xEDB88320) — the suffix
  string is NOT in the TCU firmware, see §8. The optional per-message HMAC (`isAuthOK`
  0xa02ece70) is feature-gated and not needed for a basic session [D/I].

## 2 Triggers (what asks ConnSrv to connect)

Rhapsody framework: clients register with `PrioActivationSrv` (priority-managed activation).
AcpEvHisReporter registers with priority **0x11** (`AcpEvHisReporter: PrioActivationSrv::
registerClient failed; error=%d` on failure) [D: 0xa0251f94]; AcpSmsClient and
AcpWarningReporter use the same pattern [D: strings]. Before sending, a client must pass
`isReadyToSend` [D: 0xa0294540]:

- if `*(svc+0x54)` (GPRS-available byte) == 0 → info
  `AcpEvHisReporter::isReadyToSend: GPRS not available; wait for GPRS`, not ready;
- `PrioActivationSrv::startRequest(..., 0x11)` → result 7 = granted (ready); else warn
  `AcpEvHisReporter::isReadyToSend: startRequest failed - error=%d; wait for msg from
  prio-mgmt`. (PrioActivationSrv result-code table: [?];
  `PrioActivationSrv.startRequest() finished with response: %2d (%s)` exists [D: string].)

**AcpEvHisReporter trigger paths** [D: state handler 0xa02953d4]:

1. Periodic tick: timer armed with `repIntervalIgnOn` (coding 0x193 × 1000 → **ms**,
   reporter+0x7C); expiry posts tick event 0x1775 carrying the elapsed value; no timer if
   the interval is 0 [D].
2. Ignition-off event (0xFFFFFFFF) when the ignition state (+0x5C, maintained by
   `onIgnitionState` 0xa02c5c20, trace `curIgnState=%d; newIgnState=%d`) is 0 → polling state.
3. Ignition-on event → back to the periodic-timer state [D: 0xa02953d4 third branch].

`isTimeToSend(tick)` [D: 0xa02945cc; division helper 0xa0247dac: quotient r0, remainder r1; the remainder is tested]:

| step | condition | trace | result |
|---|---|---|---|
| 1 | always | `isTimeToSend: periodic tick timer = %d; report interval factor = %d` (tick, factor+0x7A) | — |
| 2 | factor == 0 | `no - report interval factor <= 0` | no send |
| 3 | tick % factor != 0 | `no - report interval factor not reached` | no send |
| 4 | now or last-ign-off date invalid | `yes - even if at least one date is invalid` | **send** |
| 5 | timeout(+0x80) >= now − lastIgnOff | prints `time_diff (sec) = %d, timeout (sec) = %d` | **send** |
| 6 | else | `no - timeout` | no send |

timeout(+0x80) = perWakeupTime_sec × repTimeoutFact; perWakeupTime = coding 0x14A (min,
×60 → s), repTimeoutFact = coding 0x188 [D: 0xa02947e0]. After ignition-off the TCU reports
only inside that window (battery protection), then stops.

**What is sent**: event-history records from a RecordBuffer, oldest first, one per send
[`onWaitForSendResult` 0xa02c5d3c: `getOldestEventLog() failed; retVal=%d`]. Completion:
`onSendOk`/`onSendFailed`/`onSendStopped` (0xa02c5cbc/0xa02c5c7c/0xa02c5cfc) all set state
+0x78 = 3 and release the prio request with result 1; `onEventSent` 0xa02c5be8 increments
`numberOfSentEvents` (+0x70, trace `onEventSent: numberOfSentEvents=%d`) and chains the next
record. The current-EV-status DATA packet (RFN messages) is sent by the Ev* apps
(`--------- EvApp: Construct RFN message` / `Send RFN message` / `result of sending RFN: %d`)
[D: strings].

**Remote wake**: server wakes the TCU by SMS (`NISSAN_EVIT_TELEMATICS_CENTER` per
OpenCARWINGS); SMS-content filtering: [?] (SMS module outside this scope). Wake → connect
goes through the prio/activation clients [I]. PowerManagementSrv gates modem-on time with
coding budgets (`POW_NAD_ALWAYS_ON_MAX_TIME`, `POW_MAX_NAD_ACTIVATIONS`,
`POW_PERIODIC_WAKUP_TIME`) and logs `isNADAlwaysOnOK in PowerManagementSrv: false because of
ConnSrv hold time` [D: string 0xa04fbb5c].

**GPRS events consumed by ConnSrv** (state handlers 0xa027bd84 / 0xa0311eec) [D]:

| event id | meaning | trace | effect |
|---|---|---|---|
| 0x4 | GSM coverage | `ConnSrv: receive m_gsmCoverage %d` | store +0x9C |
| 0x1131 | GPRS connect failure | `ConnSrv: receive GPRS connect failure, m_RetryCount %d` | m_GprsFailed(+0x75)=1 |
| 0x10 | GPRS registered | `ConnSrv: GPRS registered: %d` | store +0x76 |
| 0x2 | GPRS available | `ConnSrv: GPRS available: %d` | store +0x74 |
| 0x56B9 | unresolved | — | vtable+0x90 call |

**Connect sequence** (ConnSrv region 1): `ConnSrv::x_2/x_4` (0xa027c080 / 0xa03121e8) log
`ConnSrv: clear GPRS connect failure`, clear m_GprsFailed, dial via `Nwa::connect`
(0xa03127e4, trace `Nwa::connect`); NWA state 3 → event 0x2FAF, state 9 → 0x2FAB [D].
0x2FAB → open socket: `sub_a0311eb4` = getHostName + getPortNumber → `NovSocket::open`
(trace `NovSocket::open: entered`) [D]. Dial support traces: `Nwa::GprsConfig OK/FAILED`,
`Nwa::StartIpRaw OK`, `Nwa::GPRS lost during call setup - disconnect!`,
`Nwa::getApn: getCodingItem(%d) failed; error=%d` — APN from coding **0x61** [D: 0xa040510c].
Socket events [D: 0xa031236c / 0xa033ce90]: 0x2FAE (connected; payload byte →
m_RetryNeeded+0x88), 0x2FC1 / 0x2FAC (failed/closed → `sub_a03674fc`, state 9), 0x2FAF
(read → onSocketRead). Socket layer: `BspSocket: connected successfully`,
`Socket connection failure: %d`, `NovSocket:Connect successfull/FAILED`, `Socket open
failed`, `NovSocket:GetHostByName FAILED`, `check_socket_timeout_handler` [D: strings].

**TCU_ACTIVATED gating**: coding 0x1F1 u8; `AcpConnSetupSrv::setTcuActivated` 0xa02b3644
writes it (`activated=%d`, `item has been stored`) [D]. `isTcuActivated` 0xa0311018 reads it
in the provisioning MSG path (`TCU must be activated before` if 0) [D: 0xa02b3840]. Where
0x1F1 gates ordinary connects: [?] (`TCU_ACTIVATED: %d` trace at 0xa02e73ac).

**Provisioning (AcpConnSetupSrv)** [D: 0xa02b3840 `onMsgReceived`]: parses the received MSG
(`MSG received`; invalid → `invalid MSG received` + SMS reply; wrong control byte →
`received MSG ignored - invalid control byte`); for an activation request checks
`isRecGprsDataFormatOk` 0xa0310fc8 → `isRecAuthKeyOk` 0xa0310f20 (`received authKey: %s`) →
`isTcuActivated` 0xa0311018 (`TCU must be activated before`); stores GPRS data via
`storeRecGprsData` 0xa0311094 (`received APN address/login/password/ip address/port number =
%s/%d`) and answers by SMS. First-SMS auth key: `AcpSmsClient::procFirstSms: authentication
key = %s` [D: string 0xa0310e0c]. Deactivation: `procDeactReq` 0xa02e1354
(`deactivation request received`, `TCU must be activated before`, `deactivation not
allowed`, `invalid deactivation SMS received`). The replacement TCU can skip this dance and
hardcode its own server [I: repo docs].

## 3 Session sequence and response handling

**Connect → first packet.** After NovSocket opens, `ConnSrv::sendNextQueuedMsg` 0xa033cdb0
dequeues the first queued NovMsg, serializes (vtable+0x3C), takes length (vtable+0x10) and
data (vtable+0x28), writes via `NovSocket::write` 0xa03678a8 (only if socket state +0x40==5
and no write pending; trace `NovSocket::write: data=0x%0x, len=%d`), then notifies
conn-state change (`sub_a033ca20`) [D]. Messages are queued by `ConnSrv::sendNovMsg`
0xa03a9fa0 (trace `ConnSrv::sendNovMsg: clientId=%d`; FIFO at +0x94/+0x98, count +0x90;
sets session timer value +0x78 = **180000 ms**) [D]. The first queued message of a session
is the client's INIT/logon [I: reporters/apps send their AcpMsg through this queue].

**INIT serialization** [D: 0xa02a5ed4] = `calcMsgLength` → `fillHeader` → `fillSource` →
`fillTimeStamp(+0x1AC)` → `fillNaviPosition(+0x190)` → `fill_authentication(+0x15C)`. **No**
application-info, mileage or EV block. DATA serialization [D: 0xa02a6054] adds
`fillMileageInfo(+0x208)`, `fillApplicationInfo(+0x1C4)` (body-type byte) and the EV block
(+0x1DC). CONFIG serialization [D: 0xa02a6368] = header + source + `fill config result`
(+0x35C) + carrier-parameter records, **no authentication block** (matches "CONFIG bypasses
auth check" on the server) [D].

**Response routing** — `ConnSrv::onSocketRead` 0xa0311d44 [D + asm]: logs
`ConnSrv::onSocketRead: clientId=%d` (value = msg id from NovMsg vtable+0x14), looks up the
registered app with **hardcoded clientId 0x21 (33)** in the app map (this+0x58; apps are
added by `ConnSrv::registerApp` 0xa027e3f8, `ConnSrv::registerApp: client=0x%0x,
clientId=%d`), and calls ConnSrv vtable+0x98(this, app, msg). Which class holds registration
0x21: [?] — the only server-packet parser found is EvApp (below) [I].

**EvApp parser** (state 0x12 "online"; `sub_a0270048`) [D + asm 0xa0270100–0xa02701a4]:
copies the first **8 bytes** of the received packet (msg vtable+0x40), then:

- `type = byte[0] & 0x1F` → `--------- EvApp: received message type: %d`
- `length = (byte[2] << 8) | byte[3]` (BE) → `--------- EvApp: received message length: %d`
- **type 2 (command response)**: length must be 8 else `message length is invalid: %d`.
  `fail = byte[7] >> 7` (stored +0x54).
  - fail == 0 → `--------- EvApp: authentication result: NG` — negative, no command.
  - fail == 1 → `dest = byte[4]` (stored +0x56):
    - dest == 0x27 → `--------- EvApp: desination is common` (logon/auth-common OK).
    - else `command = (byte[7] & 0x70) >> 4` → `--------- EvApp: destination: %d, commnad:
      %d` → post command event **0x5781** (dest+cmd).
- **type 4**: dest 0x2D → `CONFIGURATION_CHANGE received`, length must be **0x1F5 = 501**;
  `target = byte[7] >> 6`, `numberOfCarrier = (byte[7] >> 4) & 3` (trace `target: %d,
  numberOfCarrier: %d`); only target == 3 (NETWORK_OPERATOR_PARAMETER) is accepted and the
  501-byte payload is forwarded; dest 0x2E → `CONFIGURATION_CONFIRM received` (len 8)
  forwarded; dest 0x27 → common; else `destination is unknown, ignore`.
- **type 6**: `CONFIGURATION_NOTIFICATION received`, dest 0x2D, len 8, `byte[7]>>7`
  forwarded; else `destination is unknown, ignore`.
- other → `--------- EvApp: message type not recognized`.

**Command dispatch** (`sub_a02cae08`) [D] — only for parsed type-2 messages:

| dest | cmd | trace | action |
|---|---|---|---|
| 0x2B | 2 | `--------- EvApp: charge request received` | notify EvChargeApp, start flow |
| 0x28 | 1 | `--------- EvApp: charge status monitor received` | notify, start flow |
| 0x2C | 3 | `--------- EvApp: AC setting received` | notify EvAcApp |
| 0x2C | 4 | `--------- EvApp: AC stop received` | notify EvAcApp |
| other | — | `--------- EvApp: invalid command, send out ACP error` | error result |
| — | — | (busy flag set) | `other app is running, wait` → postpone |

**RFC wait / reply timeout.** After a command EvApp waits for the reply ("RFC") message:
`wait for RFC message`; wait-timer (+0x254) expiry → `--------- EvApp: not receive RFC
message and timeout` → state 0xE → `--------- EvApp: disconnect connection if necessary`
→ disconnect request [D: 0xa029d854]. RFC wait duration [?] (Thumb state action
unrecovered). Coding **0x212 ACP_REPLY_TIMEOUT**: read as **seconds, ×1000 → ms**, logged
`ACP warning message reply timeout: %d` — its only consumer in this image is **SVTApp**
(ACP warning messages), together with `SMS sending timeout` (0x20D, ×1000 ms), `maximum SMS
retry times` (0x211), `maximum ACP retry times` (0x223), `Audio Type` (0x1F3)
[D: 0xa02ef5e0]. A 0x212-driven timeout on the TCP command path: [?] — not observed.

**Send failure handling.** `ConnSrv::send` 0xa02e30cc [D: asm]:

```
trace "ConnSrv: m_RetryNeeded %d, m_DisconnectCalled %d, m_GprsFailed %d, m_gsmCoverage %d, m_GprsRegistered %d"
      (+0x88, +0x64, +0x75, +0x9C, +0x76)
if m_RetryNeeded(+0x88) == 0        -> return 0 (don't send)
if m_DisconnectCalled(+0x64) != 0   -> return 0
if m_GprsFailed(+0x75) == 0         -> m_RetryCount(+0x84) = 0; return 0
if m_RetryCount(+0x84) < 2          -> m_RetryCount++; return 1 (send)
else -> trace "ConnSrv::send reset request";
      post reset-request event 0x2FD0 (sub_a03a8ae4) to the distributor (+0xB0); return 0
```

**2 retries** on GPRS failure, then a session reset request. `m_RetryNeeded` is set from the
payload byte of socket-connected/failed events [D: 0xa031236c, 0xa02e0c80, 0xa033ce90].
`onNotConnected` 0xa02e3190 [D]: trace `ConnSrv::onNotConnected:`, clears m_RetryNeeded /
m_DisconnectCalled / m_RetryCount, sets session-timer value +0x78 = **10000 ms**, posts
event 0x2FC3 to the distributor and drains the send queue (freeing each queued msg).
`onSocketWriteResult` 0xa0311dc8: `ConnSrv::onSocketWriteResult: result=%d`, dequeues the
sent msg, chains the next [D].

## 4 Timers, retries, keepalive

| timer | source | duration | on expiry | evidence |
|---|---|---|---|---|
| Keepalive interval | coding 0x190 GPRS_IDLE_TIMEOUT (min) ×60000 → ms (ConnSrv+0x7C) | periodic | post "send AcpKeepAlive request" 0x2FC9, re-arm | [D: 0xa0259a30 (`ConnSrv: keep alive timeout=%d min`), 0xa03675f4 (arm), 0xa0367778/0xa02e0e84 (fire), 0xa03674b4 (post)] |
| Session timer | ConnSrv+0x78: 180000 ms per sendNovMsg, 10000 ms after disconnect | one-shot, armed at connected-state entry (+0xA4) | state 0x13→0x12, notify apps disconnected (0x2FCA payload 0) | [D: 0xa02e0dd8/0xa03675a0, 0xa033d114/0xa02b3054, 0xa03a9fa0, 0xa02e3190] |
| EvHis tick | coding 0x193 ×1000 ms | periodic | isTimeToSend | [D: 0xa02953d4, 0xa02945cc] |
| Park window | 0x14A(min)×60 × 0x188 seconds after ign-off | — | stop reporting (`no - timeout`) | [D: 0xa02947e0, 0xa02945cc] |
| SVT reply timeout | coding 0x212 s ×1000 → ms; retries 0x223, SMS timeout 0x20D | per message | SVT retry | [D: 0xa02ef5e0] |
| RFC wait (EvApp) | [?] | one-shot (+0x254) | `not receive RFC message and timeout` → disconnect | [D: 0xa029d854] |
| TCP stack | lwIP `TCP_KEEPALIVE`, `check_socket_timeout_handler`, `tcp_slowtmr: KEEPALIVE timeout. Aborting connection` | [?] | abort | [D: strings] |

Keepalive exchange [D: 0xa0258fa0 request FSM, 0xa0258f08 reply FSM, 0xa027c89c send result,
0xa027c8bc reply check]:

- Every interval ConnSrv posts 0x2FC9; the AcpKeepAlive FSM logs
  `AcpKeepAlive request received before result for previous message!` if a request is still
  outstanding; sends the request; result callback logs `AcpKeepAlive send OK!` /
  `AcpKeepAlive send FAILED!`.
- The reply NovMsg (event 0x5911) has its vehicle descriptor re-checked:
  `AcpKeepAliveReply: invalid VD, error %d` / `AcpKeepAliveReply received`.
- **Wire format of the keepalive request/reply: [?]**. The keepalive timer runs in the
  *disconnected* keepalive state (0x17, entered from the disconnecting state 0x15 when
  +0x7C != 0), so each keepalive tick effectively triggers a connect+poll cycle; a
  replacement that simply re-opens TCP and sends INIT every GPRS_IDLE_TIMEOUT minutes is
  behaviour-equivalent [I]. A coding change of 0x190 posts 0x2FC8, which cancels and
  re-enters the keepalive state [D: 0xa03676e8].

## 5 Reporting logic

Coding inputs [D: 0xa02947e0; error traces
`error reading CODING_ID_EVT_HISTORY_REPORTING_*`] and decision [D: 0xa02945cc]:

| coding id | name (trace) | unit | stored |
|---|---|---|---|
| 0x14A | POW_PERIODIC_WAKUP_TIME (`perWakeupTime=%d`) | minutes | ×60 → s, +0x74 |
| 0x186 | EVT_HISTORY_REPORTING_INTERVAL_FACTOR_IGN_OFF (`repIntervalFactIgnOff=%d`) | count | u16 +0x7A |
| 0x193 | EVT_HISTORY_REPORTING_INTERVAL_IGN_ON (`repIntervalIgnOn=%d`) | seconds | ×1000 → ms, +0x7C |
| 0x188 | EVT_HISTORY_REPORTING_TIMEOUT_FACTOR (`repTimeoutFact=%d`) | factor | u16 +0x84 |

Send rule (§2 table): ignition-on → every 0x193 seconds the tick fires and reports while
`tick / 0x186 == 0` (i.e. every 0x186-th tick at most — the factor stretches the interval in
ignition-off); ignition-off → only while `now − lastIgnOffTime <= 0x14A×60×0x188` seconds;
invalid dates → send anyway. Order: oldest event-log record first, one per send;
`numberOfSentEvents` counts the sends of the session; on failure the record stays queued
[D]. A change of repTimeoutFact posts an internal restart event [D: 0xa02947e0 tail].
Defaults of all four: in NVM coding, not in the binary [D: absence of defaults; NOTES §7].

## 6 Packet fields and sources

Header [D: 0xa02d2128 + getters 0xa02faf60–0xa02fafb4]:

| off | size | content |
|---|---|---|
| 0 | 1 | msgType (+0xF): 1 INIT / 3 DATA / 5 CONFIG |
| 1 | 1 | `(flag(+0x1B)<<7) | (model(+0x1A)<<4) | base(+0xE)` → AZE0 = 0x92 |
| 2..3 | 2 | payload length BE (u16 +0xC) |

Block order [D: `calcMsgLength` 0xa02d1de0, traces `add vehicle descriptor / destination /
source / time stamp / navi position / authentication`]: `4 header + vehicleDescriptor(+0xE4)
+ destination(+0xBC) + source(+0xD0) + timeStamp(+0x1AC) + naviPosition(+0x190) +
authentication(+0x15C)`; DATA adds mileage(+0x208) + applicationInfo(+0x1C4) + EV block
(+0x1DC); CONFIG (0xa02a6368) instead has configResult(+0x35C) + carrierParameters(+0x15C
area). Source block = 1 byte (msg field +0xE0; `fill source` 0xa02d2104) [D]. Destination
addition logs `----------- add destination: %d` [D: string].

Encoders:

- **Time stamp** (`fillTimeStamp` 0xa02d0f5c; traces `fill time stamp`, `1 : 0x%02x`,
  `data : 0x%02x`): `[len = blockLen & 0xFF][4 packed bytes]` from six bytes +0x10..+0x15
  (b10..b15): p0=(b15<<2)|((b13&0xC)>>2); p1=(b13<<6)|(b10<<1)|((b11&0x10)>>4);
  p2=(b11<<4)|((b12&0x3C)>>2); p3=b14|(b12<<6) [D]. Semantics of b10..b15 and clock source
  (TCU RTC vs navi time — EvAcpHandler parses and validates navi date/time, traces
  `EvAcpHandler: year: %d, month: %d...`, `Invalid time value...`): [?]. Not parsed by
  OpenCARWINGS.
- **Navi position** (0xa02d10bc): `[len][flags][lat deg][lat min][lat sec×100 BE u16][lon
  deg][lon min][lon sec×100 BE u16]` = 10 B — matches OpenCARWINGS GPS at 103..111 [D:
  NOTES §8]. GPS source: internal modem GPS (AT+XLGPOS/XLGNMEA, gated by
  GPS_INTERNAL_GPS_EQUIPPED) or navi feed [D: repo firmware-findings.md].
- **Authentication** (`fill_authentication` 0xa02d1394; traces `fill authentication`,
  `first byte/second byte/PIN length/PIN data/PWD length/PWD data`):
  `[0x20 | ((contentLen>>7)&0x1F)][contentLen & 0x7F][0x50][PIN 16 B][0x50][PWD 16 B]`;
  with contentLen = 34 → `20 22 50 <16> 50 <16>` (36 B) as documented in NOTES §8 [D].
  PIN = msg +0x11..+0x20, PWD = +0x22..+0x31; filled by the builder from coding 0x62 (user
  id) and 0x63 (password) [I: same ids are read for the config dump, below; direct copy
  site [?]].
- **Application info** (`fillApplicationInfo` 0xa02d1794; traces `fill application info`,
  `1/2/3: 0x%02x`): `[byte0 = block value & 0xFF — body type][flags byte from
  +0x11..+0x14][flags byte from +0x10/+0x15/+0x16]` [D]. Body type = OpenCARWINGS byte 100:
  0x27 logon, 0x28 charge status, 0x29 cp_remind, 0x2A remote stop, 0x2B charge result,
  0x2C AC result, 0x2E config read, 0x2F battery heat [D: Ev* app RFN builders; constants
  per repo docs].
- **Config result** (`fill config result` 0xa02d2ac8): `[len & 0xFF][flags byte = (b+0x10
  <<1) | (b+0x12 <<5) | (b+0x11 <<7)]` [D].
- **Carrier parameters** (`fill carrier parameter` 0xa02d2bc4; used by CONFIG serializer
  0xa02a6368): 2-byte extended header `[0x20 | ((len>>7)&0x1F)][len & 0x7F]`, a flags byte
  (`(numberOfCarrier<<4) | b+0x117 | (b+0x42)<<1 | (b+0x43)<<3`), then per-carrier TLV
  records with tags `[0x60][len][data]` (len 0x20 = 32 B fields, 0x30 = 48 B field, tag
  0x61 + len 0 = 128 B fields) [D]. Field-to-name mapping (APN/DNS/server/phone numbers):
  [?] record-by-record, but the config-change writer reads coding 0x61 APN (≤0x30=48 chars),
  0x62 user id (≤0x20=32), 0x63 password, DNS1/DNS2, server name with exactly these length
  limits [D: EvConfigChangeApp 0xa03e7610 + EvAcpHandler traces `apn length too long: %d`,
  `dns1 too long: %d`, `server name too long: %d`].
- **Mileage** (`fillMileageInfo` 0xa02d15ec): contents not read [?].
- **EV block** (`fillEvcan` 0xa02d1900): `[len=0x0D][13 data bytes]`; full bit layout in
  NOTES §8 (two 10-bit fields; SOC/GID packing differs slightly from OpenCARWINGS — §11) [D].

Identity fields (OpenCARWINGS bytes 4..99: vehicle codes, VIN 17, TCU ID 12, MSN 15, unit
ID 12, ICCID 20, SW version 9): filled by the vehicle-descriptor block (+0xE4) from the EEP
USER_COLLATION area (VIN, NAVI_ID, DCM_ID prefix, ECU serial, SIM_ID, MSN — written by the
dealer/diag session, see NOTES §7 IPC diag list) plus modem-served values [I]. VIN presence
checks: `VIN detection read NVM error`, `VIN DTC OK, VIN OK`, `NO VIN` [D: strings].
`CodingSrv::getIMEI` 0xa04335A8 / `getIMSI` 0xa043344C serve coding ids 0x10E/0x117
dynamically from the modem [D: NOTES §7]. ICCID: NVM PART[8] id 0x102 (11 B) [D: NOTES §7;
20-byte field padding [?]]. Per-field copy into the 96-byte identity block: [?] (block
writer not in the module function list). SW version string "06.42R" exists in the image
[? / repo docs].

**SessionID** (0xa02bf72c / 0xa02c5660 / 0xa02ed2f4): serializes a 4-byte session id (object
field +0x504, coding ids 0x220/0x221/0x222 per NOTES §7; SVT session id u16 0x11) big-endian
into a message buffer, max 0x200 bytes, error `%d: short message is too long to fill it in
buffer`; hex dump trace `reply raw data: ` [D: 0xa02bf72c].

## 7 CONFIG packet (type 5)

- Serializer [D: 0xa02a6368] (msgType from its subclass, 5 [I]): `calcMsgLength` variant →
  `fillHeader` → `fillSource` → `fill config result` (0xa02d2ac8) → `fill carrier parameter`
  (0xa02d2bc4). **No authentication block** [D] — matching OpenCARWINGS skipping the auth
  check for type 5.
- Content sources [D]: coding 0x61 APN, 0x62 user id, 0x63 password, DNS1/DNS2 (0x19A/0x19B),
  server host name (0x64) with length checks 48/32 chars — read by the config-change writer
  EvConfigChangeApp 0xa03e7610 (traces `Send config change reply message`,
  `server name read failed`, `apn length too long: %d`, ...) and EvAcpHandler 0xa02c9a24;
  plus the NVM/diag-provisioned values (storeRecGprsData stores APN address/login/password/
  ip address/port received from the server [D: 0xa0311094]).
- Trigger: sent on config request (server type-4 dest 0x2E → `CONFIGURATION_CONFIRM`
  handling forwards an event; the CONFIG reply path) and on config change (501-byte payload,
  target 3) [D: parser; exact send trigger [?]].
- 597-byte size on the server side corresponds to header + identity + fixed blocks + the
  carrier-parameter TLV dump above [I: sizes of the [D] records sum to the right order of
  magnitude; exact byte-for-byte layout: [?]].

## 8 Authentication

- **Mandatory layer (INIT/DATA)**: PIN/PWD block (§6). Fields from coding 0x62 / 0x63 [I];
  0x18E is read by `AcpSmsClient::sendAuthMsg` for the SMS channel (`getCodingItem(%d)
  failed`) [D: NOTES §8, 0xa027c630].
- **Password transform**: OpenCARWINGS verifies `CRC-32(password + b"evtelematics")` as 8
  uppercase hex (poly 0xEDB88320 reflected, init 0xFFFFFFFF, final XOR) [D:
  docs/original-tcu/protocol-server.md VERIFIED against opencarwings source]. In the TCU image: the
  constant **0xEDB88320** appears once, as entry 128 of a CRC-32 table at 0xa0539498, and the
  strings `evtelematics` / `CRC32` are **absent**; MD5 constants (0x67452301, 0xd76aa478)
  exist elsewhere in the image [D: byte searches]. So the TCU most likely sends whatever is
  provisioned in coding 0x63 **verbatim** — for OpenCARWINGS interop the provisioned
  "password" must already be the 8-hex hash value (compute it offline with
  `crc32(password + "evtelematics")`), or a backend must accept the plaintext [I].
  The table is used by 0xa036cad0, reached from the e-call builder (0xa031d16c) only [D: direct calls].
- **Optional per-message HMAC (`isAuthOK` 0xa02ece70)** [D, summarised in repo
  firmware-findings.md]: stage 1 derives a 32-byte session key = keyed-hash(authKey[20 B],
  nonceBlock[14 B]) mixing server/client nonces and constant 0x7DA (2010); stage 2 compares
  the first 8 bytes of HMAC(sessionKey, message) (ksr vs ksc). Traces:
  `isAuthOK: No authentication key in ACP message`, `The feature to check authentication key
  is disabled`, `Get/Set Authentication Key is not supported in this build!` [D: strings].
  **Not required for a basic CARWINGS session** — the open-source server never checks it
  [I: repo docs + working Phase-0 client].

## 9 Session state machine

ConnSrv runs orthogonal Rhapsody regions (state bytes +0xE0/+0xE8, +0xF0/+0xF4; handlers
write +0xD4/+0xD8 = 3 = "event consumed") [D].

Region A — connection [D: 0xa027c080/0xa03121e8/0xa031236c/0xa033ce90/0xa03674fc]:
```
IDLE --(dial)--> 0xB: "clear GPRS connect failure", Nwa::connect
     --(0x2FAB NWA connected)--> 0xC: openSocket(getHostName, getPortNumber)
     --(0x2FAE socket up, payload)--> m_RetryNeeded(+0x88) = payload -> session path
     --(0x2FC1/0x2FAC socket fail/close)--> sub_a03674fc: +0xDC=8, state 9 (disconnect)
```
Region B — session [D: 0xa02e0dd8/0xa03675a0 entry, 0xa033d114/0xa02b3054 timeout,
0xa03675f4, 0xa0367778/0xa02e0e84 keepalive, 0xa03676e8]:
```
0x12 idle/not connected
  -> connected 0x13: notify apps (0x2FCA payload 1 on change), arm session timer(+0xA4)=+0x78
0x13 --(timer +0xA4 expiry)--> 0x12, notify disconnected (0x2FCA payload 0)
0x15 disconnecting (+0xF8=0x15)
     keepalive configured (+0x7C != 0) -> 0x17, arm keepalive timer(+0xA8)
     else                            -> 0x16
0x17 --(timer +0xA8 expiry)--> post 0x2FC9 (AcpKeepAlive request), stay 0x17, re-arm +0x7C
0x17 --(0x2FC8 coding changed)--> cancel timer, re-enter keepalive/disconnect
```
AcpEvHisReporter (states 6..0x12 in dispatch 0xa026ba60): periodic tick → isTimeToSend →
isReadyToSend (GPRS + prio 0x11) → onWaitForSendResult (send oldest record) →
onSendOk/onSendFailed/onSendStopped → onEventSent (next record) [D].
EvApp: 0x12 online (parse) → per-command substates (charge / AC / config / battery-heat /
stop-charge / plugin-reminder; `other app is running, wait`) → RFC wait (+0x254) →
0xE "disconnect connection if necessary" [D: 0xa0270048, 0xa02cae08, 0xa029d854].

## 10 Replacement checklist (ESP32-S3 client)

1. TCP client to provisioned host:port (default 55230 for OpenCARWINGS); hostname via DNS
   supported [D: strings].
2. On connect send INIT: header `01 92 <len:BE u16>`, identity block (VIN 17, TCU ID 12,
   MSN 15, unit ID 12, ICCID 20, SW version 9, NUL-padded ASCII), GPS block, auth block
   `20 22 50 <user 16> 50 <pwdhash 16>` [D + I; note deviation 3].
3. Accept only responses with command byte bit7 = 1; bit7 = 0 ⇒ auth NG, ignore [D].
4. Parse 8-byte type-2 responses `02 00 <len:BE u16> <dest> 02 00 <(fail<<7)|(cmd<<4)>`;
   act on (0x28,1), (0x2B,2), (0x2C,3), (0x2C,4); dest 0x27 = common OK [D].
5. Reply with DATA packets (type 3): body type per command (0x28/0x29/0x2A/0x2B/0x2C/0x2F),
   EV bitfield per NOTES §8 (mind the GID/SOC divergence, §11) [D/I].
6. Handle type-4/6 config messages: 0x2D change = 501 B (target 3 only), 0x2E confirm 8 B,
   type-6 notification 8 B; CONFIG (type 5) has no auth block [D].
7. Periodic reporting: interval 0x193 s (ign on); ign-off factor 0x186, park window
   0x14A(min)×60 × 0x188 seconds, then stop [D].
8. Keepalive: re-connect + INIT every coding 0x190 minutes while idle; close the socket
   after 180 s without a send (10000 ms grace after disconnect) [D/I].
9. Retries: 2 send retries on GPRS failure then reset; RFC timeout → disconnect [D].
10. Password field: `format(crc32(password + b"evtelematics"), '08X')` provisioned into
    coding 0x63 (or match your backend's convention) [I].
11. No HMAC/session-key layer needed unless the backend enables it [D/I].

## 11 Deviations TCU ↔ open-source server parser

| # | item | TCU (this dump) | OpenCARWINGS/parser | risk |
|---|---|---|---|---|
| 1 | Response bit7 | **1 = valid command**; 0 → `authentication result: NG`, ignored [D: 0xa027014c] | names bit7 "failure", success = bit7 clear; its poll reply `...90` has bit7=1 (accepted) | high if a server sends bit7=0 for real commands — verify per command in opencarwings responses.py |
| 2 | Auth block tags | sends `20 22 50 … 50` (36 B) [D: 0xa02d1394] | reads user 120..135 / hash 137..152, ignores tag bytes | none |
| 3 | INIT layout around byte 100 | INIT serializer fills NO application-info block (0xa02a5ed4) [D] | expects body type 0x27 at byte 100 and fixed offsets after | [?] — needs a real INIT capture; the TCU's fixed offsets presumably still land on the documented positions, but the block-length arithmetic was not traced end-to-end |
| 4 | EV block packing | 13 data bytes, two 10-bit fields (u16@+0x1E, u16@+0x20), SOC span bytes 16..18 [D: NOTES §8] | GID as one 10-bit field over bytes 6/7, SOC 11 bits >>4 | medium — field semantics need a capture |
| 5 | Vehicle descriptor | 0x92 AZE0 (flag<<7|model<<4|base) [D: 0xa02d2128] | `aze0 = byte[1] != 0x02` | none |
| 6 | CONFIG auth | TCU CONFIG has no auth block [D: 0xa02a6368] | skips auth check for type 5 | none (agreement) |
| 7 | Keepalive | dedicated AcpKeepAlive req/reply with VD check [D] | no keepalive endpoint | replacement re-INITs instead |
| 8 | Password | sends coding 0x63 content (likely pre-hashed) [I]; `evtelematics` absent from firmware [D] | expects CRC-32-hex of password+suffix | provision the hash, not the plaintext |

## 12 Open items

- [?] Class registered as clientId 0x21 (socket-read target); registerApp is vtable-called.
- [?] AcpKeepAlive request/reply wire bytes.
- [?] EvApp RFC wait duration (Thumb unrecovered).
- [ ] CONFIG packet exact byte layout (record-by-record field map) and its send trigger.
- [?] 96-byte identity block writer and per-field sources (VIN/TCU ID/MSN/unit ID/ICCID/SW).
- [?] Time-stamp source bytes b10..b15 semantics (RTC vs navi).
- [?] Wake-SMS content filtering.
- [?] PrioActivationSrv result codes (7 = granted) and client→connect chain; TCU_ACTIVATED
  gate on ordinary connects.
- [?] Coding-id mismatch vs the task brief: coding_final.tsv has 0x27 = ACC_OUTPUT_RANGE and
  0x5A/0x5B = BUB alarm warnings, so "NAVI ID 0x27, DCM ID 0x5A/0x5B" belong to the
  USER_COLLATION diag space, not getCodingItem space.
- Resolved: the 0xEDB88320 table feeds the CRC-32 at 0xa036cad0, used by the e-call builder only.

## 13 Evidence index (function → role)

| address | name / role |
|---|---|
| 0xa0311d44 | ConnSrv::onSocketRead — forward NovMsg to app clientId 0x21 |
| 0xa0311dc8 | ConnSrv::onSocketWriteResult |
| 0xa02e30cc | ConnSrv::send — retry gate, max 2, reset request |
| 0xa02e3190 | ConnSrv::onNotConnected — clears, session value 10000 ms |
| 0xa03a9fa0 | ConnSrv::sendNovMsg — queue, session value 180000 ms |
| 0xa033cdb0 | ConnSrv::sendNextQueuedMsg — serialize + write |
| 0xa033ca20 | conn-state change notifier (0x2FCA) |
| 0xa02e0dd8 / 0xa03675a0 | connected entry: notify + arm session timer |
| 0xa033d114 / 0xa02b3054 | session timer expiry → disconnected |
| 0xa03675f4 | disconnecting → keepalive state 0x17 (timer 0x190×60000 ms) |
| 0xa0367778 / 0xa02e0e84 | keepalive fire → post 0x2FC9, re-arm |
| 0xa03674b4 | post keepalive-send event |
| 0xa03676e8 | 0x2FC8 (0x190 changed) → restart keepalive |
| 0xa0259a30 | ConnSrv::onCodingSrvCodingChanged (0x190) |
| 0xa03d3cac / 0xa03d3dcc | getHostName / getPortNumber (coding 0x64/0x65) |
| 0xa027c080 / 0xa03121e8 | connect states: clear GPRS failure, Nwa::connect |
| 0xa0311eb4 | openSocket → NovSocket::open |
| 0xa033d388 | NovSocket::open |
| 0xa03678a8 | NovSocket::write |
| 0xa031236c / 0xa033ce90 | socket up/down handlers (0x2FAE/0x2FC1/0x2FAC) |
| 0xa027bd84 / 0xa0311eec | GPRS/coverage/read handlers (0x4, 0x1131, 0x10, 0x2, 0x2FAF) |
| 0xa03127e4 | Nwa::connect |
| 0xa027eb14 / 0xa027ee64 / 0xa040510c | Nwa::GprsConfig / StartIpRaw / getApn (0x61) |
| 0xa0258fa0 / 0xa0258f08 / 0xa027c89c / 0xa027c8bc | AcpKeepAlive request FSM / reply FSM / result / VD check |
| 0xa0270048 | EvApp server-packet parser (types 2/4/6, bit7, dest/cmd) |
| 0xa02cae08 | EvApp command dispatch |
| 0xa029d854 | EvApp RFC timeout → disconnect |
| 0xa03e7610 | EvConfigChangeApp config writer (coding 0x61/0x62/0x63/DNS/server) |
| 0xa02c9a24 | EvAcpHandler config/carrer reads |
| 0xa02ef5e0 | SVTApp codings 0x20D/0x211/0x212/0x223/0x1F3 |
| 0xa0251f94 | AcpEvHisReporter init (prio 0x11) |
| 0xa02947e0 | AcpEvHisReporter::onCodingSrvCodingChanged (0x14A/0x186/0x193/0x188) |
| 0xa02945cc | AcpEvHisReporter::isTimeToSend |
| 0xa0294540 | AcpEvHisReporter::isReadyToSend |
| 0xa02953d4 | AcpEvHisReporter tick timer + ignition events |
| 0xa02c5be8/0xa02c5cbc/0xa02c5c7c/0xa02c5cfc/0xa02c5d3c | onEventSent / onSendOk / onSendFailed / onSendStopped / onWaitForSendResult |
| 0xa02c5c20 | AcpEvHisReporter::onIgnitionState |
| 0xa02a5ed4 | AcpMsg serialize INIT |
| 0xa02a6054 | AcpMsg serialize DATA |
| 0xa02a6368 | AcpMsg serialize CONFIG (no auth block) |
| 0xa02d1de0 | AcpMsg::calcMsgLength |
| 0xa02d2128 | AcpMsg::fillHeader |
| 0xa02d2104 | fill source |
| 0xa02d0f5c | AcpMsg::fillTimeStamp |
| 0xa02d10bc | AcpMsg::fillNaviPosition |
| 0xa02d1394 | AcpMsg::fill_authentication |
| 0xa02d1794 | AcpMsg::fillApplicationInfo |
| 0xa02d2ac8 | fill config result (CONFIG) |
| 0xa02d2bc4 | fill carrier parameter (CONFIG TLVs) |
| 0xa02d1900 | AcpMsg::fillEvcan |
| 0xa02d15ec | AcpMsg::fillMileageInfo |
| 0xa02ece70 | isAuthOK — optional HMAC layer |
| 0xa02b3644 | AcpConnSetupSrv::setTcuActivated (0x1F1) |
| 0xa0311094 | AcpConnSetupSrv::storeRecGprsData |
| 0xa02b3840 / 0xa02b3a68 | AcpConnSetupSrv::onMsgReceived / onSmsReceived |
| 0xa02e1354 | AcpConnSetupSrv::procDeactReq |
| 0xa0310f20 / 0xa0310fc8 / 0xa0311018 | isRecAuthKeyOk / isRecGprsDataFormatOk / isTcuActivated |
| 0xa04335a8 / 0xa043344c | CodingSrv::getIMEI / getIMSI |
| 0xa02bf72c | SessionID serialize (4-byte BE session id) |
| 0xa0247dac | u32/u32 division helper |

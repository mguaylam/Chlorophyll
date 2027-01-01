# Firmware findings (strings analysis)

What the published TCU firmware dump does and does not tell us. Derived by
running `strings` on the original firmware locally (not redistributed here).

## What was analyzed

- Source: `nissan-leaf-tcu@1372ec9`, `firmware-06.42/application.bin`.
- Target: the **PMB8876 baseband / application processor** (ARMv5t,
  little-endian) `[VERIFIED: firmware/README.md + binary strings]`.
- Software version **06.42R** — the same SW version as this project's unit.
  Caveat: the dump is the **MY2013 EU** variant; our unit is **MY2015 NAM**.
  The application code is likely near-identical, but region/year differences
  are possible `[TO CONFIRM]`.

## The decisive answer for EV-CAN

**The raw EV-CAN frame IDs are not in this dump.** The application processor
does not touch the CAN bus directly — it delegates to a separate
**MC9S12X ("S12")** companion MCU and only sends it high-level signals:
strings like `EvAcApp: send can active to S12`, `Get S12 Version`,
`DIG_OUT_S12_STATUS notification`, `Powering down via PIC/S12`
`[VERIFIED: firmware strings]`. The S12 firmware (which holds the actual CAN
IDs and bitrate) is **not** part of this dump. So firmware strings cannot
shortcut the EV-CAN sniffing in [evcan-telemetry.md](../evcan-telemetry.md).

## What the firmware does reveal (useful)

### Power & wake architecture — directly informs the <5 mA goal

The original TCU keeps the big baseband asleep and relies on a small
always-on controller (S12/PIC) for power management and wake-up
`[VERIFIED: firmware strings]`:

- `ACC Service: enableWakeUPInterrupt` / `setWakeUpThreshold` — **not** the
  ignition ACC line (update 2026-12): "ACC" here is the *accelerometer*
  service (movement sensing for the anti-theft profile). The real ACC/IGN
  inputs are debounced GPIOs broadcast as events to the applications — see
  [stock-tcu-power-wake.md](stock-tcu-power-wake.md)
  `[VERIFIED: decomp @0xA030FA50, @0xA02E7E0C]`.
- `CODING_ID_POW_PERIODIC_WAKUP_TIME`, `perWakeupTime=%d` — a configurable
  periodic wake-up timer.
- `AT+XPOW=[<mode>],[<timeout>],[<num_sp>]` — modem sleep/power control.
- `BAT_UNDERVOLTAGE_TEST_INTERVAL_FACTOR` — periodic 12V undervoltage check.
- Modem (NAD = Network Access Device) wake budget is itself coded:
  `CODING_ID_POW_MAX_NAD_ACTIVATIONS` (a cap on how many times the modem may
  be woken) and `CODING_ID_POW_NAD_ALWAYS_ON_MAX_TIME` (logged in **minutes**)
  `[VERIFIED: decomp @0xA02E6A50]`. So the factory design explicitly bounds
  modem-on time and wake count to protect the 12V battery — the same trade-off
  Chlorophyll faces between SMS-reachability and standby drain.

Design lesson for Chlorophyll: mirror this — ESP32-S3 in deep sleep, woken by
(a) ACC interrupt, (b) a periodic timer, (c) modem RI on inbound SMS — rather
than staying awake. See [hardware.md](../hardware.md).

### Periodic reporting model

`AcpEvHisReporter::isTimeToSend` uses a periodic tick with **separate report
intervals for ignition-on vs ignition-off** (`repIntervalIgnOn`,
`repIntervalFactIgnOff`, `repTimeoutFact`) `[VERIFIED: firmware strings]`. So
the TCU reports telemetry periodically (configurable), not only on command —
this qualitatively answers the open "reporting cadence" question in
[protocol-server.md](protocol-server.md). Exact default values: resolved
(update 2026-12) — factory template 0x193 = 300 s tick, 0x186 = 4 (send
every 4th tick), 0x188 = 28, 0x14A = 65535 min; see
[stock-tcu-coding.md](stock-tcu-coding.md) §6 and
[stock-tcu-session.md](stock-tcu-session.md) `[VERIFIED: bytes + decomp]`.

### Configuration provisioning

APN, DNS, GPRS username/password, server IP and **port** are provisioned and
stored in NVM/coding, partly via an SMS "second message"
(`AcpSmsClient::procSecondSms: received apn/DNS/gprs username`) and read back
at connect time (`ConnSrv::getPortNumber`, `get server port number`)
`[VERIFIED: firmware strings]`. The port is read from configuration, not from
a code constant — but the **factory default of that configuration is 55230**
(`BE D7` in the factory template; update 2026-12) `[VERIFIED: bytes]`, see
[stock-tcu-coding.md](stock-tcu-coding.md). The replacement can hardcode its
own server instead.

### Other confirmations

- Platform is Continental **"Novanto"**, with a Novanto→Nissan **DTC mapping**
  layer `[VERIFIED: firmware strings: "Novanto DTC %x is converted to NISSAN
  DTC %x"]`.
- TCP/IP via **lwIP**, with TCP keepalive in use (`TCP_KEEPALIVE`) — relevant
  to how long sessions stay open `[VERIFIED: firmware strings]`.
- Modem AT command set (proprietary `+X` family): `XPOW`, `XDNS`, `XGPRS*`,
  `XMUX`, `XREGNWI`, `XSERVICE`, `XSIMSTATE`, plus the `XNAD*` navi family
  already inventoried `[VERIFIED: firmware strings]`.
- A device-management server `http://63.84.202.21/mvpdm/...` appears
  (historical, almost certainly dead) `[VERIFIED: firmware strings]`.
- EV application modules map 1:1 to the GDC body types: `EvAcApp`,
  `EvChargeApp`, `EvChargeStatusApp`, `EvPluginRmdApp`, `EvStopRmdApp`,
  `EvConfigApp` `[VERIFIED: firmware strings]`.

## Decompilation findings (Ghidra)

Done with Ghidra 12.1.2 headless on `application.bin`. Load base determined as
**`0xA0020000`** by correlating 32-bit literal-pool words against string offsets
(5183 hits vs 478 for the next candidate — a 10x margin)
`[VERIFIED: derived from literal-pool↔string correlation]`. Language
`ARM:LE:32:v5t`. Functions below are named by the FW debug strings they
reference.

### The app ↔ S12 IPC catalog (the factory feature map)

The application processor never touches CAN; it exchanges fixed **6-byte IPC
messages** with the S12, sent through one transport call
`FUN_a038E90C(ipcHandle, channel=4, buf, len=6)` `[VERIFIED: decomp]`. The first
byte is an **opcode**, and one byte (`struct+0x84`) is a rolling **sequence
counter** echoed in the S12's reply. This catalog is the authoritative list of
what the factory TCU can drive/observe — Chlorophyll's feature checklist for what
to wire to EV-CAN, even though we won't replicate the IPC itself.

**App → S12 (requests):**

| Opcode | Message | Payload | Source |
|---|---|---|---|
| `0x85` | `requestCanAction` | `actionType` (16-bit) + **active/inactive flag** (`1`=active) + seq | `@0xA02CC214` / `@0xA02F502C` |
| `0x8F` | `resendCarVolt2S12` | 12 V **car voltage** (2 B) + seq — power-mgmt handshake | `@0xA02C31AC` |

Each EV feature issues a `0x85` with its own active/inactive pair:
`EvAcApp` (remote A/C), `EvChargeApp` (charge), `EvChargeStatusApp`,
`EvPluginRmdApp` (plug-in reminder) `[VERIFIED: strings + decomp]`. Other IPC
services seen (not all byte-decoded): immobilizer (`Immo Block`=1 / `Unblock`=2 /
`ImmoStatus`=9, `IpcSrvImmobilizer`), GPS-speed report (`gpsSpeedReport`), and
S12 management (`Get S12 Version`, `Write First LogZone to S12`, `Re-Initial S12
EEPROM and write Signature`) `[VERIFIED: strings]`.

**S12 → app (notifications):** dispatcher `@0xA0438600` switches on **`byte[2]`
(subtype)**, each carrying `TID` + `Para` `[VERIFIED: decomp @0xA0438600]`:

| subtype | Notification |
|---|---|
| 1 | `Sensor 1` |
| 2 | `Sensor 2` |
| 3 | `HSD1_S12_STATUS` (high-side driver 1) |
| 4 | `HSD2_S12_STATUS` (high-side driver 2) |
| 5 | `DIG_OUT_S12_STATUS` (digital output) |
| 6 | `ITM_5V_DET_STATUS` (5 V detect) |
| 7 | `HVAC_ON_STATUS` |
| 0 / other | "Invalid sensor or GPIO message" |

This is the **GPIO / power-output / HVAC state** channel. The rich battery
telemetry (SOC/GIDs/…) arrives on a separate push channel — the EVCAN
function-code dispatcher `@0xA03E74A0` (resolved 2026-12, see
[evcan-telemetry.md](../evcan-telemetry.md)) `[VERIFIED: decomp]`. Separately, an **S12 state report**
(`@0xA03F795C`) decodes `byte[5]`: **bit 4 = "stay awake, CAN active"**, **bit 5 =
"stay awake, diag active"** — how the S12 tells the baseband why it is being kept
awake `[VERIFIED: decomp @0xA03F795C]`. The car-voltage path is ACK'd by the S12
with a matching `Seq` (`ipcSrvPowerCarVoltSend` Idle/Resend/Run state machine)
`[VERIFIED: strings]`.

### Reporting intervals — units confirmed, defaults not in code

`AcpEvHisReporter::onCodingSrvCodingChanged` (`@0xA02947E0`) reads each value
from the coding store and applies fixed unit conversions
`[VERIFIED: decomp @0xA02947E0]`:

- `perWakeupTime` (0x14A): coding value **× 60** → seconds (coding in
  **minutes**) `[VERIFIED: decomp @0xA02947E0 — update 2026-12]`.
- `repIntervalIgnOn` (0x193): coding value **× 1000** → the tick-timer period
  in milliseconds (coding in **seconds**) — the earlier "× 60" reading was
  wrong for this item (update 2026-12).
- `repIntervalFactIgnOff` (0x186) and `repTimeoutFact` (0x188): used directly
  as factors; the parked window is `perWakeupTime × repTimeoutFact` seconds.

The **default numeric values** come from a compile-time factory template in
the application (0xA04F5CD0) that also matches the `eep_cod` record of the
dump (update 2026-12): 0x14A = 65535, 0x186 = 4, 0x193 = 300, 0x188 = 28 —
i.e. a 5-minute tick, a send every 4th tick, and a parked window that
effectively never expires `[VERIFIED: bytes]`, see
[stock-tcu-coding.md](stock-tcu-coding.md).

### The S12 firmware is not in this dump, and the host can't flash it

The host only ever talks to the S12 over IPC and writes a few **EEPROM
parameters** (`Write First LogZone to S12`, `Re-Initial S12 EEPROM and write
Signature`, HW part number / version / programming date). There is **no S12
application image and no S12 flashing/download routine** in the dump; the lone
`reflash` string is the baseband's own recovery mode
(`RecoverySrv:: enter reflash mode, stop GSM/GPRS`)
`[VERIFIED: strings + decomp]`. Consequence: the S12's CAN IDs and bitrate
cannot be recovered from the published dump — only by reading the S12 chip
itself (hardware, likely flash-secured) or by **live CAN sniffing** (the
practical path).

### CARWINGS authentication — and why our client already covers it

The dump has two distinct authentication mechanisms. Only the first is required
to interoperate with OpenCARWINGS.

**1. Mandatory: connect-time password + in-message PIN/PWD block.** The outgoing
auth block is built by `fill authentication` (`@0xA02D1394`): a flags byte, then
a **16-byte PIN** and a **16-byte PWD** field (each length-prefixed)
`[VERIFIED: decomp @0xA02D1394]`. This is the layer our Phase-0 client already
produces — the CRC-32 password hash (`password + "evtelematics"`) plus the
user/pass auth block (`tools/carwings`, `AUTH_OFFSET`), **validated against
OpenCARWINGS for known vectors**.

**2. Optional: per-message HMAC integrity (`isAuthOK`, `@0xA02ECE70`).** A
**two-stage keyed-hash** scheme `[VERIFIED: decomp @0xA02ECE70]`:

- *Stage 1 (session-key derivation):* `HMAC(authKey[20 B], nonceBlock[14 B]) →
  sessionKey[32 B]`. The 14-byte block is assembled from server/client nonce
  material (`clientNonce`, `NextNonce`, `Failed to generate server nonce`); a
  constant `0x7DA` (= 2010) is mixed in.
- *Stage 2 (message MAC):* `HMAC(sessionKey[32 B], messageBody) → tag`; the **first
  8 bytes** are compared (`ksr` received vs `ksc` computed).
- The 32-byte outputs point to a **SHA-256-family** primitive `[TO CONFIRM:
  exact hash — output size says SHA-256, not yet pinned]`. The whole layer is
  gated by `ENABLE_AUTHENTICATION` and a build flag (`Get/Set Authentication Key
  is not supported in this build!`) `[VERIFIED: strings]`.

**Conclusion for Chlorophyll:** the per-message HMAC is **not required** by
OpenCARWINGS — the Phase-0 client connects and exchanges INIT/DATA with only the
CRC-32 password + PIN/PWD block, no session key, no HMAC. So Phase 1 needs **no
session-key derivation and no HMAC implementation** `[TO CONFIRM: that the server
never enforces HMAC in any mode — strong evidence is the working client, not a
server-code audit]`. This removes crypto from the Phase-1 critical path.

## Platform nature & shared baseband

The AT-command parser carries a full feature-phone command set
(`ATC_SAMSTEST1..99`, `ATC_CAMERA`, `ATC_MP3`, `ATC_RINGTONE`, `ATC_MAINLCD`,
`ATC_SUBLCD`, `ATC_VIBRATOR`, Bluetooth `ATC_BT*`) `[VERIFIED: strings]`. So the
**baseband firmware is shared with an Infineon/Comneon-based Samsung phone** and
most of it is dead code for the TCU. The Nissan/Continental telematics layer is
the **Novanto** application on top. Practical effect: when mining the dump,
filter to the `ATC_X*` (Infineon extensions) and `Acp*`/`Ev*`/`CImmob*` (Novanto)
namespaces; the generic 3GPP/phone commands are noise.

## Coding-parameter catalog (the configuration surface)

72 `CODING_ID_*` items configure the unit `[VERIFIED: strings — full list in the
binary]`. They group into:

- **Power / wake**: `POW_PERIODIC_WAKUP_TIME`, `PERIODIC_WAKEUP_FROM_OFF_MODE`,
  `POW_MAX_NAD_ACTIVATIONS`, `POW_NAD_ALWAYS_ON_MAX_TIME`, `POWER_MODE`,
  `NAD_POWER_ACT`, `GPRS_IDLE_TIMEOUT`, `WAITING_TIME_FOR_SMS`,
  `BAT_UNDERVOLTAGE_TEST_INTERVAL_FACTOR`, `VEHICLE_BATTERY_UNDERVOLTAGE`.
- **EV/telematics reporting**: `EVT_HISTORY_REPORTING_INTERVAL_IGN_ON`,
  `EVT_HISTORY_REPORTING_INTERVAL_FACTOR_IGN_OFF`,
  `EVT_HISTORY_REPORTING_TIMEOUT_FACTOR`, `AUDIO_TYPE` (navi gating),
  `TCU_ACTIVATED`, `SESSION_ID_VAS`, `VAS_CHKTMR_THRESHOLD`.
- **Backup battery (BUB)**: `BUB_EQUIPPED`, `BUB_UNDERVOLTAGE`,
  `BUB_OVER_TEMPERATURE`, `BUB_TEMP_TEST_PERIOD`, `BUB_COOL_DOWN_TIME`, alarms.
- **GPS/GSM antenna supervision**: `GPS_*ANT*`, `GSM_ANTENNA_TEST_INTERVAL_FACTOR`,
  `*_ANT_TAMP_ALARM*`, `TAMPERING_*`.
- **Anti-theft / SVT (Stolen-Vehicle Tracking)**: `ALARM_ANTI_THEFT_MONITORED`,
  `ALARM_GEO_FENCE_ENABLED`, `ALARM_HIJ_BUTTOM_ENABLED`, `HIJ_BUTTON_ENABLED`,
  `ACC_*` (acceleration/movement profiling), `AUTONOMOUS_BLOCKING_ALARM_WARNING`,
  `IML_OUTPUT_ENABLED` (the immobilizer HW line — see below).
- **Thermal/diag**: `TCU_OVERTEMPERATURE`, `TCU_TEMP_TEST_INTERVAL_FACTOR`,
  `OPEN_CIRCUIT_DETECT_ENABLED`, various `*_ALARM_WARNING` event toggles.

These confirm the platform is a Continental **anti-theft / stolen-vehicle
tracker** repurposed for CARWINGS. For Chlorophyll, almost all of these are
**out of scope** (anti-theft, BUB, antenna tamper) — the relevant few are the
power/wake and reporting-interval coding, whose **default values live in NVM, not
the binary** `[TBD: read from a live unit's coding]`.

## Reporting trigger logic (`AcpEvHisReporter`)

`isTimeToSend` (`@0xA02945CC`) decides when to push an EV-history report
`[VERIFIED: decomp @0xA02945CC]`:

- A **periodic tick timer** drives the check; the cadence differs by ignition
  state (`repIntervalIgnOn` vs `repIntervalFactIgnOff`, in minutes — see units at
  `@0xA02947E0`).
- In **ignition-off**, it computes `time_diff = now − lastIgnOffTime` and reports
  only while `time_diff ≤ repTimeoutFact`; once that window expires it logs
  `no - timeout` and **stops reporting** — a deliberate battery-protection cutoff
  after the car is parked.
- Otherwise it returns `yes` (send). The immediate-send-on-change path exists too
  (`yes - even if at least one d…`).

Design lesson: the factory does **not** report indefinitely while parked — it
reports on a timer for a bounded window, then goes silent. Chlorophyll should
mirror this for the <5 mA standby goal (see [hardware.md](../hardware.md)).

## Modem power control (`AT+XPOW`) and wake budget

The modem's own sleep/power command is **`AT+XPOW=<mode>,<timeout>,<num_sp>`**
with ranges `mode (0–5)`, `timeout (0–65535)`, `num_sp (0–…)`
`[VERIFIED: decomp @0xA0245464 — XPOW handler grammar]`. Combined with the coded
wake budget (`POW_MAX_NAD_ACTIVATIONS`, `POW_NAD_ALWAYS_ON_MAX_TIME` in minutes,
`@0xA02E6A50`), this is how the factory bounds modem-on time. For Chlorophyll
this informs how to drive *our* LTE modem's sleep states for the power budget.

## Diagnostic trouble codes the TCU sets

Warning/DTC IDs (`ACP_WID_DTC*`) `[VERIFIED: strings]`: CAN comm error
(`DTCC`/`DTCCANC`), DCM internal (`DTCDCMI`), GPS antenna/module
(`DTCGPSA`/`DTCGPSM`), SIM (`DTCSIMC`), temperature (`DTCT`), USB comm
(`DTCUSBC`), VIN mismatch (`DTCVINN`), plus the Novanto→Nissan DTC mapping layer.
Not needed for Chlorophyll (no OBD diagnostics), but `DTCC`/`DTCUSBC` confirm the
TCU actively monitors CAN and USB link health.

## Connection lifecycle & keepalive

The TCP client is `BspSocket`/`NovSocket` over lwIP `[VERIFIED: strings]`:
create → **DNS resolve by hostname** (`gethostbyname_async`, `start DNS search
for >%s<`) → `connect` → `connected successfully`, with a
`check_socket_timeout_handler` and `ACP_RETRY_MAX_TIMES` retry bound. So the
server address may be a **hostname**, not only an IP — useful for pointing the
replacement at a self-hosted OpenCARWINGS by name.

There is an application-level **CARWINGS keepalive**: `AcpKeepAlive` request /
`AcpKeepAliveReply` (the reply re-checks the vehicle descriptor)
`[VERIFIED: strings]`. Combined with lwIP `TCP_KEEPALIVE`, this is how long
sessions stay alive — our client should answer/issue keepalives to hold the
session, see [protocol-server.md](protocol-server.md).

## GPS source

GPS can come from an **internal modem GPS** (`AT+XLGPOS`, `AT+XLGNMEA` — the
Infineon location engine), gated by `CODING_ID_GPS_INTERNAL_GPS_EQUIPPED`; if it
reads 0 the firmware logs `No GPS position available!` `[VERIFIED: strings]`. The
navi-supplied position (`navi info`, parsed by `EvAcpHandler @0xA02F3A10`) is a
**separate** path. Whether our AZE0 unit has the internal GPS populated is
`[TO CONFIRM: read CODING_ID_GPS_INTERNAL_GPS_EQUIPPED on a live unit]`. For
Chlorophyll, the ESP32 side can supply its own GNSS or rely on the navi feed.

## Provisioning flow (SMS activation)

`AcpConnSetupSrv` provisions the unit over SMS `[VERIFIED: strings]`: a **first
SMS** carries the `authentication key` (`procFirstSms`), a **second SMS** carries
GPRS credentials — `APN address`, `APN login`, `APN password` — plus server
config (`storeRecGprsData`). There are explicit **activation / deactivation**
requests (`procActReq` / `procDeactReq`). This is why **55230 / the server is not
hardcoded** (it is provisioned), and matches the type-5 CONFIG packet we decoded.
The replacement simply hardcodes its own server and skips the SMS-activation
dance.

## Full-image pass (Zword, 2026-12)

The whole 16 MB dump (`nissan-leaf-tcu@0839d9de`, `firmware-06.42/`) was then
decompiled with Zword (39,238 functions) and radare2, and the modules that
matter to a replacement were read function by function. The results are the
`stock-tcu-*` pages: [platform](stock-tcu-platform.md),
[configuration](stock-tcu-coding.md), [power/wake](stock-tcu-power-wake.md),
[server session](stock-tcu-session.md), [EV applications and report
bodies](stock-tcu-ev-apps.md), [SMS wake-up](stock-tcu-sms.md), plus the
rewritten [protocol-navi-usb.md](protocol-navi-usb.md) and
[evcan-telemetry.md](../evcan-telemetry.md). Notable corrections to the notes
above are marked "update 2026-12".

## Toolchain

The 2026-12 pass used Zword 0.2.6 (decompiler) with radare2 5.9.8 for raw
disassembly; the original scripts are under `tools/tcu_re_scripts/`. Earlier:

Ghidra 12.1.2 headless is set up locally (`~/ghidra`, JDK 25) and driven from
scripts (`tools/ghidra_scripts/XrefDecompile.java`: keyword → string xref →
decompile). The Ghidra project lives under `tools/ghidra_proj/` (gitignored —
it embeds the proprietary binary). Capstone is also available for quick
disassembly without a full Ghidra import.

## What would still need deeper work

The application/protocol layer of this dump is now broadly mined (server
protocol, auth, power/wake, reporting, navi USB, app↔S12 IPC, coding surface,
connection/keepalive, provisioning). The remaining gaps are mostly **not in this
binary**:

- **Raw EV-CAN IDs/bitrate** — in the S12, not the dump; cross-checked
  against two public Leaf CAN sources (update 2026-12, see
  [evcan-telemetry.md](../evcan-telemetry.md)) — still `[TO MEASURE: sniff]`
  before anything is wired to a frame.
- **USB interface and endpoint map** — VID/PID are resolved (update 2026-12),
  the full map needs a capture (see [protocol-navi-usb.md](protocol-navi-usb.md) §10).
- **Coding/NVM default values** — resolved from the factory template (update
  2026-12, see [stock-tcu-coding.md](stock-tcu-coding.md) §6).
- The **EV telemetry data path** — fully mapped (update 2026-12): signal
  catalogue in [evcan-telemetry.md](../evcan-telemetry.md), report bodies and the
  EV block bit layout in [stock-tcu-ev-apps.md](stock-tcu-ev-apps.md).
- GDC body bit-packing — read from the encoder (update 2026-12); the stock
  layout differs slightly from OpenCARWINGS' parser, see
  [stock-tcu-ev-apps.md](stock-tcu-ev-apps.md). The Phase-0 client keeps
  OpenCARWINGS' layout.

# Original TCU — power management and wake-up

How the stock TCU (Continental "Novanto", SW 06.42R) keeps its 2G baseband
powered off most of the time, what wakes it, and how often it is *allowed* to
wake — the behaviour baseline for Chlorophyll's ESP32-S3 + LTE standby model
(target: **< 5 mA average** with the car asleep, see [hardware.md](../hardware.md)).

> **Provenance.** Same full-image static analysis as
> [stock-tcu-platform.md](stock-tcu-platform.md): decompiled code and
> disassembly of the public 06.42R dump, addresses are function entries
> (`0xA0…`, ARM/Thumb at 0xA0000000+). No firmware bytes are redistributed.
> Coding parameter **defaults** are not repeated here — see
> [stock-tcu-coding.md §6](stock-tcu-coding.md).

## Summary

- The unit is two computers: an always-on Freescale **S12** companion (with a
  PIC power supervisor) and the S-GOLD2 **baseband** ("NAD") holding all
  applications and the modem
  `[VERIFIED: decomp @0xA03F795C, @0xA042A310; platform @stock-tcu-platform.md]`.
- The baseband runs a Rhapsody-style state machine (`PowerManagementSrv`,
  trace prefix `PwrMgmt:`) with states WaitForIpcLink → PreconditionFullfilled
  → ACC/IGN-on or "Normal Operation Mode" (NAOM) → OffMode → Termination
  `[VERIFIED: decomp — trace strings "PwrMgmt:  WaitForIpcLink State enter",
  "Action on entry of state OffMode in PowerManagementSrv:" @0xA04FBDB4]`.
- The modem's right to wake is a **coded budget**: a persisted activation
  counter vs `POW_MAX_NAD_ACTIVATIONS`, and an always-on time cap
  `POW_NAD_ALWAYS_ON_MAX_TIME` whose *remaining* value survives resets in NVM
  `[VERIFIED: decomp @0xA02B9AB0, @0xA025E1BC]`.
- Wake sources: ACC/ignition GPIOs, the periodic (activity/tracking) tick,
  activation/SMS wakes, diagnostic sessions, and S12 "stay awake" flags
  (CAN/diag) in its state report `[VERIFIED: decomp @0xA03F795C]`.
- On shutdown the baseband saves its state to NVM, broadcasts per-service
  shutdown events, reports its power state to the S12 (final value 8) and asks
  to be powered down ("Powering down via PIC/S12 in state OffMode")
  `[VERIFIED: decomp @0xA02B98B0, @0xA0282044, @0xA02B9924]`.

Related pages: [stock-tcu-platform.md](stock-tcu-platform.md) (hardware,
IPC framing) · [stock-tcu-coding.md](stock-tcu-coding.md) (parameter defaults)
· [stock-tcu-session.md](stock-tcu-session.md) (server session) ·
[stock-tcu-sms.md](stock-tcu-sms.md) · [stock-tcu-ev-apps.md](stock-tcu-ev-apps.md)
· [evcan-telemetry.md](../evcan-telemetry.md) · [hardware.md](../hardware.md) ·
[firmware-findings.md](firmware-findings.md).

## 1. Architecture — who sleeps, who wakes

| Part | Power domain | Role |
|---|---|---|
| S12 (MC9S12XEQ512) + PIC | always on (battery) | reads ignition/ACC sense, EV-CAN and 12 V, owns the RTC/periodic wake, gates the baseband's supply on request |
| Baseband (NAD, S-GOLD2) | switched | applications + 2G modem; off unless the S12 powers it |

`[VERIFIED: decomp — "Powering down via PIC/S12 in state OffMode" @0xA04FBE78;
IPC link gate `link_state == 8` in the sender @0xA038E90C]`

The two talk over a UART IPC ("usif_s12", framing in
[stock-tcu-platform.md](stock-tcu-platform.md)). Messages relevant here:

| Op | Direction | Meaning |
|---|---|---|
| 0x81 | BB → S12 | power/state report, 6 bytes `[VERIFIED: decomp @0xA02C3258]` |
| 0x8F | BB → S12 | car-voltage state `[VERIFIED: decomp @0xA028EADC]` |
| 0x02 | BB → S12 | set transport mode (before a diagnostic shutdown) `[VERIFIED: decomp @0xA028EC28]` |
| 0x85 | BB → S12 | request CAN active/inactive (EV apps) `[VERIFIED: decomp @0xA02F502C]` |
| 0x84 / 0x85 (service 2) | BB → S12 | "send IPC DCM Wakeup Sleep Request message with value: %d" / "… Wakeup Signal Request …" `[VERIFIED: decomp @0xA042A310, @0xA042A414]`; payload semantics `[TBD]` |
| state report | S12 → BB | byte 5 bit 4 = "Stay awake CAN", bit 5 = "Stay awake diag" `[VERIFIED: decomp @0xA03F795C]` |

A send that fails (link down) is buffered in the power-IPC service for retry
`[VERIFIED: decomp @0xA02C3258 (0x81), @0xA028EADC (0x8F), @0xA028EC28 (0x02),
@0xA02F502C (0x85)]`; the flush on link re-establish is `[TBD]`.

## 2. State machine

Rhapsody-generated; only two states print enter/exit traces, the rest are known
from "Action on entry of state …" traces and state-variable writes. State ids
below are the internal values (shown so the traces can be matched).

| State | Trace evidence | What the baseband does |
|---|---|---|
| WaitForIpcLink (0x12) | `"PwrMgmt:  WaitForIpcLink State enter"` | re-checks every 3 s whether the IPC-side preconditions are met; on timeout path falls through to Termination `[VERIFIED: decomp @0xA02840B8; 3000 ms literal]` |
| PreconditionFullfilled (0x14) | `"PwrMgmt:  PreconditionFullfilled State enter/exit"` | evaluates the wake reason; ACC/IGN on → ignition path, off → NAOM decision `[VERIFIED: decomp @0xA0283B84]` |
| ACC/IGN-on path (0x17/0x18) | — | refreshes the always-on budget in NVM, clears the SMS wait timer, activation counter and maintenance flag `[VERIFIED: decomp @0xA02E7E0C, @0xA02E7750]` |
| NAOM decision (0x1a) | — | loads the persisted activation counter; if the NAD may stay always-on → 0x1c, else counts an activation → 0x1b `[VERIFIED: decomp @0xA02BA0EC, @0xA02E7B80]` |
| OffMode (0x16) | `"Action on entry of state OffMode in PowerManagementSrv:"` | full shutdown sequence (§7) `[VERIFIED: decomp @0xA02B98B0]` |
| Termination (0x10) | `"Powering down via PIC/S12 in Termination State of PowerManagementSrv"` | final power-state report (value 8), then power-off; a second failing access logs "double access to PIC/S12 failed!" `[VERIFIED: decomp @0xA02B9924]` |
| NAOM timer (0x1f/0x20) | `"PwrMgmt:  Start Naom Timer"`, `"NAOM Timer expired."` | arms the always-on countdown; on expiry sets the shutdown flag `[VERIFIED: decomp @0xA025E1BC, @0xA02824C4]` |
| NOM (0x25/0x26/0x27) | — | normal-operation dispatcher: handles reset, CAN-active flags, coding changes, and the OFF-time / Not-Plug-In NVM countdowns `[VERIFIED: decomp @0xA025E81C, @0xA0282D28]` |

Guards (all read from decompiled code):

- **NAD always-on allowed** `[VERIFIED: decomp @0xA02B9784]`: false if the
  connection service holds the link ("false because of ConnSrv hold time"), if
  any of the 35 registered clients is STARTED ("false because client with id %d
  is still in state STARTED!"), if the telematics service is active, or if CAN
  is active ("false because of bCanActive").
- **Leaving NAOM allowed** `[VERIFIED: decomp @0xA02B9FC0]`: false while the
  tracking-family clients (Tracking App, PAYD Pos App, FleetMgmt App, Tracking
  Srv) are STARTED, the telematics service is active ("leavingNomAllowed: false
  because telematics service is still active!") or a call is running
  ("… CALL service is still active!").
- **OffMode reasonable** `[VERIFIED: decomp @0xA02B9DB4]`: the next activity
  tick must be at least `TRACKING_MIN_TIME_FOR_OFM` away ("OFM not reasonable:
  next timeout = %u, min time for OFM = %u"); blocks while the telematics
  service, CAN, or the provisioning / OTA-config / alarm clients are running.

```
 power-on (S12 wakes NAD: ACC/IGN, tick, SMS/activation, diag)
      │ wake-reason precondition check
      ▼
 WaitForIpcLink ──IPC ok──► PreconditionFullfilled ──ACC/IGN on──► ignition path
  (3 s re-check;                  │ exit
   timeout → Termination)         └ ACC/IGN off ──► NAOM decision
                                                        │ always-on allowed?
                                     no ► count activation   yes ► NAD stays on
                                                        │
                   NAOM ◄── timers, reset, CAN, coding, SMS
                     │ NAOM timer expired / budget exhausted / nothing busy
                     ▼
        OffMode ──► Termination ──► power off via S12 ──► (asleep until next wake)
```

## 3. Wake sources

| Source | How it reaches the baseband |
|---|---|
| ACC / ignition | debounced GPIO edges inside the baseband (§6), self-events `evAccOn`/`evAccOff`/`evIgnOn`/`evIgnOff` plus a broadcast event carrying both levels `[VERIFIED: decomp @0xA0368BAC, @0xA0368A4C]` |
| Periodic tick | RTC alarm programmed at OffMode entry when `PERIODIC_WAKEUP_FROM_OFF_MODE` is set: "Next wakeup will caused by activity tick at %s." / "… tracking tick …" `[VERIFIED: decomp @0xA02E7A64]` |
| Activation / SMS | counted as a NAD activation (§4); SMS handling in [stock-tcu-sms.md](stock-tcu-sms.md) |
| Diagnostics | S12 "stay awake diag" flag (bit 5 of its state report) `[VERIFIED: decomp @0xA03F795C]` |
| CAN activity | S12 "stay awake CAN" flag (bit 4) plus a CAN-active event that sets the internal `bCanActive` flag `[VERIFIED: decomp @0xA03F795C, @0xA0282D28]` |
| Server reachability | not a wake source by itself — the S12 wakes the NAD, the session then connects `[TO CONFIRM: inference — no inbound-IP wake is visible in the baseband code]` |

The wake *reason* is read from the OS/reset-reason object at startup and
logged as "NVM shutdown reason: %d" / "PID startup reason: %d" / "New startup
reason, bStartupFromOFM: %d"; a start "from OFM" (the OffMode timer) is
remembered as a separate flag `[VERIFIED: decomp @0xA02E7544, @0xA02E7470]`.

## 4. Wake budget

The exact rule `[VERIFIED: decomp @0xA02B9AB0]`:

- an activation counter is incremented once per NAD activation that is not an
  always-on continuation, with the reason logged: "Alarm active, Activations
  Counter = %d", "SVT active, …", "teleService active, …",
  "CLIENT_ID_PROVISIONING_APP, NAD Activations Counter = %d",
  "CLIENT_ID_OTA_CONFIG_APP, …" `[VERIFIED: decomp @0xA02E7B80]`;
- if `POW_MAX_NAD_ACTIVATIONS` is not 0xFFFF and the counter has reached it,
  a shutdown flag is set — the next evaluation goes straight to OffMode and the
  modem stays asleep until ACC/IGN on (which clears counter and flag)
  `[VERIFIED: decomp @0xA02E7B80 tail, @0xA02E7750]`;
- the counter is persisted in NVM across power cycles ("PwrMgmt: Load/Clear/
  Save wakeup times …" traces) `[VERIFIED: decomp @0xA02E78A8, @0xA02E7750]`.

The always-on time works the same way `[VERIFIED: decomp @0xA025E1BC,
@0xA0282D28, @0xA02E7E0C]`:

- `POW_NAD_ALWAYS_ON_MAX_TIME` (minutes) is the budget; the *remaining* value
  is stored in an NVM record guarded by a magic word (0x12345678).
- While off (and on every reset during an off period) the remaining minutes are
  decremented by the elapsed time ("Reset----rest time:%d,diff_time: %d");
  at zero the magic word is cleared ("PwrMgmt: OFF Timer Out, Clear Magic
  Flag, restore OFF TIME SAVE NVM OK").
- On ACC/IGN on the record is refilled with the coded value; on NAOM entry a
  valid record restores the *remaining* value instead ("No valid magic Flag in
  Save NVM, use original value (%d)") — resets never refill the budget.
- When the coded value is 0xFFFF, the factory default, the budget comes from a
  table indexed by `POWER_MODE` (0x1F7), in minutes (update 2026-12):

  | POWER_MODE | Minutes | Duration |
  |---|---|---|
  | 0 (factory default) | 20160 | 14 days |
  | 1 | 2880 | 2 days |
  | 2 | 43200 | 30 days |
  | 3 | 65535 | 45.5 days, the largest value |

  `[VERIFIED: disasm @0xA02E6BE0; bytes @0xB00128B4 in the expanded RAM image]`.
  So with factory settings the modem should stop staying on after the car has
  been parked for **two weeks** `[TO CONFIRM: inference]`.
- The in-memory NAOM timer is armed for the remaining value; expiry sets the
  same shutdown flag as the budget ("NAOM Timer expired.").

Consequence for the replacement `[TO CONFIRM: inference — behaviour is the
design intent]`: a dead or discharged car battery must not be drained by
unbounded reporting; once the budget is exhausted only the car itself (ACC/IGN
or a workshop session) may bring the modem back.

## 5. Timers and coding parameters

All values are read at startup and re-read on coding change
`[VERIFIED: decomp @0xA02E6A50; change event → reader via the NOM dispatcher
@0xA0282D28]`. Defaults in
[stock-tcu-coding.md §6](stock-tcu-coding.md).

| ID | Name | Unit | Rule / consumer |
|---|---|---|---|
| 0x146 | `POW_NAD_ALWAYS_ON_MAX_TIME` | minutes | stored as ms × 60000; 0xFFFF = use the `POWER_MODE` table (budget section above); NAOM timer + persisted countdown `[VERIFIED: decomp @0xA02E6A50]` |
| 0x147 | `POW_MAX_NAD_ACTIVATIONS` | activations | valid 1..120 else clamped to 120; vs persisted counter `[VERIFIED: decomp @0xA02E6A50, @0xA02B9AB0]` |
| 0x14A | `POW_PERIODIC_WAKUP_TIME` | minutes | periodic tick interval (stored × 60); 0xFFFF = effectively off `[VERIFIED: decomp @0xA02E6A50]` |
| 0x14B | `PERIODIC_WAKEUP_FROM_OFF_MODE` | bool | enables the RTC alarm programming at OffMode entry; falls back to 1 on read failure `[VERIFIED: decomp @0xA02E6A50, @0xA02E7A64]` |
| 0x14C | `WAITING_TIME_FOR_SMS` | minutes (stored × 60 s) | SMS wait window after a wake; cleared on ACC/IGN on `[VERIFIED: decomp @0xA02E6A50, @0xA02E7750]`; timer-arming call `[TBD]` |
| 0x190 | `GPRS_IDLE_TIMEOUT` | minutes (× 60000 ms) | GPRS idle disconnect in the connection service `[VERIFIED: decomp @0xA0259A30]` |
| 0x1EF | (min time for NAOM) | seconds | minimum NAOM duration, read by the tracking service ("Minimum time for NAOM = %d") `[VERIFIED: decomp @0xA0299FD4]` |
| 0x1F0 | `TRACKING_MIN_TIME_FOR_OFM` | minutes (× 60 s) | OffMode entry guard: next tick must be at least this far away `[VERIFIED: decomp @0xA02E6A50, @0xA02B9DB4]` |
| 0x1F7 | `POWER_MODE` | enum 0..3 | power-mode byte in the 0x81 report; selects the always-on time when 0x146 is 0xFFFF: 0 = 14 days, 1 = 2 days, 2 = 30 days, 3 = 65535 min; 4/5 = FOTA download/mode and lock further changes ("onStateReportSend() new power mode ignored %s active") `[VERIFIED: decomp @0xA028E904]` |
| 0x1F8 | `NAD_POWER_ACT` | bool | set with ACC/IGN off → forced shutdown/reset request `[VERIFIED: decomp @0xA02E6A50]` |
| 0x143 / 0x144 | `VEHICLE_BATTERY_UNDERVOLTAGE` / test interval factor | raw / factor | car 12 V thresholds (§8) `[VERIFIED: decomp @0xA02BB1C0]` |
| 0x141 / 0x142 | `BUB_UNDERVOLTAGE` / interval factor | — | back-up battery monitor (e-call), separate from the car 12 V `[VERIFIED: decomp @0xA02B3D98]` |

Code-visible timers: NAOM re-ping 600000 ms; WaitForIpcLink re-check 3000 ms;
0x8F resend 5000 ms; network search every 10 s (IGN ON) / 240 s (IGN OFF)
`[VERIFIED: decomp @0xA025F388 — literals 0xA / 0xF0]`. Registration give-up
timeouts exist as RecoverySrv monitors ("GPRS not registered, timeout…",
"… restart") but their constants are `[TBD]`.

## 6. Ignition / ACC detection

**Correction to earlier notes** (also in
[firmware-findings.md](firmware-findings.md)): the `ACC Service:` traces are
the **accelerometer service** — an I2C sensor whose wake-on-motion thresholds
(setWakeUpThreshold, interrupt enable) feed MotionSrv / SVT alarms. They have
nothing to do with the ignition ACC line
`[VERIFIED: decomp @0xA030FA50 — writes I2C registers 0x22/0x23/0x34..0x36;
MotionSrv CODING_ID_ACC_* traces]`.

The real inputs are GPIOs debounced inside the baseband
`[VERIFIED: decomp @0xA03BDD54, @0xA025CCB8]`:

- pin ids 0x7C (ACC) and 0xA0 (ignition, "PIN_IGN_SENSE"); a level change arms
  a one-shot debounce, and the applied state is only sent if no further edge
  is pending ("ACC OFF,PIN_IGN_SENSE==0").
- ACC additionally requires a stable count before acting ("ACC on(%d),off(%d),
  %d," with counts ≥ 4) `[VERIFIED: decomp @0xA0282B20]`.
- On application the baseband broadcasts the new levels to all apps
  (`evAccOn`/`evAccOff`/`evIgnOn`/`evIgnOff` — consumers log e.g.
  "BubSrv::onIgnitionState: curIgnState=%d; newIgnState=%d") and reports them
  to the S12 ("sendICpuPowerStateReport() state report success/failed %s %s %d")
  `[VERIFIED: decomp @0xA0368BAC, @0xA0368A4C, @0xA036891C]`.
- Ignition on clears the SMS wait window and the wake budget counters; ignition
  off schedules a delayed off-event `[VERIFIED: decomp @0xA02E7750,
  @0xA02824E8]`.

NVM items the machine maintains `[VERIFIED: decomp @0xA0282D28, @0xA02828E0,
@0xA03147E8, @0xA0314718]`:

| Record | Content |
|---|---|
| OFF TIME SAVE | [magic u32 = 0x12345678][remaining always-on minutes u32] — the "Magic Flag" of the traces |
| PLUGIN TIME SAVE | the "Not Plug In Timer" countdown, decremented on reset while the car is unplugged ("Not Plug In Timer----plug time:%d,diff_time: %d"); its initializer is `[TBD]` |
| wakeup times | the NAD activation counter (§4) |
| shutdown reason | last start-up reason (values 0..2; "Write of shutdown reason to NVM failed!") |
| maintenance flag | diagnostic maintenance mode, cleared on ignition on |
| last IGN OFF time | date/time of the last ignition-off, saved for the tick bookkeeping |

## 7. Car-voltage supervision

The S12 measures the 12 V rail; the baseband classifies the value and reports
a **state** back over IPC 0x8F.

Measurement `[VERIFIED: decomp @0xA02BB564 — "DiagContinuous::
onMeasReadCarVoltResult: volt=%d, carBatLowVoltThreshold=%d"]`:

| Reading | Classification |
|---|---|
| < 400 (raw) | severely low |
| < coded threshold (0x143) | low |
| 400 … 1820 (raw) | normal |
| > 1820 (raw) | over-voltage → separate fault path ("DiagContinuous::procCarHighVolt") |

Raw-to-volt scaling `[TBD]`; test interval from factor 0x144.

Reporting state machine (`ipcSrvPowerCarVoltSend`, states Idle / Resend / Run)
`[VERIFIED: decomp @0xA028ED0E, @0xA0266724]`:

- a state change sends `[0x8F][seq][state][seq echo][0][0]` (6 bytes) and
  enters Resend with a **5000 ms** timer;
- each timeout re-sends the last frame ("resendCarVolt2S12() send via IPC,
  carVolt is 0x%x,Seq = 0x%x");
- an acknowledgement whose sequence matches ends the cycle (Run); the state
  machine also idles on ignition off.

The same service carries the power/state report 0x81
(`[0x81][seq][power mode][flags][0][0]`) with the same seq/ack discipline
`[VERIFIED: decomp @0xA02C3258]`; the flag bits' exact meaning is `[TBD]`
(candidates: transport mode / stay-awake CAN / stay-awake diag).

## 8. Shutdown sequence

OffMode entry, in order `[VERIFIED: decomp @0xA02B98B0, @0xA02E76A0,
@0xA02E7A64, @0xA033E170]`:

1. report power state 0 to the S12;
2. write the shutdown reason to NVM and commit;
3. program the periodic-wake RTC alarm (if 0x14B set);
4. stop the registered clients (except the set kept alive when periodic wake is
   disabled), logging "STOP of Client %d failed (%s)!" on errors;
5. "Trigger NVM commit.";
6. broadcast `evShutdown` plus the per-service shutdown events (~22 events, one
   per service) `[VERIFIED: decomp @0xA028206C]`;
7. hand over: "Powering down via PIC/S12 in state OffMode" → power-off request
   to the S12/PIC `[VERIFIED: decomp @0xA0282044, @0xA02B9838]`.

The diagnostic variant first asks the S12 for transport mode ("turnOffSGold:
setTransportMode enable failed!" on failure, "Powering down via PIC/S12 in
state TransportMode …") `[VERIFIED: decomp @0xA028EC28]`.

What stays alive: the S12/PIC only — they cut the baseband supply and own the
RTC wake. The pre-sleep programming of the S12 (wake masks, tick timers) is
`[TBD]` — the S12 firmware is not in the dump
([stock-tcu-platform.md](stock-tcu-platform.md)); the visible levers are the
0x81/0x8F reports, the 0x84/0x85 wakeup requests and the coded intervals.

## 9. What the replacement must implement

Standby budget checklist for the ESP32-S3 + LTE design
([hardware.md](../hardware.md)):

1. Sleep by default; wake on ACC/IGN GPIO edge (debounced, delayed-off),
   periodic RTC tick, modem RI (SMS), and a diagnostic/server trigger.
2. Implement the wake budget: persist an activation counter + the remaining
   always-on minutes (with the same survive-resets semantics), refuse
   self-wakes beyond the budget, always honour ACC/IGN and diagnostics.
3. Program the periodic wake in the always-on companion (ESP32 deep-sleep timer
   or PMIC RTC), honour `PERIODIC_WAKEUP_FROM_OFF_MODE` and the
   `TRACKING_MIN_TIME_FOR_OFM` guard (skip ticks that are too close), recalc on
   time changes.
4. Keep the SMS wait window (`WAITING_TIME_FOR_SMS`, default 3 min) after a
   non-ACC wake; clear it on ACC/IGN on.
5. Mirror the 0x8F discipline: send the car-voltage state on change, resend
   every 5 s until acknowledged, classify with the 0x143 threshold.
6. Shutdown order: save reason → program periodic wake → stop tasks → commit
   NVM → broadcast shutdown → final power-state report → cut power, keeping the
   companion alive.
7. Bound network registration attempts; on failure sleep instead of burning
   the always-on budget (the stock search periods are 10 s IGN ON / 240 s IGN
   OFF).
8. Do not map `ACC Service` traces to the ACC line (§6).

## 10. Open items

- S12-side wake masks/timers programmed before power-down — needs the S12
  firmware or bus captures `[TBD]`.
- Payload semantics of the DCM Wakeup Sleep/Signal requests (0x84/0x85) `[TBD]`.
- Flag bits of the 0x81 report; 0x8F state enum names; raw-to-volt scaling `[TBD]`.
- Registration give-up timeouts and GPRS idle consumer behaviour `[TBD]`.
- Per-POWER_MODE always-on table: resolved (update 2026-12), see the budget section.
- Not-Plug-In timer initializer `[TBD]`.
- Debounce duration of the ACC/IGN GPIOs (ids visible, value not) `[TBD]`.
- Flush of buffered IPC frames on link re-establish `[TBD]`.

## Evidence index

| Address | Role |
|---|---|
| 0xA02E6A50 | reads all power coding parameters into runtime fields |
| 0xA02B9AB0 / 0xA02E7B80 | wake-budget check / activation counter |
| 0xA02B9784 / 0xA02B9FC0 / 0xA02B9DB4 | always-on, leave-NAOM, OffMode guards |
| 0xA025E1BC / 0xA02824C4 | NAOM timer machine / expiry |
| 0xA0282D28 | NOM dispatcher: NVM countdowns (OFF time, plug timer), CAN flags, coding change |
| 0xA02840B8 / 0xA0283B84 / 0xA025EB30 | WaitForIpcLink handler / PreconditionFullfilled exit / transition |
| 0xA0283888 / 0xA02B9AD4 | activity-tick machine / tick recalculation |
| 0xA02B98B0 / 0xA02B9924 / 0xA0282044 | OffMode entry / Termination / turnOffSGold |
| 0xA02E76A0 / 0xA028206C | client-stop loop / shutdown event broadcast |
| 0xA02E7A64 / 0xA02E7544 / 0xA02B976C | periodic wake programming / start-up reason decode / precondition check |
| 0xA0314718 / 0xA033E170 / 0xA03147E8 | NVM: start-up reason, shutdown reason, maintenance flag |
| 0xA02E7750 / 0xA02E7E0C | ignition-on clears / always-on budget refill |
| 0xA0368BAC / 0xA0368A4C / 0xA03BDD54 / 0xA025CCB8 | ACC/IGN apply, debounce, broadcast |
| 0xA036891C | power/state report sender (to the S12 service) |
| 0xA02C3258 / 0xA028EADC / 0xA02C31AC / 0xA028EC28 | IPC 0x81 / 0x8F send / 0x8F resend / 0x02 |
| 0xA028ED0E / 0xA0266724 / 0xA0266A20 | car-voltage FSM and dispatcher |
| 0xA02BB564 / 0xA02852EC / 0xA02BB1C0 | 12 V measurement thresholds / over-volt / coding read |
| 0xA03F795C | S12 state report: stay-awake CAN (bit 4) / diag (bit 5) |
| 0xA042A310 / 0xA042A414 | DCM wakeup sleep / signal requests |
| 0xA038E90C | IPC send with link-established gate |
| 0xA0259A30 / 0xA025F388 / 0xA0299FD4 | GPRS idle timeout / network search periods / NAOM minimum |
| 0xA030FA50 | accelerometer service thresholds (NOT ignition ACC) |

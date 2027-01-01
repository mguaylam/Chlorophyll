# Nissan Leaf TCU (DCM, SW 06.42R) — Power management / wake-up specification

Scope: PwrMgmt / PowerManagementSrv, IPC power service (baseband ↔ S12), ignition/ACC handling,
car-voltage supervision, wake budget. For the Chlorophyll ESP32-S3 replacement.
Status markers: [D] read in pseudocode/disassembly (function address given); [I] inferred (from what);
[?] not determined. "obj" fields are the Rhapsody-generated object layout, quoted for reference only —
the replacement only needs the *behaviour*.

---

## 1 Summary

The TCU is two computers: the S-GOLD2 baseband ("NAD", all apps, modem) and an always-on Freescale
MC9S12XEQ512 ("S12"/"PIC" [O: NOTES §13]) linked by UART4 with MDF framing ("usif_s12" IPC,
NOTES §5). The S12 owns the car interface (EV-CAN, ignition/ACC sense, 12 V measurements, RTC wake)
and keeps the baseband powered down most of the time. The baseband's `PowerManagementSrv`
(Rhapsody OXF machine, traces `PwrMgmt:` / `PowerManagementSrv`) decides when the NAD may be on,
how often it may be re-activated (a coded wake *budget*), and when to power off
("Powering down via PIC/S12 in state OffMode" [D: sub_a0282044]).

Key numbers (all coded = read from coding at runtime, §5): at most `POW_MAX_NAD_ACTIVATIONS`
activations (NVM-persisted counter), `POW_NAD_ALWAYS_ON_MAX_TIME` minutes always-on cap
(persisted countdown), `POW_PERIODIC_WAKUP_TIME` minutes periodic wake (RTC alarm in the S12),
`WAITING_TIME_FOR_SMS` minutes awake waiting for an SMS.

Correction vs. the Chlorophyll repo docs: `ACC Service: setWakeUpThreshold/enableWakeUPInterrupt`
is the **accelerometer service** (I2C sensor, wake-on-motion for SVT/tamper), **not** the ignition
ACC line. Evidence: sub_a030fa50 writes I2C registers 0x22/0x23/0x34..0x36 and prints
"ACC Service: setWakeUpThreshold HPc=%d" (string 0xa030fa9c); MotionSrv reads CODING_ID_ACC_*
(traces 0xa04fb04c..0xa04fb418, "MotionSrv::isAccEquipped", "SVT Motion detected - acc").
The ignition ACC is a GPIO ("PIN_IGN_SENSE") handled by PwrMgmt itself (§6).

## 2 Architecture (who sleeps, who wakes)

```
 12 V battery ──► S12 (MC9S12XEQ512, always on)
                   │  owns: EV-CAN/CAR-CAN, ignition & ACC sense GPIOs, 12 V measure,
                   │        RTC/periodic wake, NAD power switch
                   │ UART4 "usif_s12" IPC, MDF framing, additive checksum (NOTES §5)
                   ▼
                 NAD (S-GOLD2 baseband, this firmware) — off unless powered by S12
                   ├── PowerManagementSrv/PwrMgmt state machine (§3)
                   ├── IpcSrvPowerMgmt: 0x81 state report, 0x8F volt state, 0x02 transport mode (§4/§7)
                   └── 35 wake-budget clients (§4)
```

- IPC link state at ipc obj+0xD8; `ipc_send` sub_a038e90c [D] refuses with
  "IpcSrv sendMessage (NO LinkEstablished)" unless `link_state == 8` (return 0 = failure,
  >0 = bytes written).
- Failed 0x81/0x8F/0x02/0x85 sends are buffered for retry in the IpcSrvPowerMgmt object
  (0x81 → +0x6f, flag +0x75 [D: sub_a02c3258]; 0x8F → +0x76, flag +0x7c [D: sub_a028eadc];
  0x02 → +0x7d, flag +0x83 [D: sub_a028ec28]; 0x85 → +0x68, flag +0x6e [D: sub_a02f502c])
  [I: flushed on link re-establish; flush code not located — ?].
- Baseband → S12 sleep requests: IPC service type 2 ops 0x84 "send IPC DCM Wakeup Sleep Request
  message with value: %d" and 0x85 "send IPC DCM Wakeup Signal Request message with value: %d"
  [D: sub_a042a310 / sub_a042a414; callers indirect (platform API), value semantics ?].
- Modem sleep is additionally driven via the AT layer (AT+XPOW handler 0xa0245464 [O: NOTES §9],
  covered by the repo docs).

## 3 State machine

Rhapsody OXF machine. Only two states print enter/exit traces (`PwrMgmt:  WaitForIpcLink State
enter/exit`, `PwrMgmt:  PreconditionFullfilled State enter/exit`); the rest are known from
"Action on entry of state X in PowerManagementSrv:" traces and state-id writes at obj+0x210/214
(root), obj+0x220/224 (NAOM timer), obj+0x230/234 (NOM), obj+0x240/244 (ACC/IGN debounce),
obj+0x260/264 (wake retry), obj+0x268/26c (activity tick).

| id (field) | name (evidence) | behaviour |
|---|---|---|
| 0x10 | Termination — "Powering down via PIC/S12 in Termination State of PowerManagementSrv" [D: sub_a02b9924] | stop clock obj, final `sendICpuPowerStateReport(state=8, acc\|ign, ack=0)` [D: sub_a036891c], power down via S12; failure → "In Termination State …: double access to PIC/S12 failed!" |
| 0x12 | WaitForIpcLink — traces [D: sub_a02840b8] | if IPC preconditions fail: arm re-check timer obj+0x158 = 3000 ms (0xbb8, id 0x1606 [D: literals 0xa028423c/0xa0284240]); IPC events 0x4971/0x4972 → precondition check sub_a02b976c → ok: 0x14 else stay; default → 0x10 (power off) |
| 0x14 | PreconditionFullfilled — traces [D: transition sub_a025eb30; exit sub_a0283b84] | entry: stopClients(1,1) + power-state byte obj+0xc1 = 2 [D: sub_a02b987c]; exit: ACC\|IGN on → ACC/IGN-ON actions sub_a02e7e0c (0x17/0x18); off → sub_a02b9d1c + sub_a02ba0ec (NAOM decision 0x1a → 0x1b/0x1c) |
| 0x16 | OffMode — "Action on entry of state OffMode in PowerManagementSrv:" [D: sub_a02b98b0] | full sequence in §8 |
| 0x17/0x18 | ACC/IGN-ON path [D: sub_a02e7e0c tail] | save coded OFF-time to NVM rec 0x45, then sub_a02e7750 ("IGN ON, clear SMS timer": stop SMS timer, clear maintenance flag, counter=0, shutdown flag=0) |
| 0x1a | NAOM decision [D: sub_a02ba0ec] | load wakeup counter (NVM rec 0x48), isNADAlwaysOnOK(force=obj+0xc2) ? 0x1c : 0x1b |
| 0x1b | activation counted [D: sub_a02e7b80] | increment counter + reason trace; stop SMS timer; then re-evaluate (sub_a02b9ab0 / 0x16 if shutdown due) |
| 0x1c | NAD stays always-on [D: sub_a02e7de0] | clear ConnSrv hold flag, restart SMS-wait timer |
| 0x1d | — [D: sub_a0283d60] | power-state byte obj+0xc1 = 4 + state report |
| 0x1f/0x20 | NAOM timer machine [D: sub_a025e1bc] | start: "PwrMgmt:  Start Naom Timer", read RTC (traces "Reset Date --Y:%d,M:%d,D:%d" / "Reset Time--Hour:%d,Min:%d"), restore remaining OFF-time from NVM rec 0x45 by magic flag, arm timer obj+0x160; expiry → sub_a02824c4 "NAOM Timer expired." → shutdown flag obj+0xc3 = 1; event → back |
| 0x2c/0x2d | ACC/IGN debounce [D: sub_a025ccb8] | PIN edge → 0x2d + timer obj+0x16c; timeout → apply ACC/IGN (sub_a0368bac/sub_a0368a4c) + report |
| 0x25/0x26/0x27 | NOM machine [D: sub_a025e81c] | 0x26 = out of NOM; 0x27 = NOM, dispatcher sub_a0282d28 (timers, evReset); IPC event 0x4971 in NOM → 0x26 |
| 0x3c/0x3d/0x3e | wake retry [D: sub_a025e598] | 0x3e: timeout → re-send wake request (sub_a0281fa4) + re-arm 600000 ms (0x927c0 [D: 0xa025e804]); IPC-link events end it |
| 0x40..0x43 | activity tick [D: sub_a025e8f0, sub_a0283888] | arm obj+0x17c for obj+0xb4 ms (ms to next tick); expiry → recompute (sub_a02b9ad4) + re-arm; "recalcWakeupTickNeeded"/"evSystemTimeChanged" paths |

Events: `evIgnOn`=0xfb4, `evIgnOff`=0xfb5, `evAccOn`=0xfb2 (ctor literals [D: 0xa02b0910/14,
0xa02b0940/44, 0xa0279500/04]), combined ACC/IGN state event 0xfa2 [D: sub_a02b0840], self
delayed ACC off/on (sub_a0365d1c/sub_a0365ce4, traces "send evAccOff"/"send evAccOn"),
`evReset`=0x2fd0, coding-changed=0x56b9, CAN active/inactive=0x0648/0x0647 (set obj+0xb9),
CALL-active flag event 0x4c9d, IPC-link pair 0x4971/0x4972, carVolt trigger/ack 0x64c/0x64d
[D: dispatchers]. Guards: `isNADAlwaysOnOK` sub_a02b9784, `leavingNomAllowed` sub_a02b9fc0,
OFM-entry check sub_a02b9db4, wake budget sub_a02b9ab0 (details §4).

State diagram (behavioural):

```
        power-on (S12 wakes NAD: ACC/IGN, periodic tick, SMS/activation, diag)
             │ wake-reason precondition check [D: sub_a02b976c]
             ▼
      WaitForIpcLink ── IPC ok ──► PreconditionFullfilled ── ACC/IGN on ──► ACC/IGN-ON (0x17/0x18)
 (3 s re-check, timeout│                    │ exit
  → Termination 0x10)  │                    └ ACC/IGN off ──► NAOM decision 0x1a
                       │                                      │ isNADAlwaysOnOK?
                       │                        no ► 0x1b count activation   yes ► 0x1c stay on
                       │                                      │
                       │        NOM 0x27 ◄── NOM events (timers, evReset, CAN, coding, SMS)
                       │           │  NAOM timer expired / budget exhausted (obj+0xc3)
                       │           │  leavingNomAllowed && OFM-reasonable && nothing busy
                       ▼           ▼
                    Termination 0x10 ◄──── OffMode 0x16 (periodic wake programmed, §8)
                       │ power down via PIC/S12
                       ▼
                 S12 cuts NAD power until next wake
```

## 4 Wake sources and wake budget

Wake reason = OS/reset-reason object (obj+0x1ac, vtable+8/+0x18) read at startup
[D: sub_a02e7470, sub_a02e7544, sub_a02b976c]. Decode [D: sub_a02e7544, traces
"NVM shutdown reason: %d", "PID startup reason: %d", "New startup reason, bStartupFromOFM: %d",
"New startup reason: %d"]:
- NVM shutdown reason (obj+0x12d): if == 4 (reset) → PID reason (NVM rec 0x1D, 1 byte, valid 0..2
  else 0 [D: sub_a0314718]) == 1 → new reason 3 else 2.
- PID reason ∈ {0,1}: obj+0xbc (`bStartupFromOFM`) = (PID == 2) — "woken by the OFF-mode timer" [I].
- `bStartupFromOFM` gates a self-event [D: sub_a02b9d1c] and the OFM guards [D: sub_a02b9db4].

Wake budget rule [D: sub_a02b9ab0]:
```
if (POW_MAX_NAD_ACTIVATIONS != 0xffff && activationCounter >= max) shutdownFlag = 1;
```
- Counter obj+0xf8, persisted in NVM record 0x48 ("wakeup times", 1 byte) [D: sub_a02e78a8
  "Load wakeup times failed", sub_a02e7750 "Clear wakeup times failed" + counter=0,
  sub_a0282d28 save path]. Cleared on ACC/IGN ON.
- Incremented once per NAD activation with reason trace [D: sub_a02e7b80]:
  "Alarm active, Activations Counter = %d" (obj+0xb8), "SVT active, …" (obj+0xbd),
  "teleService active, …" (obj+0x130), "CLIENT_ID_PROVISIONING_APP, NAD Activations Counter = %d"
  (clientId 3 STARTED), "CLIENT_ID_OTA_CONFIG_APP, …" (clientId 4 STARTED).
- Beyond budget the next NAOM/OFM evaluation goes to OffMode; NAD stays asleep until ACC/IGN on.
- Always-on time: obj+0xf0 (remaining) / obj+0xf4 (coded) in ms = minutes × 60000 (multiplier
  0xea60 [D: 0xa02e6db4]); valid 1..65535, invalid → 0xffff (disabled) [D: sub_a02e6a50].
  If the coded value fails a secondary validity test, it is replaced by
  `60000 × minNaomTable[POWER_MODE]` (4-entry table at RAM 0xB00128B4; values 20160, 2880, 43200, 65535, see NOTES §17)
  [D]; the test is "coded value == 0xFFFF" [D: 0xa02e6be0]). Countdown while off: NVM record 0x45 "OFF TIMER SAVE"
  (12 B: u32 magic 0x12345678 + u32 remaining minutes [D: 0xa02e7ef0/0xa025e54c]):
  - evReset in NOM: remaining -= elapsed minutes ("Reset----rest time:%d,diff_time: %d",
    "offdata:rest_timer_count(%d) > diff_min(%d)"); ≤ 0 → clear magic
    ("PwrMgmt: OFF Timer Out, Clear Magic Flag, restore OFF TIME SAVE NVM OK") [D: sub_a0282d28].
  - ACC/IGN ON: rewrite record with coded full value
    ("PwrMgmt: ACC/IGN ON Clear Magic Flag, restore OFF TIME SAVE NVM OK,value (%d)")
    [D: sub_a02e7e0c].
  - NAOM start: magic valid → restore remaining ("PwrMgmt:  No valid magic Flag in Save NVM, use
    original value (%d)" / "PwrMgmt:  Read OFF TIMER Save data, error, use original value (%d)")
    [D: sub_a025e1bc]. Net effect [I]: resets during an OFF period do not refill the budget.
- Periodic wake: `PERIODIC_WAKEUP_FROM_OFF_MODE` (0x14B bool; read-fail default 1 [D]) → obj+0x13c;
  when set, OffMode entry programs an RTC alarm for the next activity/tracking tick
  ("Next wakeup will caused by activity tick at %s." / "…tracking tick at %s." [D: sub_a02e7a64]).
  Interval `POW_PERIODIC_WAKUP_TIME` (0x14A, minutes, valid 1..0xffff) → obj+0x140/0x144 = min×60
  [D]; in-memory tick timer armed for obj+0xb4 ms = (next tick − now) capped at obj+0x144
  [D: sub_a02b9ad4]. Tick date/time + counter themselves persisted in NVM (reads at
  sub_a0282658: "Read of activity tick counter failed!", "Read of next activity tick date/time
  failed!", "Next activity tick: %s" [D]; record ids not visible — ?).
- SMS window: `WAITING_TIME_FOR_SMS` (0x14C, valid 1..255, default 3) → obj+0x138 = min×60 s
  [D: sub_a02e6a50]. SMS-wait timer (obj+0x1d8): stopped on IGN ON ("IGN ON, clear SMS timer"
  [D: sub_a02e7750]) and after counting an activation [D: sub_a02e7b80]; restarted on the
  always-on path [D: sub_a02e7de0] and after stopping clients at shutdown [D: sub_a0314878 →
  sub_a03aa360]. "SMS timer inactive." traces [D: 0xa025d924, 0xa025caf4]. Arming call with
  obj+0x138: not located [?].
- `TRACKING_MIN_TIME_FOR_NAOM` (0x1EF, seconds; "Read of min time for NAOM failed (%d)! Using %d
  seconds." / "Minimum time for NAOM = %d") read by TrackingService [D: sub_a0299fd4];
  `TRACKING_MIN_TIME_FOR_OFM` (0x1F0, minutes) → obj+0x134 = ×60 s [D: sub_a02e6a50].
- `POWER_MODE` (0x1F7 enum 0..3) → obj+0x64 (S12 report power-mode byte); 4 = FOTA_DOWNLOAD,
  5 = FOTA MODE; a new value while 4/5 active is ignored
  ("onStateReportSend() new power mode ignored %s active" [D: sub_a028e904]); written via diag
  ECU_CONFIGURATION (NOTES §12); indexes the min-NAOM table.
- `NAD_POWER_ACT` (0x1F8): != 0 with ACC/IGN off → obj+0x199 = 1 + "reset request" event to the
  port (RecoverySrv context "RecoverySrv:: = NAD power state off") [D: sub_a02e6a50]; == 0 →
  sub_a038cac4(this, 0) [purpose ?].
- `GPRS_IDLE_TIMEOUT` (0x190, minutes — value × 60000 ms into ConnSrv obj+0x7c
  [D: sub_a0259a30, multiplier @0xa0259b08]); consumer of obj+0x7c (idle disconnect) not traced [?].
- Network search periods (modem re-registration cadence) [D: sub_a025f388, SignalQualitySrv/NWR
  machine]: state 5 → event 6 → state 7 prints "Network Search Frequency for IGN ON established
  (no net: %ds, lim. net: %ds)." with 10 s / 10 s literals; state 6 → event 6 → state 8 prints
  "…IGN OFF …" with 240 s / 240 s (i.e. IGN ON searches every 10 s, IGN OFF every 240 s;
  "lim. net" gets the same value here).
  Registration give-up limits: RecoverySrv monitor chains "GPRS not registered, timeout, get
  current GPRS status" → signal-quality check → "restart"/"reset" (TCU restart)
  [O: strings 0xa04fd384, 0xa04fd2f0, 0xa02ea810 ff.; timeout constants not extracted — ?].
  AT+XREGNWI=1 (network registration wake-up) is issued [O: strings 0xa03bb704 ff.].

## 5 Timers and coding parameters

All read at startup and on coding-changed (event 0x56b9 → sub_a02e6a50 [D: sub_a0282d28]).
Defaults: only the marked literals are code-visible; everything else = runtime coding value
(factory template bytes are in the EEP zone but the decoded app defaults are not visible).

| coding id | name (trace) | EEP off/len | unit | rule / store | default |
|---|---|---|---|---|---|
| 0x141 | BUB_UNDERVOLTAGE | 0x9f4/1 | — | BubSrv lowVoltThreshold (backup battery) | runtime |
| 0x142 | BUB_UNDERVOLTAGE_TEST_INTERVAL_FACTOR | 0xa1a/2 | factor | BubSrv lowVoltInterval (×100 on store [D: sub_a02b3d98]) | runtime |
| 0x143 | VEHICLE_BATTERY_UNDERVOLTAGE | 0x9f5/1 | raw | DiagContinuous carBatLowVoltThreshold | runtime |
| 0x144 | BAT_UNDERVOLTAGE_TEST_INTERVAL_FACTOR | 0xa24/2 | factor | DiagContinuous carBatLowVoltInterval | runtime |
| 0x146 | POW_NAD_ALWAYS_ON_MAX_TIME | 0x72/2 | minutes | obj+0xf0/f4 = min×60000 ms; NAOM timer + NVM rec 0x45 | invalid → 0xffff [D] |
| 0x147 | POW_MAX_NAD_ACTIVATIONS | 0x74/2 | count | obj+0xec; budget check | invalid → 120 [D] |
| 0x14A | POW_PERIODIC_WAKUP_TIME | 0x76/2 | minutes | obj+0x140/0x144 = min×60; periodic tick | runtime (range 1..0xffff [D]) |
| 0x14B | PERIODIC_WAKEUP_FROM_OFF_MODE | 0x9f6/1 | bool | obj+0x13c; gates RTC alarm programming | read-fail → 1 [D] |
| 0x14C | WAITING_TIME_FOR_SMS | 0x9f7/1 | minutes | obj+0x138 = min×60 s | invalid → 3 [D] |
| 0x190 | GPRS_IDLE_TIMEOUT | 0x399/1 | minutes | ×60000 ms → ConnSrv obj+0x7c | runtime |
| 0x1EF | TRACKING_MIN_TIME_FOR_NAOM | 0xa20/2 | seconds | TrackingService | runtime |
| 0x1F0 | TRACKING_MIN_TIME_FOR_OFM | 0xa22/2 | minutes | obj+0x134 = min×60 s | runtime |
| 0x1F7 | POWER_MODE | 0xa31/1 | enum 0..3 | obj+0x64 (S12 report); min-NAOM table index | runtime |
| 0x1F8 | NAD_POWER_ACT | 0xa32/1 | bool | set → forced shutdown/reset request | runtime |

Code-visible literals: NAOM re-ping 600000 ms; WaitForIpcLink re-check 3000 ms; carVolt resend
5000 ms; NVM magic 0x12345678; network search 10 s / 240 s; debounce timer/pin ids 0x7c (ACC) and
0xa0 (IGN) [D: sub_a03bdd54 arms them, sub_a036802c tests pending]; the actual debounce delay
value is not visible in the decompiled code [?]. Client table 35 entries.

## 6 Ignition/ACC detection and NVM-saved state

- Source = NAD GPIO pins, debounced in PwrMgmt: pin id 0xa0 = ignition sense ("PIN_IGN_SENSE"),
  pin id 0x7c = ACC sense [D: sub_a03bdd54 traces "debounce ignition on/off"; a level change arms
  a one-shot HISR/timer; "ACC OFF,PIN_IGN_SENSE==0" traces 0xa0368cf8 / 0xa0282ca0]. Applied via
  the debounce machine (states 0x2c/0x2d [D: sub_a025ccb8]): timeout → `setAccState`
  (sub_a0368bac) / `setIgnitionState` (sub_a0368a4c): store obj+0xbf/0xc0, broadcast combined
  event 0xfa2, broadcast evAccOn/evIgnOn/evAccOff/evIgnOff, then
  `sendICpuPowerStateReport(powerByte, acc|ign, ack=1)` [D: sub_a036891c, traces
  "sendICpuPowerStateReport() state report success/failed %s %s %d"]. An off-edge schedules the
  delayed self-event only if the debounce timer is not already pending.
- ACC/IGN counters: `setAccState` requires ≥ 4 counts before acting, logs
  "ACC on(%d),off(%d),%d," [D: sub_a0282b20]; on ignition off a delayed evIgnOff is scheduled
  (timer 0xa0) [D: sub_a02824e8]; ignition on resets the SMS window (obj+0xb0 = 0)
  [D: sub_a0368a4c].
- "ACC Service" = **accelerometer** (§1 correction). Motion wake feeds SVT/tamper (MotionSrv),
  its alarms participate in the activation counter ("Alarm active…").
- APPS get ignition via the broadcast events (e.g. "BubSrv::onIgnitionState: curIgnState=%d;
  newIgnState=%d" [O: 0xa02b4278], "AcpEvHisReporter::onIgnitionState…" [O: 0xa0504d98]).
- "Not Plug In Timer": NVM record 0x46 "PLUGIN TIME SAVE" (8 B), processed on evReset in NOM:
  "Not Plug In Timer----plug time:%d,diff_time: %d", countdown, expiry →
  "PwrMgmt: Not Plug In Timer Out, Write PLUGIN TIME SAVE NVM OK/FAILED" [D: sub_a0282d28].
  The writer/initializer of the plug timer: not located [?].
- NVM records (accessed via vtable+0x90 read / +0x94 write on the NVM object at obj+0x1d4):
  | id | size | content |
  |---|---|---|
  | 0x10 | 1 B | maintenance/diag mode flag [D: sub_a03147e8/sub_a033e1f4]; cleared on IGN ON |
  | 0x1D | 1 B | PID/startup reason (0..2) [D: sub_a0314718/sub_a033e170] |
  | 0x45 | 12 B | OFF TIME SAVE: [u32 magic 0x12345678][u32 remaining minutes] |
  | 0x46 | 8 B | PLUGIN TIME SAVE (Not Plug In Timer) |
  | 0x47? | ? | last IGN OFF date/time, written by sub_a02828e0 ("New IGN OFF time: %s",
      "Write of last ign off date/time failed!") [D; record ids not visible — ?] |
  | 0x48 | 1 B | wakeup times = NAD activation counter |
  | 0x49 | 2 B | used by another service (sub_a038ffa0/sub_a03d51dc) [?] |
- "Magic Flag" = the 0x12345678 word of rec 0x45 (same concept on 0x46): present → restore
  remaining countdown; absent → coded value [D].
- "Setting EEP dynamic defaults." [D: sub_a0282ac0] = NVM-object calls vtable+0xa8/+0xac + commit;
  contents not decoded [?].

## 7 Car-voltage supervision

- The S12 measures 12 V; the baseband supervises the *value* (DiagContinuous) and reports a
  *state* to the S12 (IPC 0x8F).
- Measurement [D: sub_a02bb564 DiagContinuous::onMeasReadCarVoltResult, trace
  "DiagContinuous::onMeasReadCarVoltResult: volt=%d, carBatLowVoltThreshold=%d"]:
  - volt < 400 (0x190): state 0x52 written, event evLow (0x5d0f, ctor sub_a02de504).
  - coded threshold (obj+0x70 = 0x143) > volt ≥ 400: state 0x53, evLow.
  - 400..1820 (0x71c = 0x400+0x31c): evNormal (0x5d0a, ctor sub_a02de4cc).
  - > 1820: evHigh (0x5d10, ctor sub_a02de53c) → `DiagContinuous::procCarHighVolt`
    [D: sub_a02852ec, writes state 0x4f]. Units: raw ADC-like (400/1024/1820); volt→V scaling [?].
  - Interval from `BAT_UNDERVOLTAGE_TEST_INTERVAL_FACTOR` (0x144), threshold 0x143
    ("carBatLowVoltThreshold=%d" / "carBatLowVoltInterval=%d" [D: sub_a02bb1c0]).
  - BubSrv = **backup battery** (e-call BUB) monitor: 0x141 equipped flag, 0x142 interval,
    threshold + temperature ("BubSrv::onCodingSrvCodingChanged: lowVoltThreshold=%d",
    "lowVoltInterval=%d", "tempThreshold=%d" [D: sub_a02b3d98]) — separate from car 12 V [I].
- IPC 0x8F `sendIpcVoltState(volt_state)` [D: sub_a028eadc] frame =
  [0x8F][seq obj+0x84][volt_state][seq obj+0x54][0][0] on service type 4; stores obj+0x5d,
  sets waiting flag obj+0x5c, self-posts trigger 0x64c (ctor sub_a02b12ac [D: literal 0xa02b12e0]).
  `resendCarVolt2S12` [D: sub_a02c31ac] re-sends the last frame.
- `ipcSrvPowerCarVoltSend` FSM [D: sub_a028ed0e (Thumb) + sub_a0266724; traces
  "Enter ipcSrvPowerCarVoltSend_Idle…/…_Resend …/…_Run …", "Receive ACK from S12 in
  ipcSrvPowerCarVoltSend_Idle…"]: states Idle(6)/Resend(5)/Run(4) at obj+0xa0/a4; trigger →
  Resend + 5000 ms timer (0x1388); timeout → resend + re-arm; ACK event 0x64d with payload seq
  (+0x15) == obj+0x54 → cancel, → Run; evIgnOff (0xfb5) → Idle.
- Dispatcher sub_a0266a20 [D] (active only when link obj+0xac == 8): 0x5d0d → volt_state 1;
  0x5d0e → 0; 0x5d1a → 2; 0x4c6 → obj+0x64 = 4 (FOTA_DOWNLOAD) + 0x81 report; 0x4c0 =
  onStateReportSend; 0x4be → setTransportMode; 0x4c2 → 4-byte op 0x01 frame. Posters of
  0x5d0d/0x5d0e/0x5d1a are the EV-app/DiagContinuous dispatchers [D: literals 0xa0293b64,
  0xa0296be4, 0xa0298614 → dispatchers sub_a0293248, sub_a0296560, sub_a026c404, sub_a026c918,
  sub_a0297cd0; sub_a02601ac posts 0x5d0f]. Exact enum semantics of 0/1/2 [?]
  (candidates: normal / low / critically-low or plug-state).
- S12 → baseband stay-awake flags [D: sub_a03f795c IpcSrv state report handler]: report byte 5
  bit4 = "S12 state report received: Stay awake CAN active/inactive" (→ obj+0x60 + consumer
  notify sub_a0417918), bit5 = "…Stay awake diag …" (→ obj+0x58 + notify). CAN state also drives
  `bCanActive` obj+0xb9 via events 0x0648/0x0647 [D: sub_a0282d28].
- PwrMgmt power-state byte obj+0xc1 (carried in every state report): 0 at OffMode entry,
  2 at PreconditionFullfilled entry, 4 in state 0x1d, 5 after counting an activation, 8 at
  Termination [D]. Enum names [?].

## 8 Shutdown sequence

OffMode entry [D: sub_a02b98b0], sub-action order:
1. `sendICpuPowerStateReport(powerState=0, …)` — tell S12 power state 0.
2. Write shutdown reason 2 to NVM rec 0x1D + commit [D: sub_a033e170].
3. Program periodic-wake RTC alarm if `PERIODIC_WAKEUP_FROM_OFF_MODE` [D: sub_a02e7a64].
4. Stop clients (kind byte ∈ {2,4} of the 35-entry table; trace "STOP of Client %d failed (%s)!"
   on rc != 0x14) with stop-set arg = `!PERIODIC_WAKEUP_FROM_OFF_MODE` [D: sub_a02e76a0; then
   the SMS-wait timer is restarted [D: sub_a0314878]].
5. "Trigger NVM commit." [D: sub_a033e50c].
6. Broadcast evShutdown [D: ctor sub_a0279628].
7. obj+0x12a = 1 (shutting-down flag used by guards).
Broadcast storm [D: sub_a028206c, invoked from sub_a025cc90]: ~22 events to the port —
evShutdown (sub_a0279628), per-service shutdown events (sub_a0257ab4, sub_a038baac, sub_a030dac8,
sub_a02de9a8, sub_a03bd1c8, sub_a03f33dc, sub_a030d54c, sub_a030dbb0, sub_a02b08b0, sub_a02ddd88,
sub_a02de3c4, sub_a02de3f4, sub_a02dd8b8, sub_a02dd8e8, sub_a038b40c, sub_a030ee6c, sub_a02b0948,
sub_a02debec, sub_a02debbc, sub_a03a8ce0, sub_a03a8ae4 "reset request", ACC state 0xfa2,
PWR_MGMT_WAKEUP_MODE sub_a03e26bc).
Power-off [D: sub_a0282044 turnOffSGold]: prints "Powering down via PIC/S12 in state OffMode" →
sub_a02b9838 sends the power-off event (arg 0) to the port; the TransportMode variant
(strings 0xa04fbc50 "Action on entry of state TransportMode…", 0xa04fbd1c
"turnOffSGold: setTransportMode enable failed!", 0xa04fbd4c "Powering down via PIC/S12 in state
TransportMode of PowerManagementSrv") first sends `setTransportMode` IPC 0x02 [D: sub_a028ec28,
6 B [0x02][seq][value][0][0], retry-buffered on failure].
Termination [D: sub_a02b9924]: stop clock object → final `sendICpuPowerStateReport(8, …)` →
power down; second failure → "In Termination State of PowerManagementSrv: double access to
PIC/S12 failed!".
Alive afterwards: the S12/PIC — it cuts NAD power and owns the RTC wake; the baseband hands over
via the 0x81/0x8F reports, the 0x84/0x85 DCM Wakeup requests, and the periodic-wake programming.
The exact pre-sleep S12 register programming is [?] (S12 firmware not dumped, NOTES §13).
Registration limits before giving up: see §4 (10 s / 240 s search periods; RecoverySrv
"not registered, timeout → restart" monitors; constants [?]).

## 9 Replacement checklist (ESP32-S3, < 5 mA average)

1. Sleep by default; wake on: ACC/IGN GPIO edge (debounce: apply after stable samples, ≥ 4;
   delayed-off), periodic RTC tick, modem RI (SMS), activation/server wake, diag session.
2. Wake budget: persist an activation counter (NVM) + max-activations (code a default, e.g. 120)
   and an always-on cap in minutes persisted as [magic u32 = 0x12345678][remaining minutes u32];
   survive resets with the remaining value, refill to the coded value on ACC/IGN on, decrement
   across off-period resets.
3. Beyond budget: refuse further self-wakes until ACC/IGN on; always honour ACC/IGN and diag.
4. State report: 6-byte [0x81][seq][powerMode][flags][0][0] with seq echo + ack tracking
   (5 s resend until acked); power-mode 4/5 (FOTA) locks out further power-mode changes.
5. Car voltage: measure periodically (coded threshold + interval factor); thresholds
   <400 / <coded / >1820 raw for severe-low/low/normal-or-high; send
   [0x8F][seq][state][seqEcho][0][0] on state change, resend every 5 s until acked;
   high voltage → separate fault handling; under-voltage → shutdown flag.
6. Periodic wake from OFF: coded flag + minutes; program the RTC in the always-on companion;
   guard with `TRACKING_MIN_TIME_FOR_OFM` so near ticks are skipped; recalc on time changes.
7. SMS window: stay awake `WAITING_TIME_FOR_SMS` minutes (default 3) after a non-ACC wake;
   clear on ACC/IGN on.
8. Shutdown order: power state 0 → save reason (NVM) → program periodic wake → stop clients
   (skip when periodic wake disabled) → commit NVM → broadcast evShutdown + per-service events →
   final power state 8 → power off. Keep the companion MCU alive and pre-armed.
9. Do NOT map "ACC Service" traces to the ACC line — accelerometer.
10. IPC retry: buffer unsent 0x81/0x8F/0x02/0x85 frames, flush on link re-establish.
11. If GPRS not registered within the monitor budget, restart (bounded retries), then sleep —
    do not burn the always-on cap on registration.

## 10 Open items [?]

- Event-id symbolic table only partially reconstructed (0xfa2/0xfb2/0xfb4/0xfb5 from ctor
  literals; 0x4971/0x4972; 0x2fd0; 0x56b9; 0x64c/0x64d; 0x4c0/0x4c6/0x4be/0x4c2; 0x5d0a/f/10).
- IpcSrvPowerMgmt flags byte obj+0x65 (bits 0x40/0x20/0x10 → report byte[4]): no setter found in
  clean pseudocode; likely transport-mode/stay-awake bits [I].
- 0x8F volt_state enum values 0/1/2 semantics; posters' exact conditions.
- "Not Plug In Timer" writer/initializer and units; "Setting EEP dynamic defaults" contents;
  record ids for last-IGN-OFF date/time and activity-tick counter/date/time.
- WAITING_TIME_FOR_SMS → timer arming call; SMS-timer object interval source.
- GPRS idle consumer; RecoverySrv registration timeout constants; min-NAOM table values;
  clientIdStateMapping static initializer (names recovered: Tracking App 1, Alarm App 2,
  Provisioning App 3, OTA Config App 4, PAYD Pos App 5 … ECALL 35 [O: string table 0xa0413210 ff.]).
- PwrMgmt guard obj fields (obj+0x58/0x12b/0x199/0xfc; guard sub_a0282cd4: returns 0 if
  (obj+0xbb==0 || (acc|ign)!=1 || obj+0xfc>=5) [D]).
- IPC_PowerCallback (0xa041e664) registration path (no direct xref; likely function-pointer
  registration with the OS IPC layer).
- carVolt raw→volts scaling; DTC/state codes 0x4f/0x52/0x53 meaning.
- DCM Wakeup Sleep/Signal Request (0x84/0x85) value semantics.
- ACC/IGN debounce delay value and tick unit (ids 0x7c/0xa0 known, duration not).

| address | role |
|---|---|
| 0xa02e6a50 | readCodingValues: all power coding ids (trace bank 0xa02e6d1c..0xa02e7434) |
| 0xa02e7b80 / 0xa02b9ab0 | activation counter + reason / wake-budget check |
| 0xa02b9784 / 0xa02b9fc0 | isNADAlwaysOnOK / leavingNomAllowed |
| 0xa02b9db4 / 0xa02b9ad4 | OFM entry check / activity-tick recalc |
| 0xa025e1bc / 0xa02824c4 | NAOM timer machine / "NAOM Timer expired." |
| 0xa0282d28 | NOM dispatcher: evReset NVM countdowns (rec 0x45/0x46/0x48), CAN flags, coding changed |
| 0xa025e81c / 0xa025e598 / 0xa025eb30 | NOM machine / wake-retry machine / WaitForIpcLink→Precondition transition |
| 0xa02840b8 / 0xa0283b84 / 0xa02b976c / 0xa02b987c | WaitForIpcLink handler / Precondition exit / precondition check / state 0x14 entry |
| 0xa0283888 / 0xa025e8f0 | activity-tick machine |
| 0xa02b98b0 / 0xa02b9924 / 0xa0282044 / 0xa02b9838 / 0xa028206c / 0xa025cc90 | OffMode entry / Termination / turnOffSGold print / power-off event / shutdown broadcast / broadcast caller |
| 0xa02e76a0 / 0xa0314878 | client-stop loop / SMS-timer restart after stop |
| 0xa02e7a64 / 0xa02e7a30 / 0xa02e792c | periodic wake programming / save helpers |
| 0xa02e7544 / 0xa02e7470 / 0xa02b966c | startup-reason decode / init / wake init |
| 0xa0314718 / 0xa033e170 / 0xa03147e8 / 0xa033e1f4 | NVM rec 0x1D read/write; maintenance flag clear/is-set (rec 0x10) |
| 0xa02e7750 / 0xa02e78a8 / 0xa02e7e0c / 0xa02ba0ec / 0xa02b9d1c / 0xa02e7de0 | IGN-ON clear / load wakeup times / ACC-IGN-ON OFF-time save / NAOM decision / OFM self-event / always-on path |
| 0xa0368bac / 0xa0368a4c / 0xa025ccb8 / 0xa03bdd54 / 0xa0282b20 / 0xa02824e8 | setAccState / setIgnitionState / debounce machine / pin debounce / ACC counters / IGN handlers |
| 0xa036891c / 0xa03660f0 | sendICpuPowerStateReport / its event ctor (id 0x4c0) |
| 0xa02c3258 / 0xa028eadc / 0xa02c31ac / 0xa028ec28 / 0xa02f502c / 0xa02cc214 | IPC 0x81 / 0x8F send / 0x8F resend / 0x02 / 0x85 on / 0x85 off |
| 0xa028ecc8 / 0xa028ed0e / 0xa0266724 | carVolt FSM (Idle/Resend/Run, 5 s, ACK 0x64d) |
| 0xa0266a20 / 0xa028e904 | IpcSrvPowerMgmt dispatcher / onStateReportSend |
| 0xa02bb564 / 0xa02852ec / 0xa02de4cc / 0xa02de504 / 0xa02de53c / 0xa02bb1c0 | car-volt measurement / high-volt / normal / low / high events / coding read |
| 0xa03f795c | S12 state report: stay-awake CAN (bit4) / diag (bit5) |
| 0xa041e664 | IPC_PowerCallback (OS-level, hex dump trace) |
| 0xa042a310 / 0xa042a414 | IPC 0x84 DCM Wakeup Sleep / 0x85 Wakeup Signal Request |
| 0xa038e90c | ipc_send (link-state gate) |
| 0xa02b3d98 | BubSrv coding read (backup battery: 0x141/0x142) |
| 0xa0259a30 | ConnSrv coding read (GPRS idle, minutes×60000) |
| 0xa025f388 | network search periods (10 s / 240 s) |
| 0xa0299fd4 | TrackingService 0x1EF read |
| 0xa0282658 / 0xa02828e0 / 0xa0282ac0 | activity-tick NVM load / last IGN OFF time save / EEP dynamic defaults |
| 0xa030fa50 | accelerometer "ACC Service" setWakeUpThreshold (NOT ignition) |

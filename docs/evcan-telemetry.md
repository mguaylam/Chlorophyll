# EV-CAN telemetry

What the replacement TCU must **read** from the vehicle bus to fill the
CARWINGS DATA (type 3) packet, which frames it must **send** to execute remote
commands, and where each fact comes from.

> **Two kinds of facts on this page.**
> 1. *What the factory TCU consumes* — the signal list, value ranges and units
>    the TCU's application processor actually uses, recovered from its firmware
>    `[VERIFIED: decomp — S12 → baseband dispatcher @0xA03E74A0 and handlers
>    0xA03F7AD8–0xA03F8AD8, SW 06.42R]`. This is the authoritative target list.
> 2. *Which CAN frame carries each signal* — the raw identifiers live in the S12
>    companion MCU, whose firmware is not available (see
>    [stock-tcu-platform.md](original-tcu/stock-tcu-platform.md)), so they are taken from two
>    public Leaf CAN sources and cross-checked: **OVMS** (`vehicle_nissanleaf`,
>    commit `bdad08e7`, MIT) and **`leaf_can_bus_messages`** (`EV-can_AZE0.dbc`,
>    `CAR-can_AZE0.dbc`, commit `6eca0f8d`, GPL-3.0). Marker `[TO CONFIRM: OVMS + DBC]`
>    = both sources agree, `[TO CONFIRM: OVMS]` / `[TO CONFIRM: DBC]` = one source
>    only, `[TBD]` = neither. **None of it is verified against this vehicle** —
>    every row still carries `[TO MEASURE: listen-only sniff]` before use. Note
>    that the two sources are partly cross-pollinated (several DBC signals are
>    commented "From OVMS code"), so "both agree" is strong evidence, not
>    independence.

> **Update 2026-12: real 2015 captures.** Public captures of a 2015 Leaf with its
> factory TCU confirm the TCU frames and most battery and charger rows below. Rows
> marked `[VERIFIED: 2015 capture]` were checked against them. Summary by certainty
> level, and the source: [leaf-2015.md](leaf-2015.md).

## Bus access and parameters

- Tap point: **M67 terminals 9 (EV CAN H) / 10 (EV CAN L)** at the TCU connector
  `[VERIFIED: 2015 Leaf NAM SM, AV-538]`. A third-party M67 (NAM) pin table
  disagrees with the service manual (CAN on 6/7 and 26/27, pin 10 "Wake Up/Ign",
  pin 11 mic ground) `[TO CONFIRM: nissanleaf.carhackingwiki.com]` — see the
  conflict note in [pinout.md](pinout.md) and check with a multimeter first.
- Bitrate: **500 kbit/s on both buses** (field-tested on a 2015 car at the OBD port) `[TO CONFIRM: OVMS — CAN_SPEED_500KBPS
  on CAN1 and CAN2; verify by sniffing; the ESP32-S3 TWAI controller must match]`.
- The car has two buses: **EV-CAN** (battery, charger, VCM) and **CAR-CAN**
  (BCM, dash, shifter). The factory TCU is wired to both: OVMS sends remote
  commands on EV-CAN before MY2016 and on CAR-CAN from 2016, and for 2013–2016
  cars it asks for the stock TCU to be **unplugged** (its code comment: the TCU
  "will override the remote climate control CAN messages"); on models without a
  TCU (Visia / US base "S") "remote climate support will just work"
  `[TO CONFIRM: OVMS docs/index.rst:130–184 and vehicle_nissanleaf.cpp:2918–2923]`.
  Whether M67 alone exposes CAR-CAN is `[TBD]`.
- The replacement should be **listen-only first** (TWAI in listen-only mode) to
  characterize traffic before transmitting anything (see
  [architecture.md](architecture.md)).

## Signals the factory TCU consumes (firmware-derived)

The application processor never touches CAN: the S12 sends it a small message
per signal (function code in `msg[2]`, value in `msg[4]` as u8 or `msg[4..5]` as
little-endian u16). Each handler stores the value and its valid flag and raises
an event to the EV apps. "Valid" is the range check the handler applies;
"n/a" is the sentinel value it tests for `[VERIFIED: decomp @0xA03E74A0 +
handlers]`.

| Code | Firmware signal | Type | Valid | n/a | Unit / note | Handler |
|---|---|---|---|---|---|---|
| 0x01 | `chgSta` charge status | u8 | 0..3 | — | derived 4-state enum; raises an event | 0xA03F8A28 |
| 0x02 | `vcmStatus` | u8 | 0 or 2 | — | VCM activation (0 = off, 2 = ready) | 0xA03F8988 |
| 0x03 | `priAcDcm` remote A/C state | u8 | 0/1 | — | raises an event | 0xA03F88B0 |
| 0x07 | `vcmShift` gear | u8 | 0..3 | — | P / R / N / D | 0xA03F8818 |
| 0x08 | `chargeTime200v` | u16 | ≤ 0x7FE | 0x7FF | minutes | 0xA03F8734 |
| 0x09 | `chargeTime100v` | u16 | ≤ 0x7FE | 0x7FF | minutes | 0xA03F8650 |
| 0x0A | `acExpectSum` | u8 | ≤ 30 | — | A/C expected consumption (unit TBD) | 0xA03F8594 |
| 0x0B | `lbCapr` remaining capacity | u16 | ≤ 300 | 0x3FF | raw × 80 Wh = remaining GIDs | 0xA03F84B0 |
| 0x0C | `lbFullcap` full capacity | u16 | ≤ 50 | — | (raw + 250) × 80 Wh = full GIDs | 0xA03F83EC |
| 0x0D | `lbSoh` state of health | u8 | ≤ 100 | 0x7F | % | 0xA03F8334 |
| 0x0E | `lbSoc` state of charge | u16 | ≤ 1000 | 0x3FF | 1/10 % | 0xA03F8238 |
| 0x0F | `evsest2` EVSE state | u8 | 0/1 | — | raises an event | 0xA03F8160 |
| 0x10 | `acvoljudg` AC voltage judgement | u8 | ≤ 2 | — | 0 none / 1 = 100 V / 2 = 200 V | 0xA03F80C4 |
| 0x11 | `qccondet` quick-charger connected | u8 | 0/1 | — | | 0xA03F802C |
| 0x12 | `realCapSeg` capacity bars | u8 | ≤ 31 | — | remaining bars | 0xA03F7F90 |
| 0x13 | `fullCapSeg` full bars | u8 | ≤ 31 | — | | 0xA03F7EF4 |
| 0x14 | `ave ele cmp ac OFF` | u16 | ≤ 0x3FE | — | average consumption, A/C off | 0xA03F7E48 |
| 0x15 | `ave ele cmp ac ON` | u16 | ≤ 0x3FE | — | average consumption, A/C on | 0xA03F7D9C |
| 0x16 | `ChargeTime200v6kw` | u16 | ≤ 0x7FE | 0x7FF | minutes | 0xA03F7CB0 |
| 0x17 | `ChargeOption` 6 kW OBC | u8 | 0/1 | — | | 0xA03F7C10 |
| 0x18 | `heatingStartStopExist` | u8 | any | — | battery-heater remote start/stop supported | 0xA03F7B8C |
| 0x1A | `heatingExist` | u8 | 0/1 | — | battery heater present | 0xA03F7AD8 |
| 0x7F | CAN status | u8 | — | — | bit 0 = CAN active / inactive (event to the apps) | 0xA03F8AD8 |

Mapped onto the GDC EV-info body in [stock-tcu-session.md](original-tcu/stock-tcu-session.md) / [stock-tcu-ev-apps.md](original-tcu/stock-tcu-ev-apps.md);
the mapping to GDC fields is direct for SOC / SOH / charge / A/C.

## Signal → CAN frame (public sources, cross-checked)

Bit expressions are given as OVMS code does (`d[n]` = byte n, masks/shifts on
the raw frame); DBC signal names are from `EV-can_AZE0.dbc` / `CAR-can_AZE0.dbc`.
All rows `[TO MEASURE: sniff]`.

| Firmware signal | CAN ID (bus) | Extraction | Scale / sentinel | Source status |
|---|---|---|---|---|
| `lbCapr` | **0x5BC** (EV) | `d[0]<<2 \| d[1]>>6` (10 bits) — `LB_Remain_Capacity_GIDS` | 1 GID = 80 Wh; 1023 = n/a | `[TO CONFIRM: OVMS + DBC]` `[VERIFIED: 2015 capture]` |
| `lbSoc` | **0x55B** (EV) | `d[0]<<2 \| d[1]>>6` (10 bits) — `LB_SOC` | 0.1 %; 0x3FF = n/a | `[TO CONFIRM: OVMS + DBC]` `[VERIFIED: 2015 capture]` |
| `lbSoh` | **0x5BC** (EV) | `d[4]>>1` (7 bits) — `LB_Capacity_Deterioration_Rate` | % | `[TO CONFIRM: OVMS + DBC]` `[VERIFIED: 2015 capture]` |
| `realCapSeg` / `fullCapSeg` | **0x5BC** (EV) | mux = `d[4]&1`; bars = `d[2]>>4` (mux 0 remaining, mux 1 full) | AZE0: 0..15 → 0..12 display bars | `[TO CONFIRM: OVMS + DBC]` |
| `chargeTime100v/200v/200v6kw` | **0x5BC** (EV) | mux `(d[5]<<3 \| d[6]>>5)&0x1F` (5 = 6 kW full, 8 = 200 V full, 11 = 100 V full; 18/21/24 = to 80 %); value `(d[6]<<8 \| d[7])&0x1FFF` | minutes; 0x1FFF = n/a. DBC field is 13-bit, the firmware's value 11-bit — the S12 narrows it | `[TO CONFIRM: OVMS + DBC]` `[VERIFIED: 2015 capture]` |
| `lbFullcap` | **0x5BC** (EV) | ZE0 formula `(d[1]&0x3F)<<4 \| d[2]>>4` → GIDs = raw + 250; **no full-GID signal on AZE0** — derive from the configured pack capacity or mux 1 | — | `[TO CONFIRM: OVMS — ZE0 branch only]`, AZE0 `[TBD]` |
| `chgSta` | **0x390** (EV) charger status | `(d[5]>>1)&0x3F` — `OBC_Charge_Status` (1 idle/QC, 2 finished, 4 charging if `d[3]&0x20` and a voltage too, because it was also seen without line voltage ([leaf-2015.md](leaf-2015.md#waking-and-reading-the-car)), 8/9 idle, 12 timer-wait); interruption flag on **0x1D4** `(d[6]>>7)==0` while charging | 6-bit status → the firmware's 0..3 is a derived enum | `[VERIFIED: 2015 capture]` for 4, 12, 2, 0 and 8; 0..3 mapping `[TBD]` |
| `qccondet` | **0x390** (EV) | `d[4]&0x40` — `OBC_Flag_QC_Relay_On_Announcement` | 1 = connected | `[TO CONFIRM: OVMS + DBC]` |
| `acvoljudg` | **0x390** (EV) | `(d[3]>>3)&3` — `OBC_Status_AC_Voltage` (0 none, 1 = 100 V, 2 = 200 V, 3 abnormal) | OVMS: value × 110 V | `[TO CONFIRM: OVMS + DBC]` `[VERIFIED: 2015 capture]` |
| `heatingExist` | **0x5C0** (EV) | `d[4]&1` — `LB_HEATEXIST` | 1 = heater present | `[TO CONFIRM: OVMS + DBC]` |
| `heatingStartStopExist` | **0x5C0** (EV) | only heater "mail" request bits (`LB_Heating_Start/Stop_Send_Request`, `Batt_Heater_Mail_Send_Request`) and the heater's own request `d[1]&1`; "granted" bit is 0x50A `d[6]&0x20` per OVMS but 0x50B per the DBC | — | `[TBD]` (bit conflict OVMS vs DBC) |
| `vcmStatus` | **0x50B** (EV) / **0x50A** (CAR, "identical on EV CAN and CAR CAN" per the DBC) | `VcmActivation` (big-endian in the DBC: 0x50B `17\|2@0` = `d[2]&3`; 0x50A `7\|2@0` = `d[0]>>6`) — `0 "NON"`, `2 "READY"` | matches the firmware's {0, 2} exactly | `[TO CONFIRM: DBC]` `[VERIFIED: 2015 capture]` |
| `vcmShift` | **0x11A** (EV) | `d[0]>>4` — `JoystickGearPosition` (1 park, 2 reverse, 3 neutral, 4 drive and B, 0 car off or between two positions) | read by our firmware | `[VERIFIED: 2015 capture, ready_*]` |
| `vcmShift` | **0x421** (CAR) | `(d[0]>>3)&7` — `DashShifterPosition` (0/1 park, 2 reverse, 3 neutral, 4 drive) | park encoding differs between the sources (OVMS 0/1, DBC 1) | `[TO CONFIRM: OVMS + DBC]` |
| `evsest2` | `[TBD]` — candidate **0x390** `d[3]&0x20` (AC relay → pilot) | — | — | `[TO CONFIRM: OVMS]`, bit `[TBD]` |
| `priAcDcm` | `[TBD]` — candidate **0x54B** (EV) `d[1]`: 0x4B heating / 0x71 cooling for remote. `d[0]==0x10` alone is **not enough**: it is also 0x10 with the car off and climate off, where `d[1]` is 0x08 `[VERIFIED: 2015 capture]` | — | — | `10 4B` after a factory climate request `[VERIFIED: Carwings capture]`; `71` `[TO CONFIRM: OVMS]`; bit `[TBD]` |
| `ChargeOption` | `[TBD]` — indirect only (0x5BC mux value 5 present) | — | — | `[TBD]` |
| `acExpectSum` | `[TBD]` — candidates **0x54F** (EV) `ACPowerConsumption`, **0x510** (CAR) `ClimateControlPowerConsumption` | — | — | `[TBD]` |
| `ave ele cmp ac ON/OFF` | `[TBD]` — no 10-bit consumption signal in the AZE0 DBCs | — | — | `[TBD]` |
| CAN status | not a frame (S12 controller state) | — | — | n/a |

Supporting frames OVMS also decodes on the AZE0 (useful cross-checks when
sniffing): 0x1DB pack current (11-bit, 0.5 A) / voltage (10-bit, 0.5 V), dash
SOC `LB_Usable_SOC` (byte 4, 1 %); 0x1DC power limits; 0x390 charge power
(9-bit × 0.1 kW); 0x5A9 range (`RangeInstrumentCluster`, × 0.2 km, 0xFFF while
charging); 0x5C5 odometer (24-bit); 0x54C ambient temperature (× 0.5 − 40 °C);
0x54B fan / vent / intake `[TO CONFIRM: OVMS + DBC]`.

## Power / ignition state (public sources)

- Car on / ready: **CAR 0x50D** `ReadyLampSignal` = `d[2]>>6 == 2`
  `[TO CONFIRM: OVMS + DBC]`.
- BCM vehicle state: **CAR 0x60D** `(d[1]>>1)&3` — `BCM_VehicleState`
  0 = off, 1 = ACC, 2 = booting, 3 = on `[TO CONFIRM: OVMS + DBC]`. Any value
  1..3 means "awake" in OVMS.
- On the EV bus, traffic on 0x1DB / 0x284 is the de-facto "awake" signal, and
  **0x50B** `HCM_WakeUpSleepCmd` carries the VCM's wake/sleep command
  `[TO CONFIRM: DBC]`.
- 12 V battery: **CAR 0x292** `LeadAcidBatteryVoltage`, 0.1 V steps
  `[TO CONFIRM: DBC]`.
- After key-off the EV-CAN is told to sleep after about 10 s and is silent about 1 s
  later; the CAR-CAN was still active a minute later
  `[VERIFIED: 2015 capture, ready_to_off]` (standby budget: see
  [stock-tcu-power-wake.md](original-tcu/stock-tcu-power-wake.md)).

## Command frames (TCU → car), Phase 1 TX

**Recipe for a 2015 car (update 2026-12).** All commands go to **CAN ID 0x56E
on the EV-CAN, one data byte**, 500 kbit/s:

| Command | Byte | Evidence |
|---|---|---|
| Remote climate ON | `4E` | started climate on a 2015 car `[TO CONFIRM: esp32-obd-dongle field test]`; same value in OVMS and the community sheet, and sent by a factory TCU, probably of a 2013 car `[VERIFIED: Carwings capture]` |
| Remote climate OFF | `56` | OVMS + community sheet; "less exercise" on the 2015 car `[TO CONFIRM]` |
| Start charging | `66` | same as climate OFF `[TO CONFIRM]` |
| Status, no request (car on) | `46` | `[VERIFIED: 2015 capture]` |
| Idle, car off | `86` | `[VERIFIED: 2015 capture]` |

1. **Wake the car.** Two sequences are published:
   - `0x68C`, one byte `00`: what the **factory TCU** sends once when the bus wakes
     `[VERIFIED: 2015 capture, off_to_brake_to_ready]`; in the
     [Carwings capture](leaf-2015.md) it is the first frame on a silent bus, and the car answers
     `[VERIFIED: Carwings capture]`. Not yet seen on a sleeping 2015 car. The community sheet
     says 2011–2012 cars also have a logic line from TCU to VCM, while "'13+ just
     use this message" `[TO CONFIRM: community CAN sheet, row 68c]`.
   - `0x679` `00`, then `0x5C0` with eight `00`: what OVMS sends to 2013–2015
     cars, and what the 2015 field test used. These imitate other modules (VCM
     and battery controller), so prefer `0x68C` and keep this pair as a fallback.
2. **Send the command byte 24 times, every 100 ms** (OVMS, field test, and the factory TCU in the Carwings capture).
3. For climate ON, send `46` once, 1 s after the 23rd command frame (OVMS). The factory TCU sent one `46` before the
   command, then 16 `46` and its usual `86` `[VERIFIED: Carwings capture]`.

**What the field test covers** `[TO CONFIRM: esp32-obd-dongle@7b075ba]`: one 2015
AZE0, 24 kWh, US market, **original TCU removed**, connected at the OBD port with
no activation wire. Climate ON worked with the car off, **plugged in** and the bus
asleep. For an **unplugged** car, a 2014-model Leaf did it with OVMS an hour after
unplugging `[TO CONFIRM: OVMS issue #804]`. That project saw no broadcast after its
wake pair alone, but in the 2015 captures a `0x605` wake makes the car broadcast its
battery data for about 8 s, so a "refresh status" request should be possible with the
right wake frame `[TO MEASURE]`.

**Bit layout.** The byte matches the values the factory application passes to the
S12 ([stock-tcu-ev-apps.md](original-tcu/stock-tcu-ev-apps.md)) `[TO CONFIRM: inference]`:

| Bits | Meaning | Values |
|---|---|---|
| 7–6 | state | 1 = active (`4x`–`6x`), 2 = idle (`86`) |
| 5 | charge request | 0 = none, 1 = start |
| 4–3 | `DCM_PRI_ACON` | 0 = no request, 1 = A/C on, 2 = A/C off |
| 2–0 | unknown | always 6 in the published values |

- **There is no factory stop-charge command.** The application only ever passes 0
  (no request) or 1 (start) `[VERIFIED: decomp @0xA02C964C, all call sites]`, and
  no public source has a stop frame. OVMS stops a charge by rewriting the battery
  controller's 0x1DB frames (failsafe status "Charging Mode Stop Request")
  `[TO CONFIRM: OVMS]`. That imitates a safety-relevant module: out of scope here.
- **Do not send the OVMS lock/unlock commands** (`60 80 00 00` / `11 00 00 00`) to
  a 2015 car. Cut to one byte, `60` has the charge bit set and `11` reads as A/C
  off in the layout above `[TO CONFIRM: inference]`.
- **Other model years** `[TO CONFIRM: OVMS]`: up to 2012, `0x68C` plus the 12 V
  activation line; from 2016, four bytes on the **CAR-CAN** (climate ON
  `4E 08 12 00`, OFF `56 00 01 00`, charge `66 08 12 00`, end of climate
  `46 08 32 00`).
- **Battery-heater start/stop**: the firmware has the feature (`EvBatteryHeat`,
  gated by `heatingStartStopExist`), but no public source has the frame `[TBD]`.
- **Remove the original TCU** when the replacement is connected: OVMS reports that
  it overrides the climate messages `[TO CONFIRM: OVMS docs]`.
- The request → confirmation path and supervision delays are in
  [stock-tcu-ev-apps.md](original-tcu/stock-tcu-ev-apps.md).

## What the car may expect from the TCU

- **A periodic `0x56E`, one byte, every 100 ms** while the EV-CAN is awake: `46` car
  on, `86` car off `[VERIFIED: 2015 capture]`. This is why OVMS's commands are overridden
  while the factory TCU is connected. The replacement sends it too, only while `0x50B` `d[3]>>6`
  is 3: [rule 1](leaf-2015.md#rules-for-the-replacement). It does not send the factory TCU's single `0x68C` at switch-on.
- **Silence when told.** The TCU stops as soon as `0x50B` `d[3]>>6` changes from 3 to 0
  `[VERIFIED: 2015 capture]`. Sending on a sleeping bus keeps waking the car and can drain the
  12 V battery: see the rules in [leaf-2015.md](leaf-2015.md).
- Diagnostics: the car's tools address the TCU as ISOTP **0x746 → 0x783**
  `[TO CONFIRM: leaf_can_bus_messages README]` (matches the UDS pair used by
  the TCU configurator, see [stock-tcu-coding.md](original-tcu/stock-tcu-coding.md)). A
  replacement may want to stay silent there; whether the VCM/BCM logs a DTC
  for a non-answering TCU is `[TBD]`.
- Removing the original TCU stores DTCs P31C2, U1000, P31B8 and U1266, with no
  warning light according to owners `[TO CONFIRM: openvehicles.com/node/2628]`.

## Corrections to the previous candidate table (update 2026-12)

Earlier revisions listed community candidates. Status after the cross-check
(markers kept, verdict added):

| Candidate | Verdict |
|---|---|
| 0x1DB, 0x1DC, 0x55B, 0x5BC, 0x5C0, 0x54B/0x54C, 0x390 | confirmed by both sources (see table above); 0x5BC also carries the charge-time mux |
| 0x5B3 | On the AZE0 only on **CAR-CAN** (VCM relay); the EV-CAN 0x5B3 is ZE1-only and OVMS's AZE0 parser has it commented out ("no 5b3 messages in the ZE0 or AZE0 captures") `[TO CONFIRM: OVMS + DBC]` |
| 0x11A | exists in the AZE0 EV DBC (VCM gear / on-off status / heartbeat) but OVMS takes gear from CAR 0x421 `[TO CONFIRM: DBC]` |
| 0x1F2 | exists (VCM → LBC charge-status transition request) — not a TCU command frame `[TO CONFIRM: DBC]` |
| 0x380 / 0x5BF | **ZE0 charger frames**, absent from the AZE0 DBC; not applicable `[TO CONFIRM: DBC + OVMS]` |
| 0x60D | on the AZE0 the **CAR-bus BCM** status (doors, locks, lights, vehicle state) `[TO CONFIRM: OVMS + DBC]` |
| missing before | 0x56E (TCU commands), 0x50A/0x50B, 0x50D, 0x35D, 0x510, 0x5A9, 0x5C5, 0x284, 0x5B9 |

## How to verify

**A capture is not required to start building** (update 2026-12): the recipe above
and the frame table are enough for a first version. Commands can be checked by
their effect, and telemetry against the dash. A listen-only capture remains the way
to settle the open points below, and can wait.

1. **Sniff, listen-only.** ESP32-S3 TWAI (or a USB-CAN + `candump`) on the
   M67 pins after confirming them with a multimeter. Confirm 500 kbit/s by
   getting a clean, error-free capture.
2. **Correlate.** Log while changing one variable at a time — plug in, start
   charging, turn on climate, shift gears — and watch which bytes move against
   the table above.
3. **Cross-check** each confirmed signal against a second source before
   promoting it to `[VERIFIED: capture <date>]`.
4. Raw captures stay out of the repo (`.gitignore` excludes `*.pcap`,
   `dumps/`) — they can contain VIN/identifiers.

Still open for the capture: the `chgSta` 0..3 mapping, `lbFullcap` on the
AZE0, `ChargeOption`, `acExpectSum`, `ave ele cmp AC ON/OFF`, the exact
`evsest2` / `priAcDcm` bits, the heater "granted" bit (0x50A vs 0x50B), the
battery-heater command, and a remote command from the factory TCU of a 2015 car
(a climate start of an older car is public, see [leaf-2015.md](leaf-2015.md)).

## Reference sources

- OVMS: `vehicle/OVMS.V3/components/vehicle_nissanleaf/` (`src/vehicle_nissanleaf.cpp`
  RX handlers 1111–1986, commands 2231–2380, wake-up 2903–2987; `docs/index.rst`),
  commit `bdad08e7`, MIT licence.
- `leaf_can_bus_messages`: `EV-can_AZE0.dbc`, `CAR-can_AZE0.dbc`, `README.md`,
  commit `6eca0f8d`, GPL-3.0.
- `esp32-obd-dongle` (`firmware/leaf-tcu/`), https://github.com/kk6axq/esp32-obd-dongle,
  commit `7b075ba`, GPL-3.0: ESPHome port of the OVMS code. Its payloads are
  therefore not independent of OVMS; its field test is.
- `NissanLeafCANData`, https://github.com/ukoda/NissanLeafCANData, commit `fec9053`:
  raw 2015 captures by danjulio. No licence file: only facts are quoted, no data copied.
- `Carwings capture`, http://www.savvycan.com/leaf-cc-remotely.zip: factory remote climate start, by Collin Kidder,
  described in [leaf-2015.md](leaf-2015.md). No licence file either: no data copied.
- Community CAN sheet, linked from the OVMS source (tab `EVcan`, rows 56e and 68c):
  https://docs.google.com/spreadsheets/d/1EHa4R85BttuY4JZ-EnssH4YZddpsDVu6rUFm0P7ouwg
- See [references/](../references/README.md). Only short factual extracts
  (identifiers, masks, scales, frame bytes) are used here.

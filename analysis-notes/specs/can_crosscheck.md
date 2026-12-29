# CAN cross-check — AZE0 (2013–2017, 24 kWh) signals and commands vs. public sources

Literature cross-check of the factory TCU's EV signal catalogue (NOTES.md §4/§14)
against two independent public sources. **No byte offset stated here unless at least
one source contains it**; gaps are `[?]`. Evidence tags per row:
`both agree` (OVMS code + DBC), `one source` (only OVMS code or only DBC),
`conflict` (sources disagree), `[?]` (neither source pins it).

## 1. Summary

- Confidence **medium**. The battery/charger/climate telemetry (lbCapr, lbSoc, lbSoh,
  capacity bars, charge-time mux, qccondet, acvoljudg, heatingExist, charge power/status)
  is double-confirmed: OVMS's AZE0 RX path and dalathegreat's AZE0 DBC agree on frame ID,
  bit layout, scale and sentinels.
- The command side (0x56E) is confirmed by both sources, including the DBC's explicit
  "TCU (100ms) RemoteCommand message … See OVMS implementation" comment. **Stop charge
  has no CAN command in either source** — OVMS only has the 0x1DB man-in-the-middle CRC
  hack, exactly as the notes predicted.
- Four firmware signals have **no frame in either source** (ChargeOption, acExpectSum,
  `ave ele cmp AC ON/OFF`, heatingStartStopExist as a discrete bit) and three more are
  only plausibly inferred (chgSta 0..3 enum, evsest2, priAcDcm bit) — they need a capture
  (§10).
- The M67 pin story is the weakest area: OVMS docs say "pin 11" (+12 V, ZE0), the
  car-hacking wiki's 40-pin M67 table lists CAN pairs on 6/7 and 26/27 with pin 10 =
  "Wake Up/Ign" — it contradicts both OVMS and the repo's own AV-538 claim (9/10). Marked
  `conflict`; the repo's service-manual verification must be re-checked against a car.

## 2. Sources and commits

| Source | Where | Commit | License |
|---|---|---|---|
| OVMS v3, `vehicle_nissanleaf` component | `/home/mguaylam/Documents/Chlorophyll/_ref/ovms/vehicle/OVMS.V3/components/vehicle_nissanleaf/` | `bdad08e777c1d327d66746eda88b88ce54a4adc0` (2026-12-27, merge PR #1651) | MIT — `(c) 2011-2017 Open Vehicles` (`_ref/ovms/LICENSE`); the component files carry the MIT-style permission notice with `(C) 2017 Tom Parker` (`src/vehicle_nissanleaf.cpp:11`) and `(c) 2026 Beat-YT` (`src/nl_body.cpp:5`, `src/vehicle_nissanleaf.h:12`) |
| dalathegreat `leaf_can_bus_messages` | `/home/mguaylam/Documents/Chlorophyll/_ref/leaf_can/` | `6eca0f8d2f2103412b160f241f7e14e9181fecad` (2026-07-06, merge PR #17) | **GPL-3.0** (`_ref/leaf_can/LICENSE`) |

Files used: `vehicle_nissanleaf.cpp` (3191 ln), `.h` (348), `src/nl_body.cpp` (294),
`docs/index.rst` (374); DBCs: `EV-can_AZE0.dbc` (EV bus, 2013–2017 24/30 kWh),
`CAR-can_AZE0.dbc` (CAR bus), `EV-can_ZE0.dbc`, `EV-can_ZE1.dbc`, `QC-CAN_ALL.dbc`
(CHAdeMO), `README.md`. The rendered docs site `docs.openvehicles.com/en/latest/
vehicle/nissanleaf/index.html` returned **HTTP 404** — `docs/index.rst` (the source of
that page) is cited instead. DBC message IDs below are hex; **line numbers refer to the
raw DBC files**, where `BO_` ids are decimal (`BO_ 1468 x5BC` = 0x5BC).

Bit numbering: DBC (Vector) numbering — bit 0 = byte 0 LSB, `s|l@0` = Intel/LSB-first
(start bit = LSB), `s|l@1`-style Motorola = big-endian sawtooth (start bit = MSB). OVMS
cites raw byte/mask expressions; every pair below was checked for equivalence.

## 3. Signal → CAN frame table (firmware signal catalogue)

FW names/ranges from NOTES.md §4. Bus: **EV** = EV-CAN (OVMS CAN1, `vehicle_nissanleaf.cpp:1112`,
`docs/index.rst:133`), **CAR** = CAR-CAN (OVMS CAN2, `:1989`, `docs/index.rst:134`).
Derived byte/bit expressions are from OVMS code or trivially from the DBC start/len.

| FW signal (range) | CAN ID / bus | DBC signal (start\|len@ord, scale) | OVMS extraction (line) | Scale / unit / sentinel | Status |
|---|---|---|---|---|---|
| lbCapr, GIDs ≤300, 0x3FF n/a | **0x5BC EV** | `LB_Remain_Capacity_GIDS 7\|10@1` (EV-can_AZE0.dbc:69), [0..500] gids | `gids = d[0]<<2 \| d[1]>>6`, skip 1023 (:1770–1781) | 1 GID = 80 Wh (`vehicle_nissanleaf.h:59`; DBC 0x5B3 comment) | **both agree** |
| lbSoc, 1/10 % ≤1000, 0x3FF n/a | **0x55B EV** | `LB_SOC 7\|10@1` (EV-can_AZE0.dbc:95), [0\|1000] "%+1", 0.1 % | `soc = d[0]<<2 \| d[1]>>6`, skip 0x3FF, /10 % (:1630–1640) | 0.1 % | **both agree** |
| lbSoh, % ≤100, 0x7F n/a | **0x5BC EV** | `LB_Capacity_Deterioration_Rate 33\|7@1` (EV-can_AZE0.dbc:72), % | `soh = d[4]>>1` (:1719–1727) | % ; OVMS does **not** filter 0x7F | **both agree** |
| realCapSeg / fullCapSeg 0..31 | **0x5BC EV** | `LB_Remaining_Capacity_Segments_0 mux0 / _1 mux1 16\|8@1` (EV-can_AZE0.dbc:70,78); mux flag `LB_Remain_Cap_Segment_Swit_Flag 32\|1@1` (:73) | `mx_bars = d[4]&1`; AZE0: bars = map15to12[`d[2]>>4`] (:1733–1758) | 0..15 → 0..12 bars on AZE0; FW range ≤31 allows either scale | **both agree** (mux position; AZE0 nibble = OVMS + DBC mux) |
| chargeTime100v/200v/200v6kw, min, 0x7FF n/a | **0x5BC EV** | mux `LB_Remain_Charge_Time_Condition 41\|5@1` (:75: 0 QC, 5 6 kW full, 8 200 V full, 11 100 V full, 18/21/24 = 80 %); value `LB_Remain_Charge_Time 52\|13@1` (:76), 0x1FFF n/a | `mx = (d[5]<<3\|d[6]>>5)&0x1f`; `val = (d[6]<<8\|d[7])&0x1fff` (:1827–1906) | minutes; **13-bit, 0x1FFF** vs FW 11-bit 0x7FF — S12 must narrow | **both agree** (IDs/mux), `conflict` field width FW↔DBC |
| 〃 alternate | **0x5B9 EV** | `ChargeTime_100V 18\|11@1`, `ChargeMinutesRemaining 2\|11@1` (EV-can_AZE0.dbc:133–134) — msg flagged "Only env200 and USDM LEAF?" (:131) | OVMS parses **CAR** 0x5b9: chargebars `(d[1]&0xF8)>>3`, 3 kW minutes `(d[1]&7)\|d[2]` (:2132–2142) — but CAR DBC has **no** 0x5B9 | 11-bit — matches FW width | `conflict` (bus/variant unclear) |
| lbFullcap, GIDs, orig=(raw+250)×80 | **0x5BC EV** | no AZE0 full-GID signal; `LB_MaxGIDS 44\|1@1` (:77) marks 30 kWh mux; 0x59E `LB_Full_Capacity_for_QC 20\|9@1 ×100` Wh (:280) is QC-only capacity | OVMS `(raw+250)*80` **only on ZE0** from `((d[1]&0x3F)<<4)\|d[2]>>4` (:1794–1800); AZE0 max from config/0x5BC mux1 (:1812–1819) | FW formula = OVMS ZE0 branch exactly | `one source` / `[?]` on AZE0 |
| chgSta 0..3 | **0x390 EV** (6-bit) | `OBC_Charge_Status 46\|6@1` (EV-can_AZE0.dbc:293; "From OVMS code": 1 idle/QC, 2 finished, 4 charging/interrupted, 8/9 idle, 12 timer-wait) | `switch((d[5]>>1)&0x3f)` → OVMS states (:1388–1414) | 6-bit charger status; FW 0..3 is a **derived** enum, no source defines it | `both agree` on frame, `[?]` on 0..3 mapping |
| 〃 charge-interrupted | **0x1D4 EV** | `ChargeStatus 52\|5@1` (:178; "user aborts charge, the highest MSB will go low") | `(d[6]>>7)==0` while charging → INTERRUPTED (:1117–1123) | bit63 of frame | **both agree** |
| qccondet 0/1 | **0x390 EV** | `OBC_Flag_QC_Relay_On_Announcemen 38\|1@1` (:289; FQCRELAYST) | `qc_state = d[4]&0x40` (:1335, :1339) | VAL 1/2 (DBC's 2-bit labels on a 1-bit field — DBC quirk) | **both agree** |
| acvoljudg 0..2 | **0x390 EV** | `OBC_Status_AC_Voltage 27\|2@1` (:288; ACVOLST: 0 none, 1 100 V, 2 200 V, 3 abnormal) | `((d[3]>>3)&0x03)*110` V (:1363–1364) | 0..3 in DBC vs FW valid ≤2 (3 = abnormal wave) | **both agree** (frame); minor range note |
| evsest2 0/1 | [?] | no EVSE signal in AZE0 DBCs; candidates: 0x390 `d[3]&0x20` AC relay (OVMS-only, :1334) → pilot (:1341–1347); ZE0 `OBC_Normal_Charger_Relay_Status_Flag 38\|1@1` (EV-can_ZE0.dbc) | OVMS `ms_v_charge_pilot` | — | `one source` / inferred, `[?]` exact bit |
| vcmStatus ∈{0,2} | **0x50B EV** / **0x50A CAR** | `VcmActivation 17\|2@1` (EV-can_AZE0.dbc:260) VAL 0 NON 2 READY; `VcmActivation 7\|2@1` (CAR-can_AZE0.dbc:296) same | OVMS does not parse it | 0 = NON, 2 = READY — matches FW ∈{0,2} exactly | `one source` (DBC; exact FW match) |
| vcmShift P/R/N/D 0..3 | **0x421 CAR** (+0x11A/0x174) | `DashShifterPosition 7\|5@1` (CAR-can_AZE0.dbc:278): 1 Park, 2 Rev, 3 N, 4 Drive, 5 ECO; 0x11A EV `JoystickGearPosition 4\|4@1` (:151): 0/2/3/4; 0x174 CAR `ShifterPosition 24\|8@1` AA/BB/99 (CAR-can_AZE0.dbc:84) | `(d[0]>>3)&7`: 0/1 park, 2 rev, 3 N, 4/7 D (:2057–2079) | FW P/R/N/D derived from this enum | **both agree** (0x421); `conflict` park encoding (OVMS park at `>>3`∈{0,1}, DBC park = 1) |
| priAcDcm 0/1 | **0x54B EV** (+CAR relay) | `ClimateControlStatus1 0\|8@1` (:265: 0 CC on / 1 off; 2013: 0x10/0x11) | d[0]==0x10 climate on (2013–15) (:1530); remote heat d[1]==0x4b, cool d[1]==0x71 (:1536–1537) | no named 0/1 "remote AC active" bit | `one source` / inferred, `[?]` exact bit |
| heatingExist 0/1 | **0x5C0 EV** (+CAR relay) | `LB_HEATEXIST 32\|1@1` (:224: 0 without, 1 with) | `d[4]&0x01` (:1976–1979) | — | **both agree** |
| heatingStartStopExist | **0x5C0 EV** | heater-mail signals only: `LB_Heating_Start_Send_Request 5\|1@1` (:221), `LB_Heating_Stop_Send_Request 4\|1@1` (:222), `Batt_Heater_Mail_Send_Request 8\|1@1` (:223), `LB_NextWakeupTimeForBatterHeater 48\|5@1` min (:225) | OVMS heatrequested = `d[1]&0x01` (:1979); "granted" = **0x50A EV** `d[6]&0x20` (:1421) — DBC defines bit 53 as `Batt_Heater_Mail_Send_OK` on **0x50B**, not 0x50A | no "start/stop supported" bit exists | `[?]`; `conflict` 0x50A vs 0x50B for the granted/OK bit |
| ChargeOption 6 kW 0/1 | [?] | nothing in AZE0 DBCs; only indirect: presence of condition value 5 ("6 kW Full") in the 0x5BC charge-time mux | nothing | — | `[?]` |
| acExpectSum 0..30 | [?] | candidates: **0x54F EV** `ACPowerConsumption 8\|8@1` "50W/bit?" (:138); **0x510 CAR** `ClimateControlPowerConsumption 25\|6@1` 0.25 kW (CAR-can_AZE0.dbc:316) | nothing (OVMS reads 0x54F/0x510 temps/fan only) | FW max 30 ≈ 1.5 kW at 50 W/bit | `[?]` |
| ave ele cmp AC ON/OFF 0..1022 | [?] | no 10-bit consumption signal in AZE0 DBCs (0x510 CAR has 5–8-bit integrated consumption fields) | nothing | — | `[?]` |
| CAN status | — | — | — | S12-internal (controller state), not a frame — NOTES §4 row 0x7F | n/a |

Supporting frames also parsed by OVMS (AZE0-relevant): 0x1DB current `LB_Current 7|11@1`
0.5 A signed (:1161), voltage `LB_Total_Voltage 23|10@1` 0.5 V (:1171), dash SOC
`LB_Usable_SOC 32|7@1` (:1199 vs DBC :90); 0x1DC power limits (:1249–1259 vs DBC :102–114);
0x390 charge/max power 9-bit ×0.1 kW (:1332–1333 vs DBC :171,180); 0x5A9 range
`RangeInstrumentCluster 15|12@1 ×0.2 km`, 0xFFF when charging (:2122–2128 vs EV DBC :214);
0x5C5 odometer 24-bit (:2172–2179 vs CAR DBC :410); 0x54C ambient `×0.5−40` (:1587–1590 vs
EV DBC :146); 0x54B fan/vent/intake (:1441–1489 vs EV DBC :207–209).

## 4. Bus parameters and wiring

- **Bitrates: both 500 kbit/s** — `RegisterCanBus(1…CAN_SPEED_500KBPS)` and
  `RegisterCanBus(2…CAN_SPEED_500KBPS)` (`vehicle_nissanleaf.cpp:255–256`). `one source`
  (OVMS only; the DBCs encode no bitrate, leaf_can README is silent).
- **Which bus the TCU exposes:** the TCU *transmits* on EV-CAN pre-2016 and on CAR-CAN
  from 2016 (`:2240–2251`, `docs/index.rst:133–134` "pre-2016 TCU/remote commands" /
  "2016+ TCU/remote commands"); `EV-can_AZE0.dbc:309` defines 0x56E sender **TCU** on EV
  bus. The 2013–2015 procedure requires the TCU's CAR-CAN connection removed for remote
  climate (`docs/index.rst:178–184`), so the factory TCU is wired to **both buses**.
- **M67 connector pins** `conflict`: OVMS docs name only **pin 11** ("+12 V … EV System
  Activation Request Signal", ZE0 section, `docs/index.rst:160–167`) and point to
  carhackingwiki `Telematics_Control_Unit_(TCU)#M67_(NAM)` (:279). That wiki's 40-pin
  M67 table lists pins **6/7 = CAN-H/CAN-L**, **26/27 = M CAN-H/L**, **10 = Wake Up/Ign**,
  **11 = Mic Out Gnd** and never uses the name "EV System Activation Request". Neither
  fetched source supports the repo's claim of M67 9/10 = EV CAN H/L (its own
  `[VERIFIED: AV-538]` service-manual citation stands alone) — re-verify on hardware.
- **OVMS needs both buses for remote climate?** Yes as wired: pre-2016 commands go out
  on EV (`:2249–2250`), 2016+ on CAR (`:2243–2244`); wake frames EV (`:2951–2952`) or CAR
  (`:2961–2966`); OBD polls split across buses (charger ISOTP 0x797→0x79a on bus 2, BMS
  0x79B→0x7BB on bus 1, `:95–108`). AZE0 CAR-bus RX whitelist in the MCP2515 filter
  comment: 0x421/0x5a9/0x5b3/0x5b9/0x50a/0x510, 0x60d/0x625, 0x355/0x35d, 0x385/0x765,
  0x5c5/0x50d, 0x79a/0x358 (`:359–379`).

## 5. Command frames (TCU → car)

All remote commands target **0x56E** (`WriteStandard(0x56e, …)`, `:2320`); DBC:
`BO_ 1390 x56E: 1 TCU`, comment "TCU (100ms) RemoteCommand message … varies in length
depending on which remote command … Enable climate control, disable climate control,
start charging, auto disable climate control, unlock doors and lock doors. See OVMS
implementation" (`EV-can_AZE0.dbc:614–618`; same comment in ZE0/ZE1 DBCs, `:309–313`).
Length: **1 byte (EV bus) before MY2016, 4 bytes (CAR bus) from 2016** (`:2240–2251`,
`:2320`). Payloads (`:2253–2297`):

| Command | Bytes (DLC 4) | Line |
|---|---|---|
| Remote climate ON (`ENABLE_CLIMATE_CONTROL`) | `4E 08 12 00` | `:2255–2262` |
| Remote climate OFF (`DISABLE_CLIMATE_CONTROL`) | `56 00 01 00` | `:2263–2269` |
| Start charging (`START_CHARGING`) | `66 08 12 00` | `:2270–2276` |
| Auto-disable climate (`AUTO_DISABLE…`) | `46 08 32 00` | `:2277–2283` |
| Unlock doors | `11 00 00 00` | `:2284–2290` |
| Lock doors | `60 80 00 00` | `:2291–2297` |

Repetition/wake sequence (`RemoteCommandHandler` `:2972–2987`, timer `:2332–2374`):
first a **wake-up** — ≤2012: `0x68C` 1×`00` on EV + activation pin high (`:2926–2939`);
2013–2015: `0x679` 1×`00` and `0x5C0` 8×`00` on EV ("shotgun approach", `:2944–2955`);
2016+: `0x68C` 1×`00` then 50 ms later `0x56E` DLC4 `46 08 00 00` on CAR (`:2957–2970`).
Then the command frame is repeated **24× at 100 ms** (`REMOTE_COMMAND_REPEAT_COUNT`,
`vehicle_nissanleaf.h:68`; timer period `:268`). For <2013 cars the activation pin is
released 1.0 s in (`ACTIVATION_REQUEST_TIME` = 10 tenths, `.h:69`; `:2356–2368`). After
the last climate-ON frame, a one-shot timer sends `46 08 32 00` 1 s later (`:2351–2354`,
`:2376–2380`) — as coded, read before reusing.

**Stop charging — no 0x56E command exists.** OVMS only has the man-in-the-middle hack:
after `STOP_CHARGING`, for the next 10 received `0x1DB` frames rewrite
`b1 = (d[1]&0xE0)|2` (DBC: `LB_Failsafe_Status 8|3@1`, value 2 = "Charging Mode Stop
Request", EV-can_AZE0.dbc:83–84), increment the PRUN counter `b6 = (b6+1)%4` and re-sign
with the Nissan CRC8 table (`:1150–1158`, CRC `:289–314`). This is the only known
stop-charge method in either source — the factory method (what the S12 sends) remains
unknown. Charge-timer ("timer charge") setting: nothing in either source `[?]`.
**Battery heater remote start/stop: not implemented in OVMS** (metrics only); DBC shows
only the LBC's own request bits (§3); command unknown `[?]`.

## 6. EV System Activation Request (discrete)

- OVMS drives a configured GPIO ("EGPIO port", default 1, `vehicle_nissanleaf.h:49,312`)
  high for the command duration, released 1.0 s after start on <2013 cars (`:2356–2368`).
  Docs: wire **OVMS DA26 pin 18 (Ext 12 V) to TCU pin 11** so the "EV System Activation
  Request Signal" gets +12 V — documented for **ZE0 (2011–2012)** with schematic
  (`docs/index.rst:160–172`).
- Why CAN alone is not enough (gen 1, per code comment `:2918–2923`): without the
  activation signal, remote climate "will only work during charging" and remote charging
  "won't work at all" — the car's EV system must be woken; on 2013–2016 OVMS instead
  requires the **TCU unplugged** because the TCU "will override the remote climate
  control CAN messages" (`docs/index.rst:174–184, 267–271`).
- Implication for the replacement TCU: keep the discrete line driven (factory TCU
  presumably asserts it before sending 0x56E), **but the AZE0-side pin number and
  whether the AZE0 TCU drives it at all are not stated by either source** `[?]` — the
  +12 V pin-11 evidence is ZE0-specific; the wiki's M67 table conflicts (§4).

## 7. Power / ignition state and bus sleep

- **Key-on / ready:** CAR 0x50D `ReadyLampSignal 23|2@1` (CAR-can_AZE0.dbc:306) =
  `d[2]>>6 == 2` → car on (`:2092–2101`; header comment `.h:335`). CAR 0x60D
  `BCM_VehicleState 9|2@1` (:486): 0 off, 1 acc pressed, 2 booting, 3 on/ready — OVMS
  `(d[1]>>1)&3` (`:2203–2219`). Pre-2013 fallback: 0x60D state 0 clears on (`:2203–2212`).
- **Awake:** any 0x60D with state 1–3 sets `ms_v_env_awake` (`:2217`); cleared when the
  metric goes stale without frames (`:2453–2456`). CAR-bus liveness timestamps on every
  CAN2 frame (`:1991`). On EV bus, presence of 0x1DB/0x284 traffic is the de-facto awake
  signal; 0x50B EV `HCM_WakeUpSleepCmd 30|2@1` (EV-can_AZE0.dbc:258) exposes the VCM
  GoToSleep(0)/WakeUp(3) command — useful for a listen-only design.
- **Sleep behaviour:** no numeric bus-sleep timeout in either source `[?]`. Qualitative:
  ZE1 only — CAR bus is off when parked/charging and waking it burdens the 12 V battery
  (`:73–76`); the body network sleeps when BCM 0x35D stops, and BCM 0x60D runs every
  100 ms when up — 300 ms without one = BCM down (`nl_body.cpp:38–45,141–145`); the LBC
  publishes its own `LB_SleepEnabled` (0x55B, Refuse/ReadyToSleep, EV-can_AZE0.dbc:100)
  and `LB_NextWakeupTimeForBatterHeater` (0x5C0 EV DBC :225).
- **Standby power budget inputs:** CAR 0x292 `LeadAcidBatteryVoltage 24|8@1` 0.1 V steps
  (CAR-can_AZE0.dbc:195); OVMS treats 12 V > 12.8 V as DC-DC charging (`:2434–2441`).

## 8. What the car may expect from the TCU on the bus

- **0x56E reception** by the VCM (§5) — the only TCU TX frame defined in any DBC
  (EV AZE0/ZE0/ZE1). Dala's log note on the payload byte: "0x46 when car is turned ON,
  then goes to 0x86 when you turn the vehicle OFF" (`EV-can_AZE0.dbc:616`) — suggests the
  frame (or a sibling) also carries a power-state byte; `[TO MEASURE]`.
- **No TCU heartbeat** is defined in either source `[?]`.
- **Diagnostics:** the car's tools address the TCU as ISOTP 0x746 (query) / 0x783
  (response) (`leaf_can README.md:47`) — a replacement may need to answer those `[?]`.
  (The UDS pair 0x2EA/0x30F in NOTES §13 is not in these two sources.)
- **Body commands** (OVMS as stand-in): charge-port lid via BCM frame 0x35D
  `00 03 00 00 00 08` (byte1=3 keeps the body net awake; byte5=0x08 lid request,
  `nl_body.cpp:90–95,157–169`); lock/unlock/horn/lights are BCM ISOTP active tests in
  session 0xC0 on 0x745 (`nl_body.cpp:97–119`; `docs/index.rst:103–122`). These are
  BCM-role frames — OVMS spoofs them; nothing says the factory TCU sends them.

## 9. Corrections to the existing candidate table (`_ref/chlorophyll_repo/docs/evcan-telemetry.md`)

| Candidate row | Verdict |
|---|---|
| 0x1DB current/voltage/SOC | OK, but "SOC/limit flags" = dash SOC is the 7-bit `LB_Usable_SOC` (byte 4, 1 %); the 0.1 % SOC lives on 0x55B |
| 0x1DC | OK (power limits, 0.25/0.1 kW) |
| 0x55B SOC | OK (`both agree`) |
| 0x5BC GIDs/bars/SOH | OK — plus it also carries the charge-time mux (missing from the row) |
| **0x5B3** | Wrong bus/scope: on AZE0 it exists only on **CAR-CAN** (VCM relay, CAR-can_AZE0.dbc:371); EV-CAN 0x5B3 is ZE1-only. OVMS's AZE0 parser has it **commented out** with "no 5b3 messages in the ZE0 or AZE0 captures" (`:2145–2170`) — keep, but move to CAR bus and mark unconfirmed |
| 0x5C0 | OK (heater bits + muxed history/temps, EV + CAR relay) |
| **0x11A** | Exists in EV-can_AZE0.dbc:150 (VCM: gear `d[0]>>4`, CarOnOffStatus `d[1]>>6` values 4/8, VCM heartbeat 85..170) but **OVMS's AZE0 path never parses it** (gear from CAR 0x421) — supported by DBC only |
| **0x1F2** | Exists in EV-can_AZE0.dbc:186 (VCM, 10 ms: `Charge_StatusTransitionReqest 21|2@1` 0/1/2/3, keep-SOC, V2H detect) — a **VCM→LBC request frame**, not the TCU charge command; the lead analyst's doubt is half-right (absent from OVMS, but present in DBC) |
| 0x390/0x393 | OK — 0x390 is the AZE0 charger status frame; 0x393 is a second OBC frame (little content) |
| **0x60D** | On AZE0 it is the **CAR-bus BCM** GeneralStatus7 (doors/locks/lights/`BCM_VehicleState`); the EV-bus 0x60D in EV-can_AZE0.dbc:312 is flagged e-NV200-only. "Plug lock" bits are the door-lock bits |
| 0x54B/0x54C | OK — present on both buses (EV: HVAC origin; CAR: VCM relay) |
| Missing rows | 0x56E (TCU commands!), 0x50A/0x50B (`VcmActivation`, wake cmd), 0x50D (ready), 0x35D (BCM control), 0x510 (climate active, charge mode), 0x5A9 (range), 0x5C5 (odometer), 0x284 (speed), 0x5B9, 0x59E |
| Lead-analyst suspicions (NOTES §14) | **Confirmed**: 0x11A/0x1F2/0x5B3 absent from OVMS's AZE0 RX path; **0x380 and 0x5BF are ZE0 charger frames** — EV-can_ZE0.dbc:251 (x380 OBCpd) and :268 (x5BF OBCpd: J1772 limiter, charger status), absent from EV-can_AZE0.dbc; OVMS gates 0x380 on `m_ZE0_charger` (`:1285–1287`) |

## 10. Items needing a listen-only capture

1. `chgSta` 0..3 enum (map from 0x390 6-bit status / 0x1D4 ChargeStatus).
2. `lbFullcap` on AZE0 24 kWh (does 0x5BC ever mux GIDs=full? FW formula (raw+250)×80 is the ZE0 branch).
3. `ChargeOption` (6 kW flag — correlate with 0x5BC condition value 5 presence).
4. `acExpectSum` (0..30) and `ave ele cmp AC ON/OFF` (0..1022) — no frame identified.
5. `evsest2` exact bit (0x390 `d[3]&0x20`? 0x510 `ChargeMode`?), `priAcDcm` exact bit on 0x54B.
6. `heatingStartStopExist` — and whether the granted/OK bit is 0x50A b6.5 (OVMS) or 0x50B b6.5 (DBC).
7. Whether an AZE0 sends any pre-2016-style 1-byte 0x56E on EV-CAN while parked (DBC says TCU, 100 ms).
8. CAR-bus 0x56E 4-byte behaviour on 2013–2015 cars (DBC has no CAR 0x56E at all).
9. M67 pin audit: 9/10 vs wiki 6/7+26/27 vs OVMS "pin 11" (§4/§6).
10. Bus sleep timing after key-off (both buses) for the standby budget; 0x50B `HCM_WakeUpSleepCmd` transitions.
11. Remote battery-heater start/stop command and charge-timer setting — unknown in both sources.
12. Stop-charge factory method (0x56E variant? LBC mail?) vs OVMS 0x1DB MITM.

## 11. Citations

- OVMS: `vehicle/OVMS.V3/components/vehicle_nissanleaf/src/vehicle_nissanleaf.cpp` (lines
  as cited; RX handlers 1111–1986, commands 2231–2380, wakeup 2903–2987),
  `src/vehicle_nissanleaf.h:48–69,312–335`, `src/nl_body.cpp:35–268`,
  `docs/index.rst:81–97,130–136,156–203,264–314`, `LICENSE` (MIT). Short factual extracts
  (IDs, masks, scales, frame bytes) only.
- dalathegreat: `EV-can_AZE0.dbc` / `CAR-can_AZE0.dbc` / `EV-can_ZE0.dbc` (message/signal
  names + line numbers as cited), `README.md:31–65` (OBD poll pairs incl. TCU 0x746/0x783),
  `LICENSE` (GPL-3.0). Note the DBC's own comments credit OVMS for several signal
  definitions (e.g. `OBC_Charge_Status` "From OVMS code") — the two sources are already
  cross-pollinated; genuinely independent agreement is strongest where OVMS predates or
  the DBC comment says "Dala:".
- Tie-breaker (third source, unverified fetch): nissanleaf.carhackingwiki.com
  `Telematics_Control_Unit_(TCU)` — M67 40-pin table (pins 6/7, 26/27, 10, 11) — used
  only to flag the §4/§6 conflict. docs.openvehicles.com page: 404, not used.

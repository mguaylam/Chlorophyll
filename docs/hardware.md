# Hardware

> **Status: proposal, not final.** This BOM is a starting point for
> discussion; nothing has been bought, assembled, or validated.

Draft schematic and parts list, with the exact parts proposed: [hardware/](../hardware/README.md).

## Architecture: carrier board plus plug-in modem

A simple custom board carries what touches the car. The LTE modem is a bought
**mini PCIe card**, socketed and screwed down, so it can be replaced without
redesigning the board.

| Function | Part | Rationale | Status |
|---|---|---|---|
| Vehicle connector | Hirose `GT25H2-40DP-2.2H(10)` | Current equivalent of the original M67, see [tcu-board.md](tcu-board.md) | Proposal, test fit first |
| MCU | ESP32-S3-WROOM-1 **N8** or N16, soldered | Native USB OTG (Phase 2), TWAI/CAN, deep sleep. Without PSRAM it is rated to 85 °C, against 65 °C for the N16R8 `[VERIFIED: Espressif datasheet]` | Proposal |
| LTE modem | **SIM7600G-H mini PCIe**, or SIM7600NA-H for B71 | 50.8 × 31 mm card with UART on the edge connector, so the MCU's USB stays free for the navi | Proposal, bench test first |
| SIM | Holder under the original SIM door | Swappable without opening the case | Proposal |
| CAN transceiver | SN65HVD230 (SO-8) | Cheapest at JLCPCB, runs on 3.3 V, still listens in standby (0.37 mA). Less robust than the original TJA1041AT: bus pins −4 to 16 V. The TJA1043T is the sturdier, dearer alternative | Proposal, see [Cost](../hardware/README.md#cost) |
| Navi USB connector | Hirose `GT17HN-16DP-2H(56)` or `(58)` (M68) | Wired to the ESP32-S3 native USB, as a USB device | Proposal; drawing matches the original `[TO MEASURE: fit in the harness]` |
| Cellular antennas | Roof antenna through M113 (Hirose `GT16C-1P-DS`) and a U.FL cable; small LTE antenna in the case as the second one | Same plug as the original `GT16C-1P-H`, which cannot be bought in small numbers | Proposal, reception to compare |
| 12 V output | Footprint for a protected high-side driver, **unpopulated** | Only for the "pin 11" activation wire, needed up to 2012 and most likely not on a 2015 car ([leaf-2015.md](leaf-2015.md)) | Optional |
| Power supply | 12 V to 3.3 V, 2 A for the modem | Must survive load dump, with a very low no-load current | `[TBD: automotive-rated buck, TVS]` |
| 5 V rail | None | Only a TJA1043T or TCAN1043A-Q1 would need one | Removed |

Nothing has been bought. **Order of work**: test-fit the connector, validate
network and standby current on the bench with bought modules, then order the PCB.
The TCU uses MQTT for the car and HTTPS for the navigation unit
([architecture.md](architecture.md)); the board
must not depend on that choice.

### One board, three functions, split assembly

CAN, navi USB and cellular are all designed into the **first** board. Unused parts can
stay unpopulated. The goal is the lowest cost with the least soldering risk:

| Who | What |
|---|---|
| Factory (JLCPCB Economic assembly, one side only) | Power supply, CAN transceiver, level shifters, protections, mini PCIe socket, SIM holder, U.FL |
| By hand | M67, M68, M113, ESP32-S3 module, programming header |
| Plugged in | LTE modem card and its antennas |

- **ESP32**: soldered as a WROOM module, not a socketed dev board. A dev board adds
  height, contacts exposed to vibration, and a regulator, USB bridge and LED that draw
  standby current.
- All factory parts go on the top side: two-sided assembly needs the dearer Standard tier.
- Test points and series jumpers on 3.3 V, modem supply, CAN and USB, so each
  block can be brought up separately.
- USB VBUS direction must be measured before the schematic is frozen, see
  [pinout.md](pinout.md). Never feed VBUS from this board by default.

### Modem electrical notes

From the SIMCom SIM7600 PCIE hardware design V1.03. The exact variant bought may
differ `[TO CONFIRM: datasheet of that variant]`.

- Supply 3.0 to 3.6 V, 2 A capability. It starts when 3.3 V appears: the MCU must be
  able to cut that rail.
- UART on edge pins 11 CTS, 13 RTS, 17 RXD, 19 TXD, 44 RI, 46 DTR. Levels are
  **1.8 V**: a level shifter is needed.
- SIM signals on pins 8, 10, 12, 14 and 16 (detect).
- **LTE sleep: 4.6 mA typical at 3.3 V**, GNSS off and no USB connection, while still
  receiving SMS. Idle without sleep: 17.5 mA.
- Normal operation -30 to +80 °C, extended -40 to +85 °C.

### Placement

Board coordinates as in [tcu-board.md](tcu-board.md), about ±1 mm.

- Modem and socket: X 73 to 133, Y 5 to 36 mm, under the label. About 10 mm tall
  `[TO CONFIRM: socket height]` for about 19 mm free.
- SIM holder: under the door, X 31 to 48, Y 21 to 50 mm, long side along Y, hinge at the top like
  the original.
- ESP32: away from the end-wall inserts, or the WROOM-1**U** version with an external
  antenna.

### Rejected options

- **LilyGO ESP32 + modem board on headers**: about 28 mm tall by extrapolation from
  the older model (111 × 33 × 20 mm), too high for the case. Fine on the bench.
- **A7670G**: the previous reference, cheaper and Cat-1. Dropped because the
  swappable format matters more; still valid if found as a mini PCIe card.

### Modem choice: international design, regional part

Chlorophyll is meant to be **international**: nothing in the protocol or firmware
logic is modem-specific, and each builder picks a card whose LTE bands match
their region.

**Why LTE, not 5G or 2G/3G:**

- The original TCU was **2G-only**, and 2G/3G are shutting down (Telus 3G off
  since **March 2025**; Rogers/Bell phased to **2027**) `[VERIFIED: carrier
  announcements — see sources]`. So LTE is mandatory now.
- **5G brings nothing here**: a check-in exchanges small JSON messages. RedCap M.2
  modules were listed at about US$95 to 170 in Dec. 2026, and they mainly use USB,
  which would compete with the navi link. 5G networks keep an LTE fallback.

### Regional LTE band reference

The modem must cover the operator's LTE bands. Canada (the maintainer's unit):

| Carrier(s) | Core LTE bands | Notes |
|---|---|---|
| Rogers / Bell / Telus | **B4, B7, B12, B13, B66, B71** (+ historical B2, B5, B17, B25) | They share much infrastructure `[VERIFIED: frequencycheck / carrier lists]` |

Module fit for Canada `[VERIFIED: SIMCom band lists]`:

- **SIM7600G-H (global Cat-4)**: B1/2/3/4/5/7/8/12/13/18/19/20/25/26/28/66 plus TDD
  34/38/39/40/41, integrated GNSS. **No B71** (600 MHz), weaker in some rural areas.
- **SIM7600NA-H (North America)**: B2/4/5/12/13/14/25/26/66/71 plus TDD 41. It adds
  **B71** and B14 but **loses B7** (2600 MHz), which Canadian carriers use
  `[TO CONFIRM: distributor listing; check the datasheet of the mini PCIe variant]`.
- **A7670G (global Cat-1)**: same LTE-FDD bands as the SIM7600G-H, no B71. Use the
  **`-G`** variant; `-E`/`-SA` are Europe/LATAM band sets.

Builders elsewhere: substitute the regional variant.

### Open questions on the modem

- **B71 or B7**: SIM7600NA-H has B71 but not B7, SIM7600G-H the reverse
  `[decision: coverage, availability as a mini
  PCIe card]`.
- Confirm that the carrier **accepts this modem** on the chosen plan
  `[TO CONFIRM: carrier]`. Candidate: Fizz (Quebec), about CA$20/month for 2 GB with
  unlimited texts and Canada-wide coverage on 2026-12-29. Fizz requires phones to be
  VoLTE-certified on its network; whether a modem registers is `[TO MEASURE: bench test]`.
- The SIM7600NA-H-PCIE is listed with IC and PTCRB certification
  `[TO CONFIRM: ISED and PTCRB databases]`.
- **GNSS antenna**: keep room for one connected to the modem card, so that the position
  does not depend on the navigation unit ([mqtt.md](mqtt.md), `location`)
  `[TO CONFIRM: GNSS connector on the exact card]`.
- **SMS is not needed**: a connection kept open serves as the doorbell ([mqtt.md](mqtt.md)).
- The SIM7600 can receive TCP/UDP in sleep mode `[VERIFIED: SIMCom PCIE V1.03, 5.3.3]`. Whether it
  really sleeps with a connection open is the main open question:
  [modem-bench-test.md](modem-bench-test.md) `[TO MEASURE]`.
- **Plan**: IoT SIM cards billed by use work with this modem. Simbase lists Bell, Rogers, Telus and
  Videotron at CA$0.02 per day plus CA$0.03 per MB (read 2026-12-30), about CA$1 to 2 per month here
  `[TO CONFIRM: sale to individuals]`.
- **LTE-M** (SIM7080G and others) sleeps at lower current. Not needed now: most of the standby
  current comes from elsewhere, and no compatible card was found.
- **Other cards do not fit as they are**: Quectel mini PCIe cards have the UART on other pins, at 3.3 V.

## Power budget

Constraint: the AZE0 12V battery is small (group 51R, ~12V / 43Ah)
`[TO CONFIRM: spec of the actual installed battery]`. Community consensus on
healthy parasitic drain: **< 50 mA total vehicle** `[TO CONFIRM: MyNissanLeaf
forum]`.

**Target for this TCU: < 5 mA average in standby.**

While parked, the TCU sleeps and checks in with the broker at an interval
([mqtt.md](mqtt.md)). Wake sources, all on ESP32-S3 RTC pins (GPIO 0 to
21, the only ones usable in deep sleep):

- **Timer**: the next check-in or a planned command. A check-in never touches the CAN bus.
- **CAN transceiver**: the car woke its bus. The TCU then follows the bus rules of
  [leaf-2015.md](leaf-2015.md), including silence once `0x50B` asks for sleep.
- **ACC / IGN** (M67 pins 3 and 4).
- **Modem RI and WAKE#**: a message arrived. RI is a pulse of about 60 ms, WAKE# stays low until cleared.

The 12 V battery voltage goes to an ADC1 pin through a divider that draws little
current, so that commands and check-ins can be cut back when the battery is low. The
low-power coprocessor (ULP) can sample it in deep sleep: 18 µA in its periodic pattern
`[VERIFIED: Espressif datasheet]`. It is not required for a first version.

### Average current, whole board

Estimates at 12 V with every always-on part, 50 % converter efficiency at this very light load
and an assumed cost per exchange. All `[TO MEASURE]`. They replace an earlier table that left out the
rest of the board and assumed 80 %.

| Parked | Low | Typical | High |
|---|---|---|---|
| Doorbell, keepalive 5 min | 3.4 mA | 4.9 mA | 9.8 mA |
| **Doorbell, keepalive 10 min** | 3.2 mA | **4.3 mA** | 7.7 mA |
| Doorbell, keepalive 15 min | 3.2 mA | 4.1 mA | 7.1 mA |
| Check-in every 10 min, no doorbell | 3.6 mA | 5.0 mA | 8.9 mA |

- Computed **before** the level shifter dividers were changed: this should now be about 0.8 mA lower.
- The safety check-ins of the ESP32 come on top of the doorbell.
- After each exchange the SIM7600 takes 15 to 20 s to sleep again: rare exchanges matter more than short ones.
- If the modem never sleeps, expect 9 mA or more.
- At 4.3 mA, the board alone uses 20 % of a 43 Ah battery in about 84 days.
- For long parking, switching the modem off between hourly check-ins is better: the board can do both
  (DTR sleep control and a load switch on the modem supply).

For reference, the original TCU keeps its baseband asleep and lets a small always-on
controller wake it: [stock-tcu-power-wake.md](stock-tcu-power-wake.md).

Every figure in this section is `[TO MEASURE: bench ammeter / µCurrent]` once
a prototype exists.

## Antenna

Two antennas on the modem card:

- **Main**: the original roof antenna. Car cable, M113, short track, U.FL to U.FL cable, `MAIN_ANT`.
- **Second** (receive only): a small LTE antenna in the case, on `AUX_ANT`. The two can be
  swapped if the roof antenna turns out worse for transmitting.

The roof antenna was designed for 2G (850 and 1900 MHz in North America). Owners report that
it works with a 4G module ([OVMS forum](https://www.openvehicles.com/node/2435)), without
measurements. It may be weak at 600 to 700 MHz (B12, B13, B71) `[TO MEASURE: RSRP on each input]`.
The connector itself is rated to 3 GHz, enough up to B7.

## To verify

- [x] Canadian LTE bands identified `[VERIFIED: carrier band lists + SIMCom]`
- [ ] SIM7600G-H (B7) or SIM7600NA-H (B71) `[decision]`
- [ ] The chosen plan accepts the modem `[TO CONFIRM]`
- [ ] M67 connector test fit in the harness and in the case `[TO MEASURE]`
- [ ] Standby current with a connection open, wake-up by message: [modem-bench-test.md](modem-bench-test.md) `[TO MEASURE]`
- [ ] 12V battery spec and acceptable drain `[TO CONFIRM]`
- [ ] Automotive-grade power supply design `[TBD]`
- [ ] Original antenna against a new one, in LTE, band by band `[TO MEASURE]`

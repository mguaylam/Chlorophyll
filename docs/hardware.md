# Hardware

> **Status: proposal, not final.** This BOM is a starting point for
> discussion; nothing has been bought, assembled, or validated.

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
| CAN transceiver | TJA1043T (SO-14), or TCAN1043A-Q1 | Sleep and bus wake, like the original TJA1041AT. The TCAN1043A-Q1 was pre-order only at JLCPCB on 2026-12-29 | Proposal `[TO CONFIRM: JLCPCB stock]` |
| Navi USB connector | Hirose `GT17HN-16DP-2H(55)` or `(56)` (M68) | Wired to the ESP32-S3 native USB, as a USB device | Proposal `[TO CONFIRM: drawing against the original]` |
| Cellular antenna | New LTE antenna on the modem card; M113 footprint kept, unpopulated | `GT16C-1P-H` had no stock at authorized distributors on 2026-12-29 | Proposal |
| 12 V output | Protected high-side driver, off by default | Pin 11 activation hypothesis | Proposal |
| Power supply | 12 V to 3.3 V, 2 A for the modem | Must survive load dump | `[TBD: automotive-rated buck, TVS]` |

Nothing has been bought. **Order of work**: test-fit the connector, validate
network and standby current on the bench with bought modules, then order the PCB.

### One board, three functions, split assembly

CAN, navi USB and cellular are all designed into the **first** board. Unused parts can
stay unpopulated. The goal is the lowest cost with the least soldering risk:

| Who | What |
|---|---|
| Factory (JLCPCB Economic assembly, one side only) | Power supply, CAN transceiver, level shifters, protections, ESP32-S3 module, mini PCIe socket, SIM holder |
| By hand | M67, M68, optionally M113 |
| Plugged in | LTE modem card and its antenna |

- **ESP32**: soldered as a WROOM module, not a socketed dev board. A dev board adds
  height, contacts exposed to vibration, and a regulator, USB bridge and LED that draw
  standby current.
- All factory parts go on the top side: two-sided assembly needs the dearer Standard tier.
- Test points and series jumpers on 3.3 V, modem supply, CAN, USB and the 12 V output,
  so each block can be brought up separately.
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
- SIM holder: under the door, X 31 to 48, Y 21 to 50 mm.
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
- **5G brings nothing here**: a CARWINGS packet is a few hundred bytes. RedCap M.2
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
- **Standby**: the datasheet's 4.6 mA at 3.3 V is about **1.6 mA from the 12 V
  battery**, assuming an 80 % efficient converter at that load. The < 5 mA target is
  plausible `[TO MEASURE on the real build]`. PSM draws less but the modem can no
  longer be reached by SMS.
- Confirm that the carrier **accepts this modem** on the chosen plan
  `[TO CONFIRM: carrier]`. Candidate: Fizz (Quebec), about CA$20/month for 2 GB with
  unlimited texts and Canada-wide coverage on 2026-12-29. Fizz requires phones to be
  VoLTE-certified on its network; whether a modem registers and receives SMS is
  `[TO MEASURE: bench test]`.
- The SIM7600NA-H-PCIE is listed with IC and PTCRB certification
  `[TO CONFIRM: ISED and PTCRB databases]`.
- **Without SMS**, a connection kept open to the server could carry the wake-up: the
  SIM7600 can receive TCP/UDP in sleep mode `[VERIFIED: SIMCom PCIE V1.03, 5.3.3]`.
  It needs server-side support and costs standby current `[TO MEASURE]`.
- Remote wake-up is **SMS-based** in OpenCARWINGS (the server texts the SIM,
  the TCU then phones home) `[VERIFIED: opencarwings@3927dad — see
  protocol-server.md]`. Consequence: the modem must receive SMS while the
  system sleeps (modem registered, ESP32 in deep sleep, wake on modem RI/URC
  pin), **and the SIM plan must include inbound SMS** `[TO CONFIRM: plan]`.
  Registered-idle modem consumption is therefore the critical figure
  `[TO MEASURE]`.

## Power budget

Constraint: the AZE0 12V battery is small (group 51R, ~12V / 43Ah)
`[TO CONFIRM: spec of the actual installed battery]`. Community consensus on
healthy parasitic drain: **< 50 mA total vehicle** `[TO CONFIRM: MyNissanLeaf
forum]`.

**Target for this TCU: < 5 mA average in standby.**

Tracks to get there `[TBD — to validate by measurement]`, mirroring how the
original TCU does it: it keeps the baseband asleep and uses a small
always-on controller (update 2026-12: the full state machine, wake budget and
factory defaults were read from the firmware — see
[stock-tcu-power-wake.md](stock-tcu-power-wake.md); with factory settings the
periodic wake-up is effectively **off**, 65535 min, and the modem-on time is
bounded by a persisted counter of at most 120 activations):

- ESP32-S3 deep sleep (a few tens of µA) + periodic wake-up.
- Modem in PSM/eDRX if remote wake-up allows it, otherwise full modem
  power-off and acceptance of command latency.
- Wake on vehicle activity: ACC line (M67 pin 3), CAN activity, and modem RI
  on inbound SMS.

Every figure in this section is `[TO MEASURE: bench ammeter / µCurrent]` once
a prototype exists.

## Antenna

Reuse of the original TEL antenna (M113, Hirose GT16C): `[TBD — original antenna designed
for 2G (850/1900 MHz?); LTE bands partially overlap. To characterize or
replace with a standalone LTE antenna]`.

## To verify

- [x] Canadian LTE bands identified `[VERIFIED: carrier band lists + SIMCom]`
- [ ] SIM7600G-H (B7) or SIM7600NA-H (B71) `[decision]`
- [ ] Bell/Telus/Rogers plan accepts the modem and inbound SMS `[TO CONFIRM]`
- [ ] M67 connector test fit in the harness and in the case `[TO MEASURE]`
- [ ] Real standby consumption of the chosen modem `[TO MEASURE]`
- [ ] 12V battery spec and acceptable drain `[TO CONFIRM]`
- [ ] Automotive-grade power supply design `[TBD]`
- [ ] Original antenna usability in LTE `[TO MEASURE]`

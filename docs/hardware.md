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
| MCU | ESP32-S3-WROOM-**1U**-**N16R8**, soldered, with a small Wi-Fi antenna on its socket. The WROOM-1-N16R8 (built-in antenna) fits the same pads | Two cores at 240 MHz, 16 MB of flash, 8 MB of PSRAM, native USB OTG (Phase 2), TWAI/CAN, deep sleep. **Turn on PSRAM ECC in the firmware**: the limit goes from 65 to 85 °C and 7.5 MB stay usable. The PSRAM takes IO35 to IO37, which the board leaves open, and adds about 0.14 mA in light sleep `[VERIFIED: Espressif datasheet v1.8]`. N8, N16 and N16R2 fit the same pads | Chosen |
| LTE modem | **Quectel EG916Q-GL Mini PCIe** (LTE Cat 1 bis, worldwide) | 51 × 30 mm card with UART on the edge connector, so the MCU's USB stays free for the navi. Low current even when it does not sleep | Chosen, see [modem.md](modem.md); not bought |
| SIM | Holder under the original SIM door | Swappable without opening the case | Proposal |
| CAN transceiver | TCAN3414 (SO-8) | Runs on 3.3 V, bus pins ±58 V, 10 µA in standby, wakes on CAN traffic (silent in standby until then), works with 5 V transceivers (TI). Replaces the cheaper SN65HVD230, limited to −4 to 16 V | Chosen 2026-12-31, see [Cost](../hardware/README.md#cost) |
| Navi USB connector | Hirose `GT17HN-16DP-2H(56)` or `(58)` (M68) | Wired to the ESP32-S3 native USB, as a USB device | Proposal; drawing matches the original `[TO MEASURE: fit in the harness]` |
| Cellular antennas | Roof antenna through M113 (Hirose `GT16C-1P-DS`) and a U.FL cable. The modem has a single LTE antenna | Same plug as the original `GT16C-1P-H`, which cannot be bought in small numbers | Proposal, reception to compare |
| 12 V output | Footprint for a protected high-side driver, **unpopulated** | Only for the "pin 11" activation wire, needed up to 2012 and most likely not on a 2015 car ([leaf-2015.md](leaf-2015.md)) | Optional |
| Power supply | 12 V to 3.3 V, 2 A for the modem | Must survive load dump, with a very low no-load current | `[TBD: automotive-rated buck, TVS]` |
| 5 V rail | None | Only a TJA1043T or TCAN1043A-Q1 would need one | Removed |

Nothing has been bought. **Order of work**: get the modem card and test-fit the connectors, then order
the PCB. The first assembled board is the test of network and standby current ([modem.md](modem.md)).
The TCU uses MQTT for the car and HTTPS for the navigation unit
([architecture.md](architecture.md)); the board
must not depend on that choice.

### One board, three functions, split assembly

CAN, navi USB and cellular are all designed into the **first** board. Unused parts can
stay unpopulated. The goal is the lowest cost with the least soldering risk:

| Who | What |
|---|---|
| Factory (JLCPCB Economic assembly, one side only) | Power supply, CAN transceiver, protections, mini PCIe socket, SIM holder, U.FL |
| By hand | M67, M68, M113, ESP32-S3 module, programming header J4, modem recovery header J8, expansion header J9 (optional) |
| Plugged in | LTE modem card and its antenna cable |

- **ESP32**: soldered as a WROOM module, not a socketed dev board. A dev board adds
  height, contacts exposed to vibration, and a regulator, USB bridge and LED that draw
  standby current.
- All factory parts go on the top side: two-sided assembly needs the dearer Standard tier.
- Test points and series jumpers on 3.3 V, modem supply, CAN and USB, so each
  block can be brought up separately.
- USB VBUS direction must be measured before the schematic is frozen, see
  [pinout.md](pinout.md). Never feed VBUS from this board by default.

### Modem electrical notes

From the Quectel hardware design V1.2, common to the EG915Q-NA and EG916Q-GL Mini PCIe.

- Supply 3.0 to 3.6 V, 2 A capability. It starts when 3.3 V appears: the MCU must be
  able to cut that rail.
- UART on edge pins 11 RXD, 13 TXD, 17 RI, 31 DTR, plus 1 WAKE#. Levels are
  **3.3 V** in Quectel's pin table, like the ESP32: no level shifter. Another table of the same document gives 1.8 V without naming
  the pins `[TO MEASURE: TXD, before the ESP32 drives anything]`, see [First power-up](#first-power-up).
- SIM signals on pins 8, 10, 12 and 14.
- **LTE sleep: 1.3 to 1.8 mA at 3.3 V**, USB disconnected, while still receiving SMS, TCP and UDP.
  Idle without sleep: 8.7 mA.
- Debug UART on pins 28 and 48 (**1.8 V**) and USB on 36 and 38 go to the recovery header J8 ([cellular-wake.md](cellular-wake.md#updates-and-recovery)).
- Normal operation -35 to +75 °C, extended -40 °C to +80 or +85 °C (Quectel's documents differ).

### First power-up

On the bench, not in the car. Stop at the first wrong value.

1. **No modem card**, no 12 V. With a multimeter, look for shorts between leads 1, 2, 3 and 4 of M67, each pair, and between 3.3 V (TP2) and
   ground (TP5). Capacitors charge: wait for the reading to settle.
2. **12 V with the current limited to 0.3 A**, plus on lead 1, minus on lead 2. Nothing should heat up.
3. **3.3 V at TP2**: 3.22 to 3.39 V (calculated).
4. Load the firmware through J4, its modem not turned on in the configuration, with [pin 1 left open](cellular-wake.md#updates-and-recovery). Then ACC, IGN, CAN and the battery voltage reading.
5. Remove the 12 V, fit the modem card and its antenna, raise the limit to about 1 A. **GPIO17, 48 and 12 stay floating**:
   load a firmware built with [*Only turn the modem on*](../firmware/README.md#cellular-modem). Check its supply at TP4, 3.0 to 3.6 V.
6. **Measure the modem's TXD at R34**, idle. At 3.3 V, the firmware may drive the three pins. At 1.8 V, stop: the board then needs
   level shifters.
7. Go on with the [modem tests](modem.md#tests-on-the-first-board).

Before the car:

- **Fuse in the harness**: consider a 2 to 3 A in-line blade fuse on the 12 V wire (M67 lead 1). The board's resettable fuse F1 holds 2 A but is only rated
  for a fault of **35 A at most** `[TO CONFIRM: Ruilon table for SMD1812P200TF/30, read in extracts only]`. A battery can give more, and the car's own fuse is
  20 A ([pinout.md](pinout.md)).
- **Conformal coating**: optional, against condensation. Only after all the tests. Mask the connectors, the modem socket, the SIM holder, the U.FL sockets, the
  headers and the test points.

### Placement

Board coordinates as in [tcu-board.md](tcu-board.md), about ±1 mm.

- Modem and socket: X 73 to 133, Y 5 to 36 mm, under the label. About 10 mm tall
  `[TO CONFIRM: socket height]` for 20.5 mm free.
- SIM holder: under the door, X 31 to 48, Y 21 to 50 mm, long side along Y, hinge at the top like
  the original.
- ESP32: the end of the module faces the right wall, between the brass inserts. The first version put it **under** the inserts, where a
  part of 3.3 mm has 1.1 mm: the scan of the case showed it. It has moved 7.4 mm to the left. The WROOM-1U ends about 9 mm before
  the inserts, the longer WROOM-1 about 2.5 mm.

### Rejected options

- **LilyGO ESP32 + modem board on headers**: about 28 mm tall by extrapolation from
  the older model (111 × 33 × 20 mm), too high for the case. Fine on the bench.
- **A7670G**: the first reference. Dropped because the swappable format matters more.
- **SIM7600G-H mini PCIe**: the second one. It uses twice the current when it does not sleep, and its sleep is doubtful ([modem.md](modem.md)).

### Modem choice: one card for every region

Chlorophyll is meant to be **international**: nothing in the protocol or firmware
logic is modem-specific, and the chosen card covers the main LTE bands
worldwide.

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

Fit for Canada and the USA `[VERIFIED: Quectel band lists]`:

- **EG916Q-GL** (chosen): B2/4/5/7/12/13/66 and the main bands of the other regions. **No B71** (600 MHz, useful in some rural areas).
- **EG25-GL** (same pins, spare choice): same LTE bands, plus 3G and 2G.
- **EG915Q-NA** (same pins, spare choice): B2/4/5/12/13/66 only.

Builders elsewhere: the same card should do. Check the bands of the local carrier.

### Open questions on the modem

- Confirm that the carrier **accepts this modem** on the chosen plan `[TO CONFIRM: carrier]`.
- **Plan**: IoT SIM cards billed by use should work. Simbase lists Bell, Rogers, Telus and
  Videotron at CA$0.02 per day plus CA$0.03 per MB (read 2026-12-30), about CA$1 to 2 per month here
  `[TO CONFIRM: sale to individuals]`.
- **GNSS**: optional on this card, with its own antenna socket. It would give a position without the navigation
  unit ([mqtt.md](mqtt.md), `location`) `[TO CONFIRM: seller, part number with GNSS]`.
- **SMS is not needed**: a connection kept open serves as the doorbell ([mqtt.md](mqtt.md)).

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
- **Modem RI and WAKE#**: a message arrived. Both pulse low for 120 ms.

The 12 V battery voltage goes to an ADC1 pin through a divider that draws little
current, so that commands and check-ins can be cut back when the battery is low. The
low-power coprocessor (ULP) can sample it in deep sleep: 18 µA in its periodic pattern
`[VERIFIED: Espressif datasheet]`. It is not required for a first version.

### Average current, whole board

Estimates at 12 V with every always-on part, about 50 % converter efficiency at this very light load
and an exchange every 10 min. All `[TO MEASURE]`.

| Parked | Whole board | Per month | 20 % of a 43 Ah battery in |
|---|---|---|---|
| Modem connected and asleep | about 2.5 mA | 1.8 Ah | about 140 days |
| **Modem connected, never sleeping** | about 5 mA | 3.6 Ah | about 70 days |

- This comes on top of what the car itself uses. The solar panel of some cars (SL) is a bonus, never counted.
- R55, which discharges the modem supply once it is cut, takes 0.7 mA at 3.3 V while the modem is on: about 0.2 mA at 12 V, to add to both lines.
- The ESP32 must sleep in both cases. Only the modem stays online.
- **Without network** (underground parking), a modem that keeps searching uses much more: the firmware must
  space out its attempts, for example every 30 min.
- **Low 12 V battery or long parking**: the firmware switches the modem off between check-ins (threshold `[TBD]`).

For reference, the original TCU keeps its baseband asleep and lets a small always-on
controller wake it: [stock-tcu-power-wake.md](original-tcu/stock-tcu-power-wake.md).

Every figure in this section is `[TO MEASURE: bench ammeter / µCurrent]` once
a prototype exists.

## Antenna

The modem card has one LTE antenna socket: the original roof antenna, through the car cable, M113, a short track
and a U.FL to U.FL cable. A GNSS antenna can go on the second socket.

The roof antenna was designed for 2G (850 and 1900 MHz in North America). Owners report that
it works with a 4G module ([OVMS forum](https://www.openvehicles.com/node/2435)), without
measurements. It may be weak at 600 to 700 MHz (B12, B13, B71) `[TO MEASURE: RSRP]`.
The connector itself is rated to 3 GHz, enough up to B7.

## Audio: possible, not implemented

Decided 2026-12-31: no audio circuit on this board. Remote climate, charging and battery state do not need it.

- **What the car offers**, on M68 `[VERIFIED: SM AV-527, AV-538]`: 41 `U-VOICE`, an input of the TCU; 49 `D-VOICE`, an output of the TCU;
  42, their ground. Most likely the microphone and the speakers, through the navigation unit `[TO CONFIRM]`. 46 is only called
  "Manufacturer Specific".
- **What our board has**: four test pads, TP8 (41), TP9 (42), TP10 (49) and TP11 (46), connected to nothing else.
- **Calls through the modem: not possible for now.** Quectel marks the sound interface of the EG916Q-GL card (PCM and I2C) as under
  development and not supported (hardware design V1.2). Those pins are left open on our socket.
- **Spoken messages from the ESP32**: possible in theory, with a small I2S audio module wired to the pads. GPIO39 to 42 are free, on the
  ESP32 module only, without pads.
- **Unknown**: signal levels, and how the navigation unit is told to play the sound `[TO MEASURE]`. Never connect these pads
  directly to the ESP32.

## To verify

- [x] Canadian LTE bands identified `[VERIFIED: carrier band lists]`
- [x] Modem: EG916Q-GL ([modem.md](modem.md))
- [ ] The chosen plan accepts the modem `[TO CONFIRM]`
- [ ] M67 connector test fit in the harness and in the case `[TO MEASURE]`
- [ ] Standby current with a connection open, wake-up by message: [modem.md](modem.md) `[TO MEASURE]`
- [ ] 12V battery spec and acceptable drain `[TO CONFIRM]`
- [ ] Automotive-grade power supply design `[TBD]`
- [ ] Original antenna against a new one, in LTE, band by band `[TO MEASURE]`

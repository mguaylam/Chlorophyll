# Connectors and pinout

Primary source: **2015 Leaf NAM service manual** (AM-0ZE0-U0-0002-15,
revision June 2014), sections AV and PG — owned copy, not redistributed here.
Facts below cite the manual page. `[VERIFIED: SM AV-xxx]` means read directly
from the manual; a multimeter check before first wiring is still recommended
(harness variations, model-year drift).

Vehicle: Nissan Leaf AZE0, MY2015 (NAM). Original TCU: type GNOV1N,
SW 06.42R, HW 95048, Continental `[VERIFIED: owner's unit label]`.

## Measured on the original board (2026-12-31)

Owner's 2015 TCU, unplugged, multimeter from the connector pins to the parts. This board
worked in the car, so where a pin goes on it also tells what the car puts there. All values:
[tcu-board.md](tcu-board.md#measured-at-the-connectors).

| Pin | Signal | State |
|---|---|---|
| M67-1 | B+ | **Proven**: goes to the 12 V input protection |
| M67-2 | GND | **Proven** |
| M67-9 / M67-10 | EV-CAN H / L | **Proven**, and not swapped: CANH and CANL of the TJA1041AT |
| M67-3 / M67-4 | ACC / IGN | Both are inputs of the TCU. Which is which: service manual only |
| M68-55, shell | USB ground | **Proven** |
| M68-48 / M68-56 | USB D− / D+ | **Proven** to be the USB pair. Which is which: service manual only |
| M68-47 | USB VBUS | Not shorted to ground. Role: service manual only |
| M113 | Antenna | **Proven**: ring to ground, centre separate |

The three roles that rest on the manual cannot spoil a PCB: the ACC and IGN circuits are identical, the
ESP32-S3 can exchange D+ and D− in software (`exchg_pins` in ESP-IDF), and VBUS is only sensed.
The voltages are still to be checked in the car before the new board is plugged in.

## M67 — TCU main connector (white, 40-pin)

`[VERIFIED: SM AV-538 (signal table), AV-590 (voltage checks), PG-53
(connector list "M67 W/40: TCU")]`

| Terminal | Wire | Signal | Notes |
|---|---|---|---|
| 1 | W | B+ | Battery voltage at all times, 9–16 V |
| 2 | B | GND | Continuity to body ground |
| 3 | L | ACC | 12 V with power switch in ACC |
| 4 | W | IGN | 12 V with power switch ON |
| 9 | L | **EV CAN H** | Direct EV-CAN access at the TCU |
| 10 | G | **EV CAN L** | |
| 11 | — | listed "–" in SM, but see activation-request note below | `[VERIFIED: SM AV-538 — "–"]` / `[TO CONFIRM: OVMS]` |
| 5 to 8, 12 to 40 | — | no wire | `[VERIFIED: SM AV-538 — each one listed as "–"]` |

**EV System Activation Request (candidate — TX path for remote climate)**:
on the **2011–2012 Leaf (ZE0)**, OVMS generates the *"EV System Activation
Request Signal"* by feeding **+12 V to TCU connector pin 11** (corrected 2026-12:
this page used to say 2013–2016) — concretely, it wires its **DA26 pin 18
("Ext 12V") to the TCU pin 11** with a
single conductor `[TO CONFIRM: OVMS Leaf docs — openvehicles, vehicle_nissanleaf]`.
This is the discrete line the factory TCU asserts to wake the EV system while the
car is off on those early cars; a 2015 car most likely does not need it
(see [evcan-telemetry.md](evcan-telemetry.md), Phase 1 TX).

> **Conflict to resolve — do not treat this as a verified mapping.** The NAM SM
> signal table lists **M67 terminal 11 as "–" (not connected)**
> `[VERIFIED: SM AV-538]`, which contradicts OVMS's "pin 11". Possible reasons:
> OVMS's "pin 11" is on a different connector or uses a different numbering
> (OVMS primarily documents EU/JDM cars); the NAM harness differs; or the signal
> exists but is unnamed on the SM pages read so far. `[TO MEASURE: with the
> factory TCU installed, probe the M67 "–" pins (esp. 11) for +12 V during an
> EV-system activation, and cross-check the SM wiring diagram for an "EV system
> activation / main-relay request" line]`.

> **Probably not needed on a 2015 car (update 2026-12).** The OVMS code uses this
> line only up to model year 2012, its 2013–2016 instructions just say to unplug the
> TCU, a community CAN sheet says 2013+ cars wake on a
> CAN message alone, and a 2015 car started its climate with no such wire (car
> plugged in) `[TO CONFIRM: see evcan-telemetry.md, command frames]`.

> **Second conflict, settled 2026-12-31: CAN is on 9 and 10.** The
> [Nissan Leaf car-hacking wiki](https://nissanleaf.carhackingwiki.com/index.php/Telematics_Control_Unit_(TCU))
> lists 6/7 and 26/27 instead. Its table is labelled "used by the 4G TCU variant", so it most likely describes
> another unit. On this 2015 board, 9 and 10 go straight to the CAN transceiver, and 7 is grounded
> `[VERIFIED: measured]`.

The original board carries a VN800PS high-side driver, which supports this
hypothesis without proving where its output goes: see [tcu-board.md](tcu-board.md).

Fuses `[VERIFIED: SM AV-590 (assignment), AV-529 (ratings in wiring
diagram)]`:

| Supply | Fuse # | Rating |
|---|---|---|
| BAT (term. 1) | 34 | 20 A |
| ACC or ON (term. 3) | 19 | 10 A |
| ON (term. 4) | 3 | 10 A |

**Design consequence**: power, ignition sensing and EV-CAN are all available
on this single connector — a replacement TCU can use M67 alone for Phase 1.

## M68 — TCU USB/voice connector to the AV unit (gray, 17-pin)

`[VERIFIED: SM AV-538 (TCU side), AV-540 (AV unit side), AV-587 (continuity
mapping)]`

USB link (TCU M68 ↔ AV unit M97 without Bose / M104 with Bose):

| TCU term. | Wire | Signal | AV term. | AV signal |
|---|---|---|---|---|
| 47 | BR | VBUS | 62 | USB VBUS |
| 48 | L | D− | 61 | USB D− |
| 55 | SHIELD | GND | 70 | USB GND |
| 56 | R | D+ | 69 | USB D+ |

Separate analog voice channel on the same connector
`[VERIFIED: SM AV-538/AV-540]`: TCU 41 (U VOICE) ↔ AV 68 (U-VOICE),
TCU 49 (D VOICE) ↔ AV 76 (D-VOICE), TCU 42 (VOICE GND) ↔ AV 67 (GND),
TCU 46 ↔ AV 63 ("MANUFACTURE SPECIFIC"), TCU 57 = connector chassis ground.
Terminals 43 to 45 and 50 to 54 have no wire `[VERIFIED: SM AV-538]`. On our board, 41, 42, 46 and 49 go to test
pads only (TP8 to TP11), and 57 to ground.

Who supplies VBUS (i.e. which side is USB host): `[TO MEASURE: voltage on
TCU 47 with TCU unplugged — if the AV unit drives 5 V, the AV unit is host]`.
The manual lists terminal 47 as a TCU **input** at 5 V with the power switch ON,
which points to the AV unit `[VERIFIED: SM AV-527]` (update 2026-12).

Related DTC: U1A05 "USB COMM" = USB communication failure between TCU and AV
control unit `[VERIFIED: SM AV-587]`.

## M113 — TEL antenna feeder

`[VERIFIED: SM AV-588/AV-589]`

- Terminals **58/59**, coaxial feeder to the roof TEL antenna.
- Antenna-detection bias: terminal 58 reads **2.8 V** to ground with the
  feeder disconnected and power ON; a short raises DTC **U1A07**, an open
  feeder raises **U1A08** (TEL ANTENNA NO CONN). A replacement TCU that
  reuses this feeder should reproduce a plausible load, or those DTCs are
  the TCU's own business and disappear with it `[TBD: whether anything else
  monitors the antenna]`.
- Connector: Hirose `GT16C-1P-H` `[VERIFIED: photo, see tcu-board.md]` (update 2026-12).
- Antenna usable for LTE bands: `[TO MEASURE — see hardware.md]`.

## Related TCU DTCs (for reference)

`[VERIFIED: SM AV-585..589]`: U1A03 SIM card unreadable, U1A04 VIN not
written (VIN is written via CONSULT after TCU replacement — relevant when
swapping units), U1A05 USB comm, U1A07 TEL antenna short, U1A08 TEL antenna
not connected.

## Still to verify

- [x] M67 1, 2, 9 and 10 on the original board (2026-12-31)
- [ ] Voltages in the car before the first connection: M67-1 always, M67-3 in ACC, M67-4 in ON `[TO MEASURE]`
- [ ] VBUS direction on M68 (USB host side) `[TO MEASURE]`
- [x] M113 connector type: Hirose `GT16C-1P-H` `[VERIFIED: photo]`
- [ ] EV-CAN bitrate and frame IDs visible at M67 9/10 `[TO MEASURE: CAN
      sniffer on the TCU connector]`
- [x] M67 CAN pair: 9/10, measured down to the transceiver (2026-12-31)
- [ ] Which M67 pin (OVMS says 11) carries the "EV System Activation Request"
  +12 V discrete, vs the SM "–" listing `[TO CONFIRM / TO MEASURE]`

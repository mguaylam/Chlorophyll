# Original TCU board: photo teardown

Findings from photos of the owner's unit (label `ADN1B5048BA00`, "DCM EV BCR
CAN"; silkscreen `333751-02`, © Continental 2010). Photos are **not committed**:
they show part of the SIM number.

`[VERIFIED: photo]` means the marking is legible on the board. The *function* of
a part is only verified where stated. The only nets checked so far are listed under
[Measured at the connectors](#measured-at-the-connectors).

## Identified parts

| Marking | Part | Meaning for the replacement | Status |
|---|---|---|---|
| `MC9S12XEQ512VAL` | Freescale S12X MCU | Confirms the S12 companion seen in the firmware | `[VERIFIED: photo]` |
| `TJA1041AT` | NXP CAN transceiver with sleep, WAKE and INH | Only CAN transceiver identified; the type can wake on bus activity | `[VERIFIED: photo]` |
| `VN800PS` | ST single-channel **high-side driver**, 36 V / 0.7 A | The board can source a switched 12 V output (see below) | `[VERIFIED: photo]`, net `[TO MEASURE]` |
| `75201Q1` | TI TPS75201-Q1, adjustable LDO | Secondary supply rail | part `[TO CONFIRM: datasheet]` |
| `BEZ` (Vishay, SMC) | Probably SMCJ24CA: bidirectional TVS, 24 V standoff, 38.9 V clamp | Input stage must tolerate more than the clamp voltage | `[TO CONFIRM: code matched in Littelfuse table, not Vishay's]` |
| `B310` (ON, SMC) | Probably a 3 A / 100 V Schottky | Reverse protection or buck diode | `[TO CONFIRM]` |
| `100` inductor, `330 V` electrolytic | Probably 10 µH and 330 µF / 35 V | Switching supply | `[TO CONFIRM]` |

The shielded sections were not opened.

## The high-side driver and "pin 11"

A populated high-side driver supports the OVMS claim that the TCU sources +12 V
to request EV system activation (see [pinout.md](pinout.md)). It also fits the
firmware's `HSD1_S12_STATUS`. It does **not** prove that the output reaches M67
terminal 11. `[TO MEASURE: continuity from M67-11 to each VN800PS leg]`

Close-up photos give a precise probe point. With the `VN800PS` text reading
bottom to top, the second leg from the top on the left side runs to a nearby via.
By package orientation this is pin 6, which is OUTPUT, like pin 7
`[VERIFIED: ST datasheet, configuration diagram; update 2026-12]`.
On the opposite side, the leg expected to be INPUT is driven by a small logic gate marked `VLU`, which fits that reading.
The trace then leaves the visible layer, so photos cannot show where it ends.

**Update 2026-12**: that wire is most likely not needed on a 2015 car
([leaf-2015.md](leaf-2015.md)), so this check is now optional.

## What photos can and cannot establish

- **Can**: part markings, block-level functions, surface traces, footprints.
- **Cannot**: routing on inner layers or under parts, values of unmarked passives
  (including any CAN termination), contents of the shields, S12 firmware.
- Large areas are **unpopulated**, including two BGA footprints. The PCB looks
  shared between variants, so empty circuits need not be reproduced.

## Mechanical

Outline: **149.9 × 84.7 mm** `[VERIFIED: caliper in photo]`, chamfered corners.

The positions below come from one perspective-corrected photo, scaled to that
outline. Expect about ±1 mm. **Good for placement studies, not for fabrication.**
Origin: top-left corner, component side with the connectors at the bottom.

| Feature | X (mm) | Y (mm) |
|---|---|---|
| Corner holes | 5.0 / 145.0 | 6 (top) / 67 (bottom) |
| Centre holes | 59.8 / 99.8 | 61.3 |
| Small hole, bottom edge | 40.2 | 81.7 |
| Small hole, right edge | 146.5 | 12.3 |
| M67 solder leads, first to last | 57.7 to 100.6 | about 67 |

### Caliper readings

Read by the owner on the bare board, 2026-12-29. **They replace the photo values above
where both exist.** Hole centres are computed from edge-to-edge readings.

| Item | Value |
|---|---|
| Board thickness | **1.0 mm** |
| Corner and centre holes, diameter | 4.3 mm |
| Small hole, bottom edge, diameter | 3.8 mm |
| M68 shell: width / depth / height above the board | 22.6 / 12.2 / 13.3 mm |
| M68 lead row | 15.4 mm; suggests a 1.0 mm pitch if read over the outer edges of the leads `[TO CONFIRM: drawing]` |
| Left board edge to the right side of M68, clips included | 26.9 mm |
| Left board edge to the right side of M67, clips included | 105.3 mm |
| Right board edge to the left side of M113, clips included | 17.6 mm |
| Overhang past the bottom edge: M68 / M67 / M113 | 2.1 / 2.2 / 2.9 mm |

Hole centres, from a least-squares fit of the edge-to-edge caliper readings. All readings
agree within 0.02 mm, but the fit still leans on the photo where no reading exists:

| Hole | X (mm) | Y (mm) | Diameter (mm) |
|---|---|---|---|
| **Locating, right edge** | 146.6 | 12.3 | 3.6 |
| **Locating, bottom edge** | 40.0 | 81.4 | 3.8 |
| Top left | 4.5 | 5.8 | 4.3 |
| Top right | 145.0 | 6.1 (photo) | 4.3 |
| Bottom left | 5.0 | 67.2 | 4.3 |
| Bottom right | 145.0 | 66.3 (photo) | 4.3 |
| Centre left | 59.4 | 61.4 | 4.3 |
| Centre right | 99.9 | 61.2 (photo) | 4.3 |

Estimated uncertainty: 0.15 to 0.4 mm, about 0.7 mm for values marked (photo).
`[TO MEASURE: 1:1 print on the two pins of the case]` before ordering.

Connectors, on the bottom edge from left to right: M68, M67, M113.

- **M67**: 40 leads formed into a single surface-mount row, pitch about
  **1.10 mm**, plus through-hole retention tabs at each end.
- **M68**: **16** surface-mount leads `[VERIFIED: photo]`, pitch 1.0 mm
  `[VERIFIED: Hirose drawing]`, metal shell. The 17th terminal of the service manual (57,
  "connector chassis ground") is probably the shell.
- **M113**: three visible leads, pitch about 2 mm `[TO MEASURE]`.

## Case

Upper cover, caliper readings from photos. The label shows the IMEI and serial
number, so these photos are not committed either.

| Dimension | Value | Status |
|---|---|---|
| Case length, outside | 155.0 mm | `[VERIFIED: caliper]` |
| Case width at the rim, inside | 88.7 mm | `[VERIFIED: caliper]` |
| Rim to ceiling, label side | 21.1 mm | `[VERIFIED: caliper]` |
| Free height above the board, label side | 20.5 mm | `[VERIFIED: caliper]` |
| Free height above the board, SIM side (low ceiling) | 14 mm | `[VERIFIED: caliper]` |
| Free height, brass insert in the middle (X 52 to 63, Y 37 to 47) | 10.5 mm | `[VERIFIED: caliper]` |
| Free height, flat parts of the SIM door frame (X 27 to 64, Y 0 to 25, and X 27 to 55, Y 55 to 70) | about 3.1 mm | 3D scan |
| Free height, **two rails of the SIM door** (X 27.2 to 30.1 and 49.8 to 52.7, Y 14.5 to 52) | **0.4 mm** | `[VERIFIED: caliper]`, place: 3D scan |
| Free height, **brass inserts of the right wall** (X 144.5 to the wall, Y 16.5 to 25 and 49.5 to 61.5) | **1.1 mm** | `[VERIFIED: caliper]`, place: 3D scan |
| Reach of those inserts from the inside of the wall | 5.9 mm | `[VERIFIED: caliper]` |
| Free height under the board | 3.1 mm | `[VERIFIED: caliper]`, two points |
| Outside, width × height | about 90 × 30 mm | 3D scan of the closed case, ± 1 mm |
| M113 opening, width | 11.2 mm | `[VERIFIED: caliper]` |
| SIM opening, width inside / outside | 19.7 / 20.7 mm | `[VERIFIED: caliper]` |
| M67 opening, width | 50.1 mm | `[VERIFIED: caliper]` |
| M68 opening, height | 14.0 mm | `[VERIFIED: caliper]` |
| Gap between the original M67 and the top of its opening | 1.2 mm | `[VERIFIED: caliper]` |

- **Label side** (board X from about 70 mm): deep, room for a socketed module.
- **SIM side** (board X about 22 to 69 mm): the ceiling is lower, and the SIM
  door frame comes down close to the board. Only the SIM and very low parts fit.
- **Board support**: posts at all the holes, in both halves, clamp the board. Two separate
  pins, 3.0 mm in diameter, locate it through the **small holes** (bottom edge and right
  edge) `[VERIFIED: owner, photo]`. The bottom one is 3.8 mm wide, so the position may be
  off by about 0.4 mm at most. Keep parts
  and exposed copper away from the holes on both sides.
- **End walls**: brass inserts protrude inwards. Keep tall parts and antennas away.

A simple 3D model of both halves, made from these numbers, is in [hardware/case](../hardware/README.md#case-model).
Heights are taken from the top of the posts, where the board rests. The scan (iPhone, KIRI Engine) agrees with the caliper
within about 0.6 mm on the cover. The scan files are not committed.

## Connectors

All three are Hirose. Part numbers read from the housings `[VERIFIED: photo]`:

| Connector | Marking | Available equivalent |
|---|---|---|
| M67 | `GT25-40DP-2.2H` | `GT25H2-40DP-2.2H(10)`: 80 at JLCPCB on 2026-12-29 |
| M68 | `GT17HN-16DP` | `GT17HN-16DP-2H`: (56) 200 at JLCPCB, (58) 40 at DigiKey on 2026-12-29. **Not (55)**: it has a screw tab on top, the original has none |
| M113 | `GT16C-1P-H` | `GT16C-1P-DS`: pre-order at JLCPCB, 3 minimum, on 2026-12-29. Same car plug (`GT16C-1S-HU`), light gray. Not (A) or (B), which are keyed differently. The current version of the original, `GT16C-1P-H(55)`, has no stock and a minimum of 200 |

### Buying them

Stock and prices read on 2026-12-30, one piece, before shipping and taxes:

| Connector | Where | Price | Stock |
|---|---|---|---|
| M67 `GT25H2-40DP-2.2H(10)` | [LCSC](https://www.lcsc.com/product-detail/C19188038.html) | US$2.62 | 80 |
| M68 `GT17HN-16DP-2H(56)` | [LCSC](https://www.lcsc.com/product-detail/C17380083.html) | US$4.62 | 200 |
| M68 `GT17HN-16DP-2H(58)` | DigiKey | CA$6.26 | 40 |
| M113 `GT16C-1P-DS` | DigiKey | CA$5.99 | **0**, 50 expected on 2027-03-24 |

- M67 at DigiKey is out of stock too (200 expected on 2027-04-21).
- M113 is not needed for the first tests: a small LTE antenna can plug straight into the modem card. It can be soldered later.
- JLCPCB lists M113 for pre-order only, 3 minimum. LCSC and Mouser have none.

### M68 replacement: `GT17HN-16DP-2H(56)` or `(58)`

Source: Hirose drawings of
[(56)](https://www.hirose.com/en/product/p/CL0767-0153-7-56) and
[(58)](https://www.hirose.com/en/product/p/CL0767-0153-7-58), same connector on page 1 of both.

- **Size**: 22.6 mm wide and 13.3 mm high, equal to the caliper values on the original. Same
  front face, light gray `[VERIFIED: drawing against photo]`.
- **Lead order**, component side up, connector edge at the bottom, left to right:
  8, 16, 7, 15, ... 2, 10, 1, 9 (Hirose numbers). **Nissan terminal = Hirose + 40**.
- **PCB**: 1.6 mm recommended by Hirose; we use 1.0 mm like the original.
- **Overhang**: about 3.0 mm with Hirose's board edge, 2.1 mm on the original. Place it by
  the original value.
- Fit in the car harness is `[TO MEASURE: test fit]`.

### M67 replacement: `GT25H2-40DP-2.2H(10)`

| | Original (caliper) | GT25H2 (Hirose drawing) |
|---|---|---|
| Housing width | 48.3 mm | **50.1 ± 0.7 mm** |
| Overall width, with mounting ears | not measured | 54.5 ± 0.7 mm |
| Housing height | 12.5 mm | 13.0 ± 0.5 mm |
| Lead row, first to last | 42.9 mm (photo) | 42.9 mm, 40 leads at 1.1 mm |
| Temperature | unknown | -40 to +105 °C |

- **Width**: same as the case opening, so no clearance. Expect to file roughly
  0.5 to 0.8 mm off each side, after measuring the part received.
- **Height**: about 0.7 mm clearance, 0.2 mm in the worst case.
- **Mating**: same keying ribs as the original `[VERIFIED: visual comparison]`.
  Fit in the car harness is `[TO MEASURE: test fit]`. **Order no PCB before it.**
- **Assembly**: surface-mount leads plus through-hole retention tabs, reflow at
  250 °C peak, 1.6 mm PCB recommended.
- **PCB thickness: 1.0 mm**, like the original, although Hirose recommends 1.6 mm. Both
  case halves clamp the board at its holes, so a 1.6 mm board would hold them 0.6 mm
  apart. Retention tabs are 1.4 mm long, enough for 1.0 mm.

Lead order from the drawing, component side up, connector edge at the bottom,
left to right: 20, 40, 19, 39, ... 2, 22, 1, 21. These are **Hirose** numbers.

**Nissan numbers the terminals differently** (corrected 2026-12: this page used to
assume the same numbering, and counted the leads from the wrong end). The manual
shows even terminals 2 to 40 on the lock side and odd terminals 1 to 39 below, left
to right, seen from the wire side `[VERIFIED: SM AV-527, AV-538]`. That is also the
view into the TCU connector. Counting leads **from the left**, Nissan terminal 2*k*
is lead 2*k* - 1, and terminal 2*k* - 1 is lead 2*k*:

| Nissan terminal | Signal | Lead from the left | Hirose pin |
|---|---|---|---|
| 1 | B+ | 2 | 40 |
| 2 | GND | 1 | 20 |
| 3 | ACC | 4 | 39 |
| 4 | IGN | 3 | 19 |
| 9 | EV-CAN H | 10 | 36 |
| 10 | EV-CAN L | 9 | 16 |
| 11 | Activation request on 2011-2012 cars, most likely unused on 2015 | 12 | 35 |

Photos support this: a pair of three-pin protection parts sits right above leads 9
and 10 from the left, and the TJA1041AT is at that end of M67. The original is
assumed to have the same lead order as the GT25H2: true for leads 9 and 10 (photo and
measurement). The new part itself is to be checked when it arrives
`[TO MEASURE: terminals 1, 2, 9 and 10 to leads 2, 1, 10 and 9]`.

### Fallbacks

- Surplus `GT25-40DP-2.2H(55)`: probably the closest to the original, but no longer
  in the Dec. 2026 catalogue. 12 pieces listed at an unauthorized reseller (UnikeyIC)
  on 2026-12-29, none at authorized distributors `[TO CONFIRM: drawing]`.
- TE `1318384-2`: same keying, 49.4 mm wide, but 15.5 mm tall because of 2 mm feet.
  It would need slots in the PCB, and is rated only down to -30 °C.
- M67 desoldered from the original board.

Pinouts published for second-generation Leafs also call this connector M67 but
assign the pins differently. Use only [pinout.md](pinout.md).

## Design implications (proposals)

- **CAN**: prefer a transceiver with sleep, bus wake and INH, like the original.
  The draft board uses a cheaper TCAN3414 without INH, see [hardware.md](hardware.md).
- **CAN termination**: not fitted by default, like the original. Keep a 120 Ω footprint
  behind an open jumper for bench work.
- **Switched 12 V output**: footprint only, unpopulated on a 2015 car.
- **Input**: TVS, reverse protection and a regulator rated above the TVS clamp.

## Measured at the connectors

Owner's unit, unplugged, multimeter on the connector pins, 2026-12-29. The board is
coated, so probes make no contact on the solder leads.

| Between | Result | Meaning |
|---|---|---|
| M67-9 and M67-10 | 14.24 kΩ (20 kΩ range) | **No 120 Ω termination** on this pair. Does not prove by itself that it is the CAN pair |
| M67-2 and M68-55 | Continuity | Common ground: terminal 2 is where the manual puts it |
| M67-40 and M68-55 | No continuity | The opposite corner is not ground |
| M67-1 and M67-2 | No continuity | B+ is not shorted to ground |
| M67-9 and M67-2 | Open (20 kΩ range) | See below |
| M67-10 and M67-2 | Open (20 kΩ range) | See below |
| M67-7 and M67-8 | About 0.4 Ω | Joined on the board |
| M67-7 and M67-2 | Continuity | Terminals 7 and 8 are grounded on the board; the manual lists both as unused in the car |

Second session, 2026-12-31, connector pins to the parts. The probes alone read 0.36 Ω. G and D are the left and
right sides of a part, seen with the connectors towards you:

| Between | Result | Meaning |
|---|---|---|
| M67-9 and TJA1041AT pin 13 (CANH) | 0.45 Ω | CAN H |
| M67-10 and TJA1041AT pin 12 (CANL) | 0.46 Ω | CAN L |
| M67-9 and TJA1041AT pin 12 | 14.248 kΩ | Lines not swapped; same value as 9 to 10 (14.246 kΩ) |
| M67-7 to M67-2, and to TJA1041AT pin 2 (GND) | 0.38 and 0.36 Ω | Ground |
| M67-7 and `BEZ 41A`, side G | 0.47 Ω | Ground side of the 12 V protection |
| M67-7 and `BEZ 41A`, side D | Open | The other side is not ground |
| M67-1 and `BEZ 41A`, side D | 0.47 Ω | **B+** |
| M67-3 and M67-7 | 142.1 kΩ | Used as an input |
| M67-4 and M67-7 | 42.95 kΩ | Used as an input, with another circuit than M67-3 |
| M67-5 and M67-7 | Open | Unused, as in the manual |
| M68-55 and M67-7 | 0.47 Ω | Ground |
| M68-48 and `20A`, leg G | 0.47 Ω | USB line |
| M68-56 and `20A`, leg D | 0.45 Ω | USB line |
| M68-48 and M68-56 | 14.6 kΩ | Two separate lines |
| M68-47 and M68-55 | 8.907 kΩ | VBUS not shorted |
| M68 shell and M67-7 | 0 Ω | Shell grounded, as on our board |
| M113 ring and M67-7 | 0 Ω | Ground |
| M113 centre and ring | 18.035 kΩ | Not shorted; fits an antenna detection circuit |

A first try on M67-2 and M67-10 read open: poor contact on the upper row, good on the second try.

Terminals 9 and 10 are linked to each other but not to ground, and behave alike. That
fits a differential pair on an unpowered transceiver, without proving it.

**Protection parts (photo, 2026-12-29)**: the two SOT-23 parts above leads 9 and 10 are
marked `27H`, the code of the onsemi NUP1105L, a **single-line** CAN/LIN protector
`[VERIFIED: photo, onsemi datasheet]`. One per line fits a CAN pair on these terminals. With
the service manual and a 2015 owner, terminals 9/10 are treated as EV-CAN.

**M68 leads 1 and 2 from the left (photo, 2026-12-29)**: routed side by side to one shared
SOT-23 part marked `20A` (not identified) `[VERIFIED: photo]`. The manual's numbering puts
48 (D-) and 56 (D+) at that end, so this fits the USB pair. By the
Hirose lead order, lead 1 is 48 (D-) and lead 2 is 56 (D+).

**Every lead of M67 and M68 (photos, 2026-12-31)**: leads counted from the left, traces visible on the
component side `[VERIFIED: photo]`. A trace can also leave under the connector, where it cannot be seen: this is the case of
M67-1 to 4, which are used. **No visible trace therefore does not prove that a terminal is unused.**

| Connector | Terminals with a visible trace | Goes to |
|---|---|---|
| M67 | 9, 10 | `27H`, one each: EV-CAN |
| M67 | 15, 18, 32, 34 | Three-pin part marked `BD3`, one each (not identified) |
| M67 | 11, 12, 13, 21, 22, 23, 24, 28 | Small two-pin part, most likely a filter |
| M68 | 48, 56 | `20A`: USB |
| M68 | 43, 44, 51 | `BD3`, one each |

The board uses more terminals than the manual lists for this car, so it was most likely made for several cars or options. The voice
terminals of M68 (41, 42, 49) show no trace here. The manual lists every terminal of both plugs, with the wire color
`[VERIFIED: SM AV-538]`: **none of the extra ones has a wire**. To be confirmed on the car
`[TO MEASURE: photo of both plugs, wire side]`.

## To measure (board unplugged)

- [x] CAN termination at M67-9 / M67-10: none
- [x] M67-9 and M67-10 to ground: both open
- [x] M67-7 to M67-2: terminals 7 and 8 are grounded
- [x] Case: locating pins, 3.0 mm, in the two small holes
- [x] Caliper position of the two small holes, and diameter of the right one
- [ ] 1:1 paper template on the two locating pins
- [x] Continuity from TJA1041AT pins 13 and 12 to M67-9 / M67-10 (leads 10 and 9 from the left)
- [x] M67-1 to the 12 V input, M68 USB lines, M113
- [ ] Optional: continuity from M67-11 to the expected VN800PS output leg, then to the other
  legs if it does not match
- [ ] GT25H2 sample: real width and height, fit in the harness, fit in the case
- [x] Board thickness and hole diameters
- [x] Clearance under the case lid: caliper and 3D scan, 2026-12-31
- [x] Moulded part numbers on M67, M68 and M113

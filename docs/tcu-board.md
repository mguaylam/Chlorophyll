# Original TCU board: photo teardown

Findings from photos of the owner's unit (label `ADN1B5048BA00`, "DCM EV BCR
CAN"; silkscreen `333751-02`, © Continental 2010). Photos are **not committed**:
they show part of the SIM number.

`[VERIFIED: photo]` means the marking is legible on the board. The *function* of
a part is only verified where stated: **no net has been traced yet**.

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
By package orientation this is pin 6, expected to be OUTPUT
`[TO CONFIRM: datasheet pin table]`. On the opposite side, the leg expected to be
INPUT is driven by a small logic gate marked `VLU`, which fits that reading.
The trace then leaves the visible layer, so photos cannot show where it ends.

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

Connectors, on the bottom edge from left to right: M68, M67, M113.

- **M67**: 40 leads formed into a single surface-mount row, pitch about
  **1.10 mm** `[TO MEASURE]`, plus through-hole retention tabs at each end.
- **M68**: **16** surface-mount leads `[VERIFIED: photo]`, pitch about 1 mm
  `[TO MEASURE]`, metal shell. The 17th terminal of the service manual (57,
  "connector chassis ground") is probably the shell.
- **M113**: three visible leads, pitch about 2 mm `[TO MEASURE]`.

## Replacement connectors

**M67: strong candidate, TE `1318384-2`.** New right-angle, 40-position (2 × 20),
0.64 mm header, 2.2 mm pitch, 3.0 mm row spacing, natural colour. The mating face
in the TE MULTILOCK .025 catalogue (p. 5-55) matches a front photo of M67: same
five upper ribs with the same widths and gaps, same two rows of 20, same comb of
slots on the lower edge `[VERIFIED: visual comparison]`. The formed leads at about
1.10 mm also fit two interleaved rows at 2.2 mm. Actual mating with the harness is
`[TO MEASURE: test fit]`.

Differences from the original to design around:

- **Through-hole**, not surface-mount: different footprint, stronger joint.
- The housing is 15.5 mm tall overall, and its opening may sit higher above the
  board than the original's: check against the case cut-out `[TO MEASURE]`.
- Rated -30 to 150 °C `[VERIFIED: TE datasheet]`: marginal for a Canadian winter.

The harness side is probably of the Nissan `TH40FW-NH` type (Sumitomo 6098-5291,
natural colour) `[TO CONFIRM]`. TE `1376113` is the vertical version: do not order.

Pinouts published for second-generation Leafs also call this connector M67 but
assign the pins differently. Use only [pinout.md](pinout.md).

**M68**: 2 × 8 pins with shield springs on one side `[VERIFIED: photo]`; part
unknown. Only needed for Phase 2.

**M113**: single coaxial contact in a rectangular shroud `[VERIFIED: photo]`,
consistent with the Hirose GT16 family `[TO CONFIRM]`. Not needed if a separate
LTE antenna is used.

## Design implications (proposals)

- **CAN**: prefer a transceiver with sleep, bus wake and INH, like the original.
  Candidate: TCAN1043A-Q1 `[TO CONFIRM: package, availability]`, in place of the
  SN65HVD230 in [hardware.md](hardware.md).
- **Switched 12 V output**: reserve a protected high-side driver, off by default.
- **Input**: TVS, reverse protection and a regulator rated above the TVS clamp.

## To measure (board unplugged)

- [ ] Resistance between CANH and CANL (TJA1041AT pins 13 and 12): bus terminated
  here or not
- [ ] Continuity from those two legs to M67-9 / M67-10
- [ ] Continuity from M67-11 to the expected VN800PS output leg, then to the other
  legs if it does not match
- [ ] M67 lead pitch, lead width, retention-tab positions and drill size
- [ ] Board thickness, hole diameters, clearance under the case lid
- [ ] Moulded part numbers on M67, M68 and M113

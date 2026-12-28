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
- **M68**: one surface-mount row, pitch about 1 mm `[TO MEASURE]`, metal shell.
- **M113**: three visible leads, pitch about 2 mm `[TO MEASURE]`.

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
- [ ] Continuity from M67-11 to each VN800PS leg
- [ ] M67 lead pitch, lead width, retention-tab positions and drill size
- [ ] Board thickness, hole diameters, clearance under the case lid
- [ ] Moulded part numbers on M67, M68 and M113

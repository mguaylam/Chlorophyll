# TCU board, rev A (draft)

KiCad 10 project: `chlorophyll-tcu/chlorophyll-tcu.kicad_pro`. PDF of the schematic:
[chlorophyll-tcu.pdf](chlorophyll-tcu/chlorophyll-tcu.pdf). Parts: [bom.csv](chlorophyll-tcu/bom.csv).

> **Draft: not reviewed by anyone else, not simulated, nothing built.** Schematic only,
> no PCB layout yet.

| Sheet | Content |
|---|---|
| `power` | Fuse, TVS, reverse protection, 3.3 V / 3.5 A buck, always-on 5 V for CAN, modem switch |
| `mcu` | ESP32-S3-WROOM-1-N8, programming header, status LED |
| `vehicle` | M67, M68, CAN transceiver, ACC/IGN inputs, navi USB |
| `modem` | mini PCIe socket, 1.8 V level shifters, nano SIM |

The schematic is written by `generate_schematic.py`: connections are tables in that file.
Run it from its folder. It **overwrites** the `.kicad_sch` files and `bom.csv`.

`generate_footprints.py` writes the project footprints in `Chlorophyll.pretty`: M67, M68 and
the modem socket with its two card screw holes. M67 and M68 were checked by placing the
Hirose 3D models on them: every lead lands on its pad, every leg goes through its hole.
M113 (not fitted) has no footprint yet.

## Choices worth a second look

- **1.0 mm board**: like the original. Hirose specifies M67 and M68 for 1.6 mm (M68: ± 0.2).
- **Modem power**: 2 A available on 3.3 V, cut by two P-MOSFETs in parallel, off at reset.
- **Wake sources**: ACC, IGN, CAN and modem RI, all active low on RTC GPIOs.
- **CAN termination**: fitted but disconnected (solder jumper open), like the original.
- **Not fitted**: 12 V activation output (2011-2012 cars), M113 and its U.FL link.
- **Assembly cost**: 14 part types carry the JLCPCB "extended" fee, about US$43 at US$3.07
  each, plus US$9.71 setup and stencil `[TO CONFIRM: quote]`. Parts, boards and shipping excluded.
  Stock and prices read through jlcsearch.tscircuit.com on 2026-12-29.

## Before the layout

- [x] M68 (`GT17HN-16DP-2H`): drawing, pad numbers, footprint
- [x] M67: footprint from the Hirose drawing
- [x] mini PCIe socket and SIM holder: footprints against the TE and Same Sky drawings
- [ ] Modem card: spacer height (about 3.1 mm under the card) and clearance under it, on real parts
- [ ] Buck compensation and input stage: bench check or simulation
- [ ] TJA1043T: read the NXP datasheet (sleep with VCC present, wake reported on RXD)
- [ ] SIM holder under the original door: the original takes a full mini-SIM, this one a nano
- [ ] M67 and M68 test fit in the car harness, before ordering any PCB

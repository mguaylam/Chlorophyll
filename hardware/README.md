# TCU board, rev A (draft)

KiCad 10 project: `chlorophyll-tcu/chlorophyll-tcu.kicad_pro`. PDF of the schematic:
[chlorophyll-tcu.pdf](chlorophyll-tcu/chlorophyll-tcu.pdf). Parts: [bom.csv](chlorophyll-tcu/bom.csv).

> **Draft: not reviewed by anyone else, not simulated, nothing built.** The PCB has the
> parts placed and a first automatic routing. **Do not order it**: see the checklist.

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

## PCB placement

`generate_board.py` writes `chlorophyll-tcu.kicad_pcb` from the netlist: outline, holes,
connectors at the measured positions, all parts on the component side. It **overwrites** the
board: stop using it once routing starts in KiCad.

- **Stack-up**: 1.0 mm, 4 layers `[PROPOSAL]`.
- **Case posts**: no part and no copper within 4.6 mm of the six large holes.
- **Height limits**, estimated from the case photos: 2 mm for X 22 to 50, 3 mm for X 50 to
  70 `[TO MEASURE: case]`. Under the modem card: 1.2 mm.
- **ESP32-S3**: antenna end at the right edge, between the case inserts.
- **Routing**: `route_board.py` draws the power areas, then `maze.cpp` routes the signals.
  It also overwrites the board. Order: `generate_board.py`, `route_board.py`, `render.py` (picture).
- The script reports parts that overlap, sit on a post, or are too tall for their zone.

### Routing review, 2026-12-29

Done with KiCad's data and the TI and NXP datasheets, not by an electronics engineer and
not on a real board.

| Found | Change |
|---|---|
| Buck converter: VIN pin and C5 on an island of copper, fed by 2 vias only | C3, C4, C5 turned; one 12 V area up to the VIN pin. The script now reports split power areas |
| Ground pads of the power parts held by thin spokes | Full contact for the regulators, the input diodes and the large capacitors |
| R5 (RT) had its far pad towards the pin | Turned: 1.3 mm of track |
| USB D+ and D− on different layers | Side by side: 120.5 and 122.6 mm, 2 vias each |
| CAN: jumper JP1 20 mm away from R18, a stub on CAN L | Moved next to R18: CAN H 18.3 mm, CAN L 18.1 mm |
| C1 (12 V measurement) far from the ESP32 | Moved next to its pin |
| 12 V input: 3 vias under M67 | 5 vias |
| SIM holder across the door opening | Turned 90°, same way as the original |

TJA1043 checked against NXP Rev. 7.0: pin numbers, 3.3 V on VIO (2.8 V minimum), WAKE to
ground. Accepted for now: signals on the back cross the gaps between the In2 power areas.

## Choices worth a second look

- **1.0 mm board**: like the original. Hirose specifies M67 and M68 for 1.6 mm (M68: ± 0.2).
- **Modem power**: 2 A available on 3.3 V, cut by two P-MOSFETs in parallel, off at reset.
- **Wake sources**: ACC, IGN, CAN and modem RI, all active low on RTC GPIOs.
- **CAN termination**: fitted but disconnected (solder jumper open), like the original.
- **Not fitted**: 12 V activation output (2011-2012 cars).
- **M113**: `GT16C-1P-DS`, soldered by hand, centred at X 139.0 (from a photo, ±0.5 mm), front at
  the same place as the original. Its two screw ears make it 18.2 mm wide, against about 13.
- **Assembly cost**: 15 part types carry the JLCPCB "extended" fee, about US$46 at US$3.07
  each, plus US$9.71 setup and stencil `[TO CONFIRM: quote]`. Parts, boards and shipping excluded.
  Stock and prices read through jlcsearch.tscircuit.com on 2026-12-29.

## Before ordering

- [x] M68 (`GT17HN-16DP-2H`): drawing, pad numbers, footprint
- [x] M67: footprint from the Hirose drawing
- [x] mini PCIe socket and SIM holder: footprints against the TE and Same Sky drawings
- [ ] Paper template tried on the two case pins; new M67 and M68 tried in the harness
- [ ] Second review of the routing by an electronics person: buck converter loop, modem current path, CAN, USB
- [ ] M113 (`GT16C-1P-DS`): room in the case for the screw ears, and for the screw heads under the board
- [ ] Free height on the SIM side of the case, X 22 to 70
- [ ] Modem card: spacer height (about 3.1 mm under the card) and clearance under it, on real parts
- [ ] Buck compensation and input stage: bench check or simulation
- [ ] TJA1043T: read the NXP datasheet (sleep with VCC present, wake reported on RXD)
- [ ] SIM holder under the original door: the original takes a full mini-SIM, this one a nano
- [ ] M67 and M68 test fit in the car harness, before ordering any PCB

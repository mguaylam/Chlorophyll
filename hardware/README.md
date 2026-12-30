# TCU board, rev A (draft)

KiCad 10 project: `chlorophyll-tcu/chlorophyll-tcu.kicad_pro`. PDF of the schematic:
[chlorophyll-tcu.pdf](chlorophyll-tcu/chlorophyll-tcu.pdf). Parts: [bom.csv](chlorophyll-tcu/bom.csv).

> **Draft: not reviewed by anyone else, not simulated, nothing built.** The PCB has the
> parts placed and a first automatic routing. **Do not order it**: see the checklist.

| Sheet | Content |
|---|---|
| `power` | Fuse, TVS, reverse protection, 3.3 V / 3.5 A buck, modem switch |
| `mcu` | ESP32-S3-WROOM-1-N8, programming header, status LED |
| `vehicle` | M67, M68, CAN transceiver, ACC/IGN inputs, navi USB |
| `modem` | mini PCIe socket, 1.8 V level shifters, nano SIM |

The schematic is written by `generate_schematic.py`: connections are tables in that file.
Run it from its folder. It **overwrites** the `.kicad_sch` files and `bom.csv`.

`generate_footprints.py` writes the project footprints in `Chlorophyll.pretty`: M67, M68 and
the modem socket with its two card screw holes. M67 and M68 were checked by placing the
Hirose 3D models on them: every lead lands on its pad, every leg goes through its hole.
M113 is drawn from the Hirose drawing.

## PCB placement

`generate_board.py` writes `chlorophyll-tcu.kicad_pcb` from the netlist: outline, holes,
connectors at the measured positions, all parts on the component side. It **overwrites** the
board: stop using it once routing starts in KiCad.

- **Stack-up**: 1.0 mm, 2 layers `[PROPOSAL]`. Ground fills both sides, joined by a 5 mm grid of vias.
- **Case posts**: no part and no copper within 4.6 mm of the six large holes.
- **Height limits**, estimated from the case photos: 2 mm for X 22 to 50, 3 mm for X 50 to
  70 `[TO MEASURE: case]`. Under the modem card: 1.2 mm.
- **ESP32-S3**: antenna end at the right edge, between the case inserts. The board is cut away under the
  antenna and beside it (X 143.7 to the edge, Y 33 to 59.5), as Espressif recommends.
- **Routing**: `route_board.py` draws the power areas, then `maze.cpp` routes the signals.
  It also overwrites the board. Order: `generate_board.py`, `route_board.py`, `render.py` (picture),
  `fabrication.py` (Gerbers, parts and positions for JLCPCB, in `hardware/fabrication/`, not in git).
- The script reports parts that overlap, sit on a post, or are too tall for their zone.

### Routing review, 2026-12-29 (4-layer version)

The board has since been routed again on 2 layers, see [Cost](#cost).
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

On the 2-layer board: KiCad's check gives no error and no missing connection, ground is
continuous on the back under the buck converter, all ground areas are joined, USB D+ and D− are about 123 and 125 mm.
The routing depends on `SEED` in `route_board.py`: after a change, check that it reports 0 pieces left apart, or try another one.
Weak points: the converter's feedback track passes under the inductor, the back is no longer
a full ground plane, and the 5.7 mm antenna track is not matched to 50 Ω.

## Cost

JLCPCB quote read on 2026-12-29, nothing ordered. 5 boards, 2 of them assembled, Economic
assembly, CA$. Four small resistors were added since; no new part type. **Hand-fitted parts, shipping and taxes are not included.**

| | 4 layers, before | 2 layers, now |
|---|---|---|
| Boards | 47.32 | 14.67 |
| Setup and stencil | 14.08 | 14.08 |
| Components | 27.79 | 21.00 |
| "Extended" part fees | 62.22 | 26.66 |
| Soldering | 3.03 | 2.90 |
| **Total** | **154.42** | **79.30** |

By hand: the vehicle connectors, the programming header and the ESP32, which would need the dearer
Standard assembly. Six part types still carry the fee, with no fee-free equivalent found on
2026-12-29: buck converter, inductor, fuse, modem socket, SIM holder, U.FL. With only the buck
converter left and the others soldered by hand, the quote was CA$45.49.

| Change | What it costs in return |
|---|---|
| 4 layers to 2 | More noise and heat to check around the buck converter |
| TJA1043T to SN65HVD230 (3.3 V), 5 V regulator removed | Bus pins rated −4 to 16 V instead of ±58 V; 0.37 mA in standby |
| SMCJ24CA to SMBJ24CA | 600 W instead of 1500 W against surges |
| Two level shifter chips and a 1.8 V regulator to four MMBT3904 | UART limited to about 115200 baud `[TO CONFIRM: bench]` |
| NUP2105L to H24VNT2B on the CAN lines | Clamps at 55 V instead of about 44 V: less protection for the transceiver |
| 100 µF electrolytic to 2 × 10 µF ceramic and 1 Ω | Less energy stored on 12 V; damping to check on the bench |
| ESP32 by hand | Its ground pad, under the module, may stay unsoldered (Espressif): it only helps cooling |

## Choices worth a second look

- **1.0 mm board**: like the original. Hirose specifies M67 and M68 for 1.6 mm (M68: ± 0.2).
- **Modem power**: 2 A available on 3.3 V, cut by two P-MOSFETs in parallel, off at reset.
- **Wake sources**: ACC, IGN, CAN and modem RI and WAKE#, all active low on RTC GPIOs.
  RI only pulses (about 60 ms, once enabled with `AT+CFGRI=1`); WAKE# stays low until the firmware clears it.
  Use the plain PCIE card: pin 1 is a microphone input on the PCIEA version.
- **Modem supply during deep sleep**: the firmware must hold GPIO10 high, or the modem loses power.
- **Level shifters**: one resistor divider per line, 0.24 mA in all, against 1.65 mA for the former shared one.
- **Other modem cards**: Quectel mini PCIe cards have the UART on other pins, at 3.3 V. **They do not fit this board.**
- **CAN termination**: fitted but disconnected (solder jumper open), like the original.
- **Not fitted**: 12 V activation output (2011-2012 cars).
- **M113**: `GT16C-1P-DS`, soldered by hand, centred at X 139.0 (from a photo, ±0.5 mm), front at
  the same place as the original. Its two screw ears make it 18.2 mm wide, against about 13.
- **CAN transceiver**: the cheap one is the least robust choice on this board. A mistake on the
  12 V side is more likely to destroy it than the TJA1043T.

## Before ordering

- [x] M68 (`GT17HN-16DP-2H`): drawing, pad numbers, footprint
- [x] M67: footprint from the Hirose drawing
- [x] mini PCIe socket and SIM holder: footprints against the TE and Same Sky drawings
- [ ] Paper template tried on the two case pins; new M67 and M68 tried in the harness
- [ ] Second review of the routing by an electronics person: buck converter loop, modem current path, CAN, USB
- [ ] M113 (`GT16C-1P-DS`): room in the case for the screw ears, and for the screw heads under the board
- [ ] Free height on the SIM side of the case, X 22 to 70
- [ ] Case: nothing that must rest on the right board edge between Y 33 and 59.5 (antenna notch)
- [ ] Modem card: spacer height (about 3.1 mm under the card) and clearance under it, on real parts
- [ ] Buck compensation and input stage: bench check or simulation
- [ ] SN65HVD230: wake from standby on RXD, and surge protection with a 16 V limit on the bus pins
- [ ] Level shifters: UART with the real modem at 115200 baud
- [ ] Modem sleep with a connection open, and wake-up by RI and WAKE#
- [x] JLCPCB preview: transistors, chips, D2, D3 and D10 the right way round
- [ ] JLCPCB preview: LED D4, U.FL J6 and exact position of the modem socket J3
- [ ] SIM holder under the original door: the original takes a full mini-SIM, this one a nano
- [ ] M67 and M68 test fit in the car harness, before ordering any PCB

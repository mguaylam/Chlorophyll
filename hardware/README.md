# TCU board, rev A (draft)

KiCad 10 project: `chlorophyll-tcu/chlorophyll-tcu.kicad_pro`. PDF of the schematic:
[chlorophyll-tcu.pdf](chlorophyll-tcu/chlorophyll-tcu.pdf). Parts: [bom.csv](chlorophyll-tcu/bom.csv).

> **Draft: not reviewed by an electronics engineer, only parts of the circuit simulated, nothing built.** The PCB is placed and
> routed automatically. **Do not order it**: see the checklist.

| Sheet | Content |
|---|---|
| `power` | Fuse, TVS, reverse protection, 3.3 V / 3.5 A buck, modem switch |
| `mcu` | ESP32-S3-WROOM-1U-N16R8 (16 MB of flash, 8 MB of PSRAM), programming header, expansion header, status LED |
| `vehicle` | M67, M68, CAN transceiver, ACC/IGN inputs, navi USB |
| `modem` | mini PCIe socket for a Quectel card (EG916Q-GL), nano SIM, modem recovery header |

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
- **Height limits**, from caliper readings and a 3D scan of the case ([tcu-board.md](../docs/tcu-board.md#case)): nothing under the two
  rails of the SIM door nor under the brass inserts of the right wall, 2 mm for X 22 to 50, 3 mm for X 50 to 70. Beside and below the SIM
  holder (X 22 to 55, Y 44 to 65): no part at all, only flat test pads, since fingers and tools reach it through the open SIM door. Under the modem card:
  1.2 mm. Every part has at least 2.8 mm to spare under the scanned cover, with 0.8 mm of tolerance on its position.
- **ESP32-S3**: the pads take two modules. **WROOM-1U-N16R8** is the first choice: 6 mm shorter, no built-in antenna, so a small 2.4 GHz
  antenna goes on its socket and is glued in the case. **WROOM-1-N16R8** (built-in antenna) also fits, about 2.5 mm from the inserts. For
  it, the board is cut away under the antenna and beside it (X 136.3 to the edge, Y 33 to 59.5), and no track passes within
  15 mm. Metal of the case near that antenna may shorten its range `[TO MEASURE]`: one more reason for the 1U.
- **Logo**: on the front silkscreen, 50 mm wide, read by `generate_board.py` from `brand/svg/logo-mono-black.svg`.
- **Routing**: `route_board.py` draws the power areas, then `maze.cpp` routes the signals.
  It also overwrites the board. Order: `generate_board.py`, `route_board.py`, `render.py` (picture),
  `fabrication.py` (Gerbers, parts and positions for JLCPCB, in `hardware/fabrication/`, not in git),
  `check_placement.py` (every part on its pads and the right way round, against JLCPCB's own footprints).
- The script reports parts that overlap, sit on a post or under a screw of the modem card, or are too tall for their zone.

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
continuous on the back under the buck converter, all ground areas are joined, USB D+ and D− are 117 and 121 mm, the modem recovery USB pair 29 and 27 mm.
The routing depends on `SEED` in `route_board.py`: after a change, check that it reports 0 pieces left apart, or try another one.
Weak points: the back is not a full ground plane, and the 9.6 mm antenna track is not matched to 50 Ω.

### Last touches, 2026-12-31

After a second desk review, still without an electronics engineer and without a real board:

| Found | Change |
|---|---|
| Converter start signal (`BUCK_EN`) on the back, through the ground under the input capacitors | Stays on the front; nothing but ground on the back there, and a ground via beside C5 |
| Converter feedback took its 3.3 V from a track shared with other parts | Its own track from the output capacitors, `OWN` in `route_board.py` |
| ESP32 supply: 10 µF, Espressif suggests more for current peaks | C15 is 22 µF |
| R49 takes a pulse each time 12 V is connected | 1206 instead of 0603 |
| SIM supply track of 0.25 mm | 0.5 mm |
| Part names small or printed on pads | 1 mm high, placed clear of pads by the script; signal names beside J4 and J8, with "1.8V ONLY" |
| Solder paste on the parts soldered by hand | Removed for the ESP32, M67 and M68: it would hold them up |

## Case model

`case/generate_case.py` writes `case-cover.step` and `case-bottom.step`: the two halves of the original case, drawn from the
caliper readings and completed by the scan. Their origin is the top left corner of the board, on the component side: in KiCad, add
them as 3D models of any footprint placed on that corner. Colours only tell the parts apart: rails of the SIM door in
orange, its frame in blue, the door in green, brass in yellow.

**To check the board, not to make a case**: caliper values are good to about 0.2 mm, positions from the scan to about 0.5 mm. The thickness of the walls,
floor and ceiling is assumed. Clips, ribs, rounded corners and outside brackets are left out.

## Cost

JLCPCB quote read on 2026-12-30 with the files of the current board, nothing ordered. 5 boards, 2 of them assembled,
Economic assembly, CA$. All 38 part types were available. The last column is an **estimate** for the board of 2026-12-31 (41 types, all in stock): the same quote, plus the price difference of the parts and the fee of the CAN transceiver. **The modem card, hand-fitted parts, shipping and taxes are not included.**

| | 4 layers, first quote | 2 layers, 2026-12-29 | Quote, 2026-12-30 | Estimate, 2026-12-31 |
|---|---|---|---|---|
| Boards | 47.32 | 14.67 | 14.67 | 14.67 |
| Setup and stencil | 14.08 | 14.08 | 14.08 | 14.08 |
| Components | 27.79 | 21.00 | 24.69 | about 29 |
| "Extended" part fees | 62.22 | 26.66 | 31.11 | 35.55 |
| Soldering | 3.03 | 2.90 | 2.79 | about 3 |
| **Total** | **154.42** | **79.30** | **87.34** | **about 96** |

The increase of 2026-12-30 is C38, the 470 µF capacitor that Quectel asks for on the modem supply: the part and one more fee.
The site asks to confirm the SRV05-4 (U5, D11) by hand in the parts list. If left unticked, it is not fitted.

By hand: the vehicle connectors, the pin headers (J4, J8, and J9 if wanted) and the ESP32, which would need the dearer
Standard assembly. Eight part types still carry the fee, with no fee-free equivalent found: buck converter, CAN transceiver, inductor, fuse,
modem socket, SIM holder, U.FL and C38. On 2026-12-29, before C38, with only the buck converter left and
the others soldered by hand, the quote was CA$45.49.

**One complete unit**, parts only, when two boards are made. Prices read at the end of December 2026, at CA$1.44 for US$1. Shipping and taxes of the
board are not included.

| | CA$ |
|---|---|
| Board with its factory parts, half of the estimate above | 48 |
| Modem card, EG916Q-GL with GNSS | 55 |
| ESP32-S3-WROOM-1U-N16R8 | 7 |
| Connectors M67, M68, M113 | 16 |
| Antennas, U.FL cable, screws, spacers, pin headers (shares of small packs) | about 7 |
| **Total** | **about 133** |

Not counted: the SIM card and its plan, and the USB adapter used to test the modem (about CA$17).

| Change | What it costs in return |
|---|---|
| 4 layers to 2 | More noise and heat to check around the buck converter |
| TJA1043T to TCAN3414 (3.3 V), 5 V regulator removed | None on the bus pins: ±58 V too. No INH output |
| SMCJ24CA to SMBJ24CA | 600 W instead of 1500 W against surges |
| Level shifters and 1.8 V regulator removed: the Quectel card works at 3.3 V | SIMCom SIM7600 cards no longer fit |
| NUP2105L to H24VNT2B on the CAN lines | Clamps at 55 V instead of about 44 V: still under the 58 V of the transceiver |
| 100 µF electrolytic to 2 × 10 µF ceramic and 1 Ω | Less energy stored on 12 V; damping to check on the bench |
| ESP32 by hand | Its ground pad, under the module, may stay unsoldered (Espressif): it only helps cooling |

## Choices worth a second look

- **1.0 mm board**: like the original. Hirose specifies M67 and M68 for 1.6 mm (M68: ± 0.2).
- **Modem power**: 2 A available on 3.3 V, cut by two P-MOSFETs in parallel, off at reset.
- **Wake sources**: ACC, IGN, CAN (through `CAN_WAKE_N`, which makes its pulses longer) and modem RI and WAKE#, all active low on RTC GPIOs.
  RI and WAKE# both pulse low for 120 ms on a message, once `AT+QCFG="risignaltype","physical"` is set.
- **Modem supply during deep sleep**: the firmware must hold GPIO10 high, or the modem loses power.
- **Modem signals**: direct, at 3.3 V, through 120 Ω. Before switching the modem off, the firmware must set
  RXD and DTR low or floating, so that they do not feed an unpowered card.
- **Other modem cards**: the Quectel EG915Q-NA and EG25-GL have the same pins and screw holes, so they are the spare choices. SIMCom SIM7600
  cards have the UART on other pins, at 1.8 V: **they do not fit this board**, and neither should Telit's LE910 cards
  (UART on pins 3 and 5 at 1.8 V on the LE910Cx; LE910Q1 `[TO CONFIRM: its guide needs an account]`).
- **Recovery**: J4 programs the ESP32 even with an empty flash (serial port, EN, IO0). J8, a five-pin header on the top edge,
  gives the modem's USB and debug UART with the card in place. It replaces TP6 and TP7, which were under the card. Quectel requires
  access to the debug UART (V1.2, table 5): it was missing. J8 is there because the case is too low
  left of the socket for pins of 11.5 mm. **Pins 4 and 5 of J8 are at 1.8 V.** Details:
  [cellular-wake.md](../docs/cellular-wake.md#updates-and-recovery).
- **Expansion, J9**: seven holes at 2.54 mm for a module added later (sensor, screen, relay board). JLCPCB leaves them empty; solder a pin header
  if you need it. In order: 3.3 V, GND, GPIO39, 40, 41, 42 and 6. Names are printed on the board. GPIO6 can wake the ESP32 from deep sleep, the others cannot.
  **3.3 V signals only, without protection**: for a module inside the case, not for wires that leave it. Its 3.3 V stays on when the car is parked:
  the module must sleep, or it drains the 12 V battery. The case has about 20 mm of height there.
- **CAN termination**: fitted but disconnected (solder jumper open), like the original.
- **Not fitted**: 12 V activation output (2011-2012 cars).
- **M113**: `GT16C-1P-DS`, soldered by hand, centred at X 139.0 (from a photo, ±0.5 mm), front at
  the same place as the original. Its two screw ears make it 18.2 mm wide, against about 13.
  The original is held by two soldered metal tabs, three holes each, about 11 mm apart
  `[estimate: photo]`; this one is held by **two tapping screws from under the board**, which cut
  their thread in its plastic ears: ISO 1481 or ISO 7049, diameter 3 (ST2.9), length 6 (6.5 is the usual size). Not M3 machine screws
  (Hirose drawing EDC3-165888). Its three pins must not carry the pull of the car cable: never leave the screws out.
- **Wi-Fi antenna, not in `bom.csv`**: 2.4 GHz, 50 Ω, adhesive, with a short cable and a **U.FL (MHF I) plug**, for the WROOM-1U. Not needed with the WROOM-1.
- **Screws and spacers, not in `bom.csv`**: for M113, the 2 tapping screws above; screw first, solder after. For the modem card, 2 M2 × 8 screws
  from under the board (heads of 1.6 mm at most), 2 plain spacers of about 3.1 mm (**5.5 mm outside at most**, parts are close), 2 M2 nuts on top of the card.
- **Antenna cable, not in `bom.csv`**: from J6 to the main antenna socket of the modem card, about 10 cm, U.FL (IPEX 1) **female plugs at both ends**.
  For the first tests, an LTE antenna with the same plug goes straight on the card.
- **CAN transceiver**: the TCAN3414 is not in JLCPCB's basic parts: about CA$4.44 more per order, plus the dearer chip
  (US$1.91 at LCSC, read 2026-12-31). The SN65HVD230 saved that, but a mistake on the 12 V side could destroy it.

## Before ordering

- [x] Circuit problems 1 to 6 found while checking the ESP32 pins: corrected, on paper and in simulation ([esp32-pins.md](../docs/esp32-pins.md#problems-found-while-the-pcb-can-still-change))
- [x] M68 (`GT17HN-16DP-2H`): drawing, pad numbers, footprint
- [x] M67: footprint from the Hirose drawing
- [x] mini PCIe socket and SIM holder: footprints against the TE and Same Sky drawings
- [x] Circuit problem 7 (12 V output for 2011-2012 cars): not corrected, the part is not fitted ([esp32-pins.md](../docs/esp32-pins.md#problems-found-while-the-pcb-can-still-change))
- [ ] Paper template tried on the two case pins; new M67 and M68 tried in the harness
- [ ] Second review of the routing by an electronics person: buck converter loop, modem current path, CAN, USB
- [ ] M113 (`GT16C-1P-DS`): room in the case for the screw ears, and for the screw heads under the board. A standard ST2.9 pan head is up to about 2.4 mm high; the owner found the floor of the case as deep there as at the foot of the posts, so 3.1 mm free under both screws (the 3D scan gave a little less). Try the real screws before closing the case
- [ ] M113 is specified for a board of 1.6 ± 0.2 mm (Hirose sheet ELC4-165888); ours is 1.0 mm, so the screws come out about 1.5 mm above the ears
- [x] Free height on the SIM side of the case, X 22 to 70: D11, C36 and Q5 were under a rail of the SIM door, moved. The other small parts of that area moved too, to the right
- [x] Case: nothing that must rest on the right board edge between Y 33 and 59.5 (antenna notch): checked by the owner
- [x] Wi-Fi antenna for the ESP32-S3-WROOM-1U: its socket takes U.FL, MHF I and AMC plugs (Espressif datasheet v1.8, section 10.2). Not W.FL, MHF III or MHF 4, which are smaller
- [ ] Modem card: spacer height (about 3.1 mm under the card) and clearance under it, on real parts. Quectel's 3D model drops onto the socket and the two screw holes
- [x] Modem supply: C38, 470 µF low ESR, as Quectel asks. Phase margin: see the second calculation below; real check on the bench
- [x] Every factory part against JLCPCB's own footprints (`check_placement.py`): C38 was backwards, U.FL J6 a quarter turn off, SIM holder J5 0.35 mm off. All three corrected
- [ ] JLCPCB preview, last look before paying: C38, + towards the SIM holder (left)
- [x] C38 leakage: 0.3 mA at most at 3.3 V (RS listing), so about 0.1 mA at 12 V
- [x] 3.3 V supply, second calculation with the method of the TPS54360B datasheet (SNVSB93): 3.31 V, 3.22 to 3.39 V with 1 % parts (the modem accepts 3.0 to 3.6 V); compensation close to TI's result (12.5 kΩ for 10 kΩ fitted), phase margin 55° or more over 288 combinations of load, capacitors and chip gain. A stricter count by the second review, with a full switching cycle of delay and every extreme at once, gives 34° (52° with half a cycle; 68° in normal conditions with the modem off, 93° with it on): stable, but with less margin than first written; inductor peak about 2.8 A at 2.5 A, for 3.3 A rated
- [ ] M67 soldered: no short between leads 1, 2, 3 and 4 (0.35 mm between pads, 12 V beside ground), **before the first connection**
- [ ] Buck converter and input stage: bench check, as no one has measured them yet
- [x] CAN transceiver: SN65HVD230 (bus pins −4 to 16 V) replaced by the TCAN3414 (±58 V, TI datasheet SLLSFS8A). Same pins, except pin 5, now to ground
- [x] CAN surge protection: D10 clamps at 55 V, under the 58 V limit
- [ ] TCAN3414 in standby shows nothing on RXD before a wake-up pattern. Any frame at 500 kbit/s contains one (TI). Calculated: `CAN_WAKE_N` stays low 39 µs or more, 22 µs needed (leakage of D12 when hot not included). To check on the first board
- [ ] Modem card in hand and checked before ordering: model, firmware, SIM card accepted, TXD level ([modem.md](../docs/modem.md))
- [ ] Modem sleep with a connection open, and wake-up by RI and WAKE#
- [x] JLCPCB preview: transistors, chips, D2, D3 and D10 the right way round
- [x] LED D4 and modem socket J3: right place and right way round (`check_placement.py`)
- [ ] SIM holder under the original door: the original takes a full mini-SIM, this one a nano
- [ ] M67 and M68 test fit in the car harness, before ordering any PCB

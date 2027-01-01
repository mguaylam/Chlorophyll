#!/usr/bin/env python3
"""Generates the KiCad schematic of the Chlorophyll TCU board, rev A (draft).

The connections live in the tables below. Run it from this folder, then check with:
    kicad-cli sch erc chlorophyll-tcu.kicad_sch
Do not edit the schematic by hand while this script is still in use: it overwrites it.
"""
import json, re, uuid
from pathlib import Path

LIBDIR = Path("/usr/share/kicad/symbols")
PROJ = "chlorophyll-tcu"
NS = uuid.UUID("6f1d2c1e-0000-4000-8000-00000000c10f")
uid = lambda *a: str(uuid.uuid5(NS, "/".join(map(str, a))))
ROOT = uid("root")

# ---------------------------------------------------------------- custom symbols
def box_symbol(name, ref, left, right, w, desc):
    """left/right: lists of (number, name, type)."""
    n = max(len(left), len(right)); top = round((n - 1) / 2) * 2.54; hw = w / 2
    pins = ""
    for side, lst in ((-1, left), (1, right)):
        for i, (num, pn, t) in enumerate(lst):
            pins += (f'(pin {t} line (at {side*(hw+2.54):.2f} {top-2.54*i:.2f} {0 if side<0 else 180}) (length 2.54)'
                     f' (name "{pn}" (effects (font (size 1.27 1.27)))) (number "{num}" (effects (font (size 1.27 1.27)))))\n')
    bot = top - 2.54 * (n - 1) - 2.54
    pr = lambda k, v, y, h="": f'(property "{k}" "{v}" (at 0 {y:.2f} 0) (effects (font (size 1.27 1.27)){h}))\n'
    return (f'(symbol "{name}" (exclude_from_sim no) (in_bom yes) (on_board yes)\n'
            + pr("Reference", ref, top + 5.08) + pr("Value", name, bot - 2.54)
            + pr("Footprint", "", 0, " (hide yes)") + pr("Datasheet", "", 0, " (hide yes)") + pr("Description", desc, 0, " (hide yes)")
            + f'(symbol "{name}_0_1" (rectangle (start {-hw:.2f} {top+2.54:.2f}) (end {hw:.2f} {bot:.2f}) (stroke (width 0.254) (type default)) (fill (type background))))\n'
            + f'(symbol "{name}_1_1"\n{pins})\n)\n')

# Nissan terminal -> Hirose pin. Even terminals are on the lock side.
hirose = lambda n: 21 - n // 2 if n % 2 == 0 else 41 - (n + 1) // 2
M67SIG = {1: "B+", 2: "GND", 3: "ACC", 4: "IGN", 9: "EVCAN_H", 10: "EVCAN_L", 11: "EV_ACT"}
m67 = lambda ns: [(hirose(n), f"N{n}" + (f" {M67SIG[n]}" if n in M67SIG else ""), "passive") for n in ns]
M68SIG = {41: "U_VOICE", 42: "VOICE_GND", 46: "MFR", 47: "VBUS", 48: "D-", 49: "D_VOICE", 55: "GND", 56: "D+", 57: "SHELL"}
m68 = lambda ns: [("SH" if n == 57 else n - 40, f"{n}" + (f" {M68SIG[n]}" if n in M68SIG else ""), "passive") for n in ns]
CUSTOM = {
    # same pins as the SN65HVD230, except pin 5: SHDN, high = off, tied to ground here
    "TCAN3414": box_symbol("TCAN3414", "U", [(1, "TXD", "input"), (4, "RXD", "output"), (8, "STB", "input"), (5, "SHDN", "input")],
        [(3, "VCC", "power_in"), (7, "CANH", "bidirectional"), (6, "CANL", "bidirectional"), (2, "GND", "power_in")], 15.24,
        "3.3 V CAN FD transceiver, bus pins -58 to 58 V, wake-up pattern in standby"),
    "M67_GT25H2-40DP": box_symbol("M67_GT25H2-40DP", "J", m67(range(1, 21)), m67(range(21, 41)) + [("MP", "MP", "passive")], 35.56,
        "Vehicle connector. Pin numbers are Hirose pads, N-names are Nissan terminals"),
    "M68_GT17HN-16DP": box_symbol("M68_GT17HN-16DP", "J", m68(range(41, 49)), m68(range(49, 58)), 35.56,
        "Navi USB connector. Pin numbers are Hirose pads, names are Nissan terminals"),
    "VN800PS": box_symbol("VN800PS", "U", [("5", "VCC", "power_in"), ("8", "VCC", "power_in"), ("2", "IN", "input"), ("3", "STATUS", "open_collector"), ("1", "GND", "power_in")],
        [("6", "OUT", "passive"), ("7", "OUT", "passive"), ("4", "NC", "no_connect")], 15.24, "High-side driver, not fitted"),
}

# ---------------------------------------------------------------- library access
def block(s, i):
    d = 0; q = False; j = i
    while True:
        c = s[j]
        if q:
            if c == "\\": j += 1
            elif c == '"': q = False
        elif c == '"': q = True
        elif c == "(": d += 1
        elif c == ")":
            d -= 1
            if d == 0: return s[i:j + 1]
        j += 1
_libs = {}
def raw(lib, name):
    if lib == "Chlorophyll": return CUSTOM[name]
    s = _libs.setdefault(lib, (LIBDIR / f"{lib}.kicad_sym").read_text())
    return block(s, s.index(f'(symbol "{name}"'))
def symbol(lib, name):
    b = raw(lib, name); m = re.search(r'\(extends "([^"]+)"\)', b)
    if m:
        child = b; b = symbol(lib, m[1]).replace(f'(symbol "{m[1]}', f'(symbol "{name}')
        for q in re.finditer(r'\(property "([^"]+)"', child):          # child properties win
            new = block(child, q.start()); old = re.search(r'\(property "%s"' % re.escape(q[1]), b)
            if old: b = b.replace(block(b, old.start()), new, 1)
            else: b = b.replace('(symbol "%s_' % name, new + '\n(symbol "%s_' % name, 1)
    return b
ROT = {"D_TVS", "D_Schottky", "SolderJumper_2_Open", "LED"}      # drawn vertical, pin 1 on top
def pins(lib, name):
    out = {}
    b = symbol(lib, name)
    for m in re.finditer(r"\(pin ", b):
        p = block(b, m.start())
        x, y, a = map(float, re.search(r"\(at ([-\d.]+) ([-\d.]+) (\d+)\)", p).groups())
        out[re.search(r'\(number "([^"]*)"', p)[1]] = (x, y, int(a), p.split()[1])
    if name in ROT: out = {n: (y, -x, (a + 270) % 360, t) for n, (x, y, a, t) in out.items()}
    return out

# ---------------------------------------------------------------- parts
R = lambda v, c, **k: ("Device", "R", v, "Resistor_SMD:R_0603_1608Metric", c)
def cap(v, c, size="0603"):
    m = {"0603": "1608", "0805": "2012", "1206": "3216", "1210": "3225"}[size]
    return ("Device", "C", v, f"Capacitor_SMD:C_{size}_{m}Metric", c)
P = {
    "0R": R("0", "C21189"), "1R": ("Device", "R", "1", "Resistor_SMD:R_1206_3216Metric", "C17928"), "22R": R("22", "C23345"), "120R": R("120", "C22787"), "1k": R("1k", "C21190"),
    "10k": R("10k", "C25804"), "22k": R("22k", "C31850"), "15k": R("15k", "C22809"), "4k7": R("4.7k", "C23162"), "47k": R("47k", "C25819"), "68k": R("68k", "C23231"),
    "100k": R("100k", "C25803"), "220k": R("220k", "C22961"), "200k": R("200k", "C25811"),
    "470k": R("470k", "C23178"), "1M": R("1M", "C22935"),
    "100p": cap("100p", "C14858"), "2n2": cap("2.2n 50V", "C1604"), "22n": cap("22n", "C21122"), "100n": cap("100n 50V", "C14663"), "1u": cap("1u 50V", "C15849"),
    "22u": cap("22u 25V", "C45783", "0805"), "4u7_50": cap("4.7u 50V", "C29823", "1206"), "10u_50": cap("10u 50V", "C13585", "1206"),
    "47u": cap("47u 10V", "C96123", "1206"),
    "100u": cap("100u 6.3V", "C15008", "1206"),
    "470u": ("Device", "C_Polarized", "470u 6.3V 18m", "Capacitor_Tantalum_SMD:CP_EIA-7343-31_Kemet-D", "C402828"),      # Panasonic 6TPE470MI, polymer
    "PTC": ("Device", "Polyfuse", "2A hold 30V", "Fuse:Fuse_1812_4532Metric", "C5188720"),
    "TVS": ("Device", "D_TVS", "SMBJ24CA", "Diode_SMD:D_SMB", "C19077579"),
    "SS36": ("Device", "D_Schottky", "SS36", "Diode_SMD:D_SMA", "C7420367"),
    "BAT54": ("Device", "D_Schottky", "BAT54W", "Diode_SMD:D_SOD-123", "C7502705"),   # low leakage: a power Schottky recharges C40 when hot
    "L10": ("Device", "L", "10u 3.3A", "Inductor_SMD:L_Sunlord_SWPA8040S", "C37429"),
    "BUCK": ("Regulator_Switching", "TPS54360DDA", "TPS54360BDDA", "Package_SO:TI_SO-PowerPAD-8", "C524806"),
    "PFET": ("Transistor_FET", "AO3401A", "AO3401A", "Package_TO_SOT_SMD:SOT-23", "C15127"),
    "NFET": ("Transistor_FET", "2N7002", "2N7002", "Package_TO_SOT_SMD:SOT-23", "C8545"),
    "ESP": ("RF_Module", "ESP32-S3-WROOM-1", "ESP32-S3-WROOM-1U-N16R8", "RF_Module:ESP32-S3-WROOM-1", "C3013946"),   # same pads as the WROOM-1, whose footprint is longer: either module fits
    "CAN": ("Chlorophyll", "TCAN3414", "TCAN3414DR", "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm", "C22396693"),
    "NUP": ("Power_Protection", "NUP2105L", "H24VNT2B", "Package_TO_SOT_SMD:SOT-23", "C20615827"),
    "ESD4": ("Power_Protection", "SRV05-4", "SRV05-4", "Package_TO_SOT_SMD:SOT-23-6", "C7420376"),
    "MPCIE": ("Connector", "Bus_PCI_Express_Mini", "1775838-2 mini PCIe", "Chlorophyll:MiniPCIe_TE_1775838-2_FullCard", "C91936"),
    "SIM": ("Connector", "SIM_Card_Shielded", "NSIM-2-C nano SIM", "Connector_Card:nanoSIM_Hinged_CUI_NSIM-2-C", "C29799059"),
    "HSD": ("Chlorophyll", "VN800PS", "VN800PSTR-E", "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm", "C2688489"),
    "LED": ("Device", "LED", "red", "LED_SMD:LED_0603_1608Metric", "C2286"),
    "M67": ("Chlorophyll", "M67_GT25H2-40DP", "GT25H2-40DP-2.2H(10)", "Chlorophyll:Hirose_GT25H2-40DP-2.2H", ""),
    "M68": ("Chlorophyll", "M68_GT17HN-16DP", "GT17HN-16DP-2H(56)", "Chlorophyll:Hirose_GT17HN-16DP-2H", ""),
    "HDR": ("Connector_Generic", "Conn_01x06", "PROG", "Connector_PinHeader_2.54mm:PinHeader_1x06_P2.54mm_Vertical", ""),
    "HDR7": ("Connector_Generic", "Conn_01x07", "EXPANSION", "Connector_PinHeader_2.54mm:PinHeader_1x07_P2.54mm_Vertical", ""),
    "HDR5": ("Connector_Generic", "Conn_01x05", "MODEM RECOVERY", "Connector_PinHeader_2.54mm:PinHeader_1x05_P2.54mm_Vertical", ""),
    "UFL": ("Connector", "Conn_Coaxial", "U.FL", "Connector_Coaxial:U.FL_Hirose_U.FL-R-SMT-1_Vertical", "C88374"),
    "M113": ("Connector", "Conn_Coaxial", "GT16C-1P-DS", "Chlorophyll:Hirose_GT16C-1P-DS", ""),
    "JP": ("Jumper", "SolderJumper_2_Open", "open", "Jumper:SolderJumper-2_P1.3mm_Open_TrianglePad1.0x1.5mm", ""),
    "TP": ("Connector", "TestPoint", "TP", "TestPoint:TestPoint_Pad_D1.5mm", ""),
}

# Carries a JLCPCB "extended" fee (about C$4.44 per type) and is easy enough to solder by hand
HAND = {"ESP"}

SHEETS = {}
def sheet(name, title, notes): SHEETS[name] = dict(title=title, notes=notes, parts=[])
def part(sh, ref, kind, x, y, nets, dnp=False, value=None):
    SHEETS[sh]["parts"].append((ref, kind, x * 2.54, y * 2.54, {str(k): v for k, v in nets.items()}, dnp, value))
_n = {}
def two(sh, kind, a, b, x, y, ref=None, **k):
    p = {"TVS": "D", "SS36": "D", "PTC": "F", "L10": "L", "LED": "D", "JP": "JP"}.get(kind) or ("C" if P[kind][1].startswith("C") else "R")
    if not ref: _n[p] = _n.get(p, 0) + 1
    part(sh, ref or f"{p}{_n[p]}", kind, x, y, {1: a, 2: b}, **k)
def row(sh, y, items, x0=12, dx=9):
    for i, it in enumerate(items):
        if it[0] == "-": _n[it[1]] = _n.get(it[1], 0) + 1      # a part was removed: keep the other numbers
        else: two(sh, *it[:3], x0 + dx * i, y, **(it[3] if len(it) > 3 else {}))

# ================================================================ POWER
sheet("power", "Power supplies", [
    "+12V_IN (M67 B+) > PTC > TVS > reverse Schottky > +12V_P. The car fuse is 20 A, so the board has its own.",
    "SMBJ24CA clamps at 38.9 V: the buck, rated 60 V, is the only chip on this rail.",
    "C2, C37 and R49 (1 ohm, 1206: it takes a pulse at each connection) damp the ringing of the 12 V wire; they replace a 100 uF electrolytic. TO VERIFY on the bench.",
    "Buck 3.31 V, about 485 kHz (RT 200k). Starts at about 6.3 V, stops at about 4.7 V.",
    "Compensation: 10k + 22n, 100p, computed for about 100 uF effective. TO VERIFY on the bench.",
    "Modem switch: two AO3401A in parallel, off by default, gate slope set by R 22k and C 100n (about 1 V/ms).",
    "C39 keeps the gate at 3.3 V while the supply rises: without it, C14 turns the switch on at power-up. R55 discharges the modem supply once it is off."])
row("power", 18, [("PTC", "+12V_IN", "+12V_F"), ("TVS", "+12V_F", "GND"), ("1M", "+12V_F", "VBAT_SENSE"), ("100k", "VBAT_SENSE", "GND"),
    ("100n", "VBAT_SENSE", "GND"), ("SS36", "+12V_P", "+12V_F"), ("10u_50", "+12V_P", "DAMP"), ("10u_50", "+12V_P", "GND"), ("10u_50", "+12V_P", "GND"),
    ("100n", "+12V_P", "GND"), ("470k", "+12V_P", "BUCK_EN"), ("100k", "BUCK_EN", "GND"), ("200k", "BUCK_RT", "GND"),
    ("10u_50", "+12V_P", "DAMP", {"ref": "C37"}), ("1R", "DAMP", "GND", {"ref": "R49"})])
part("power", "U1", "BUCK", 24, 45, {1: "BUCK_BOOT", 2: "+12V_P", 3: "BUCK_EN", 4: "BUCK_RT", 5: "BUCK_FB", 6: "BUCK_COMP", 7: "GND", 8: "BUCK_SW", 9: "GND"})
row("power", 45, [("100n", "BUCK_BOOT", "BUCK_SW"), ("SS36", "BUCK_SW", "GND"), ("L10", "BUCK_SW", "+3V3"), ("47u", "+3V3", "GND"), ("47u", "+3V3", "GND"),
    ("47u", "+3V3", "GND"), ("47k", "+3V3", "BUCK_FB"), ("15k", "BUCK_FB", "GND"), ("10k", "BUCK_COMP", "BUCK_CZ"), ("22n", "BUCK_CZ", "GND"), ("100p", "BUCK_COMP", "GND")], x0=46)
row("power", 72, [("-", "C"), ("-", "C"), ("220k", "+3V3", "MODEM_G"), ("22k", "MODEM_G", "MODEM_GD"), ("100n", "+3V3_MODEM", "MODEM_G"), ("100k", "MODEM_PWR_EN", "GND")], x0=46)
two("power", "1u", "+3V3", "MODEM_G", 46, 72, ref="C39")
two("power", "4k7", "+3V3_MODEM", "GND", 55, 72, ref="R55")
part("power", "Q1", "PFET", 106, 72, {1: "MODEM_G", 2: "+3V3", 3: "+3V3_MODEM"})
part("power", "Q2", "PFET", 122, 72, {1: "MODEM_G", 2: "+3V3", 3: "+3V3_MODEM"})
part("power", "Q3", "NFET", 138, 72, {1: "MODEM_PWR_EN", 2: "GND", 3: "MODEM_GD"})
for i, n in {1: "+12V_P", 2: "+3V3", 4: "+3V3_MODEM", 5: "GND"}.items(): part("power", f"TP{i}", "TP", 4 + 10 * i, 94, {1: n})

# ================================================================ MCU
sheet("mcu", "Controller: ESP32-S3-WROOM-1U-N16R8", [
    "All wake sources are on RTC GPIOs (0 to 21) and active low: ACC_N, IGN_N, CAN_WAKE_N, MODEM_RI, MODEM_WAKE_N.",
    "CAN_WAKE_N: a CAN bit is too short to wake the ESP32 for certain. D12, R56 and C40 hold it low during a frame and up to 0.3 ms after; R57 keeps C40 from slowing CAN_RXD down.",
    "CAN_TXD_MCU is on IO47: IO1 to IO20 can go low for 60 us at power-up, which would transmit on the bus. R58 keeps it recessive.",
    "VBAT_SENSE = battery / 11 on ADC1. The USB port goes to the car, so programming uses header J4.",
    "J4: 1 +3V3, 2 GND, 3 board TX, 4 board RX, 5 EN, 6 IO0.",
    "J9, for a module added later, pins optional: 1 +3V3 (always on), 2 GND, 3 IO39, 4 IO40, 5 IO41, 6 IO42, 7 IO6 (can wake the ESP32). 3.3 V signals only.",
    "IO35, IO36 and IO37 are used by the PSRAM inside the N16R8 module: leave them open."])
part("mcu", "U3", "ESP", 60, 48, {1: "GND", 40: "GND", 41: "GND", 2: "+3V3", 3: "ESP_EN", 27: "ESP_IO0", 39: "VBAT_SENSE", 38: "ACC_N",
    4: "IGN_N", 5: "CAN_RXD", 24: "CAN_TXD_MCU", 7: "CAN_RS", 12: "CAN_WAKE_N", 17: "MODEM_WAKE_N", 18: "MODEM_PWR_EN", 19: "MODEM_RI", 20: "MODEM_DTR",
    21: "MODEM_RST", 22: "HSD_IN", 8: "HSD_STATUS", 9: "MODEM_RTS_MCU", 25: "MODEM_CTS_MCU", 10: "MODEM_RXD_MCU", 11: "MODEM_TXD_MCU", 13: "USB_DN", 14: "USB_DP", 23: "VBUS_SENSE",
    31: "LED_A", 36: "PROG_RX", 37: "PROG_TX", 6: "EXP_IO6", 32: "EXP_IO39", 33: "EXP_IO40", 34: "EXP_IO41", 35: "EXP_IO42"})
row("mcu", 18, [("22u", "+3V3", "GND"), ("100n", "+3V3", "GND"), ("10k", "+3V3", "ESP_EN"), ("1u", "ESP_EN", "GND"), ("10k", "+3V3", "ESP_IO0"), ("1k", "LED_A", "LED_K"), ("LED", "GND", "LED_K")], x0=92)
row("mcu", 78, [("1k", "CAN_RXD", "CAN_WAKE_K", {"ref": "R57"}), ("BAT54", "CAN_WAKE_K", "CAN_WAKE_N", {"ref": "D12"}), ("100k", "+3V3", "CAN_WAKE_N", {"ref": "R56"}),
    ("2n2", "CAN_WAKE_N", "GND", {"ref": "C40"}), ("10k", "+3V3", "CAN_TXD_MCU", {"ref": "R58"})], x0=92)
part("mcu", "J4", "HDR", 110, 48, {1: "+3V3", 2: "GND", 3: "PROG_TX", 4: "PROG_RX", 5: "ESP_EN", 6: "ESP_IO0"})
part("mcu", "J9", "HDR7", 128, 48, {1: "+3V3", 2: "GND", 3: "EXP_IO39", 4: "EXP_IO40", 5: "EXP_IO41", 6: "EXP_IO42", 7: "EXP_IO6"})

# ================================================================ VEHICLE
sheet("vehicle", "Vehicle: M67, M68, CAN, USB", [
    "M67 pin numbers are Hirose pads; N-names are Nissan terminals (docs/tcu-board.md). Terminals 9/10 are EV-CAN: manual, plus one CAN protector per line on the original board.",
    "No CAN termination by default, like the original board: JP1 stays open. R 0R in CAN_H and CAN_L isolate the block for bring-up.",
    "TCAN3414: CAN_RS (pin STB) high = standby, 10 uA. RXD stays high until a wake-up pattern, which any normal frame holds; then CAN_RXD follows the bus and wakes the ESP32 through CAN_WAKE_N. R40 keeps it in standby at reset. Bus pins withstand -58 to 58 V.",
    "VBUS is only sensed, never driven. VN800PS and its parts are not fitted: needed up to model year 2012 only.",
    "M68 pin numbers are Hirose pads = Nissan terminal minus 40 (Hirose drawing); SH = shell, terminal 57.",
    "TP8 to TP11: the other terminals of M68 that have a wire in a 2015 car (41, 42, 49, 46). Pads only, never connect them to the ESP32 without protection."])
nets67 = {hirose(1): "+12V_IN", hirose(2): "GND", hirose(3): "ACC_12V", hirose(4): "IGN_12V", hirose(9): "BUS_CANH", hirose(10): "BUS_CANL", hirose(11): "EV_ACT_12V", "MP": "GND"}
part("vehicle", "J1", "M67", 30, 38, nets67)
part("vehicle", "J2", "M68", 30, 78, {7: "USB_VBUS", 8: "USB_BUS_DN", 15: "GND", 16: "USB_BUS_DP", "SH": "USB_SHELL",
    1: "U_VOICE", 2: "VOICE_GND", 9: "D_VOICE", 6: "NAVI_46"})
for i, n in {8: "U_VOICE", 9: "VOICE_GND", 10: "D_VOICE", 11: "NAVI_46"}.items(): part("vehicle", f"TP{i}", "TP", 10 * (i - 7) + 5, 91, {1: n})
part("vehicle", "U4", "CAN", 80, 42, {1: "CAN_TXD_MCU", 2: "GND", 3: "+3V3", 4: "CAN_RXD", 5: "GND", 6: "CAN_L", 7: "CAN_H", 8: "CAN_RS"})
part("vehicle", "D10", "NUP", 104, 42, {1: "BUS_CANH", 2: "BUS_CANL", 3: "GND"})
row("vehicle", 17, [("-", "R"), ("0R", "CAN_H", "BUS_CANH"), ("0R", "CAN_L", "BUS_CANL"), ("120R", "BUS_CANH", "CAN_TERM"), ("JP", "CAN_TERM", "BUS_CANL"),
    ("-", "C"), ("100n", "+3V3", "GND"), ("-", "C"), ("100k", "+3V3", "CAN_RS", {"ref": "R40"})], x0=66)
row("vehicle", 66, [("100k", "ACC_12V", "ACC_G"), ("68k", "ACC_G", "GND"), ("100n", "ACC_G", "GND"), ("100k", "+3V3", "ACC_N"),
    ("100k", "IGN_12V", "IGN_G"), ("68k", "IGN_G", "GND"), ("100n", "IGN_G", "GND"), ("100k", "+3V3", "IGN_N")], x0=66)
part("vehicle", "Q4", "NFET", 138, 60, {1: "ACC_G", 2: "GND", 3: "ACC_N"})
part("vehicle", "Q5", "NFET", 138, 80, {1: "IGN_G", 2: "GND", 3: "IGN_N"})
part("vehicle", "U5", "ESD4", 72, 92, {1: "USB_BUS_DN", 6: "USB_BUS_DN", 3: "USB_BUS_DP", 4: "USB_BUS_DP", 2: "GND", 5: "USB_VBUS"})
row("vehicle", 92, [("22R", "USB_BUS_DN", "USB_DN"), ("22R", "USB_BUS_DP", "USB_DP"), ("68k", "USB_VBUS", "VBUS_SENSE"), ("100k", "VBUS_SENSE", "GND"), ("0R", "USB_SHELL", "GND")], x0=90)
part("vehicle", "U6", "HSD", 128, 40, {5: "+12V_P", 8: "+12V_P", 2: "HSD_IN", 3: "HSD_STATUS", 1: "GND", 6: "EV_ACT_12V", 7: "EV_ACT_12V"}, dnp=True)
row("vehicle", 17, [("10k", "HSD_IN", "GND", {"dnp": True}), ("10k", "+3V3", "HSD_STATUS", {"dnp": True})], x0=140)

# ================================================================ MODEM
sheet("modem", "LTE modem and SIM", [
    "Quectel mini PCIe card: EG916Q-GL (LTE Cat 1 bis, worldwide). Same pins on EG915Q-NA and EG25-GL. A SIMCom SIM7600 card does NOT fit: its UART is on pins 17, 19, 44, 46.",
    "Socket pin names are the generic PCIe ones. Quectel: 11 RXD in, 13 TXD out, 17 RI, 31 DTR, 1 WAKE#, all at 3.3 V: no level shifter.",
    "Flow control: 23 CTS is an input of the modem, 25 RTS is an output (Quectel, figure 5). Off by default, AT+IFC turns it on. The firmware can exchange both lines.",
    "Before cutting the modem supply, the firmware sets RXD, CTS and DTR low or floating. R41 keeps RXD high while the ESP32 sleeps. The card pulls DTR up itself. RI and WAKE# are pulled up to the modem supply, so they are low while it is off.",
    "RI and WAKE# pulse low for 120 ms on each message, after AT+QCFG=risignaltype,physical. MODEM_RST high pulls PERST# low: reset after 150 to 460 ms.",
    "R42: pull-up of the SIM data line, as in Quectel's reference circuit. SIM detect is not used.",
    "J8, recovery of the modem: 1 GND, 2 USB D-, 3 USB D+, 4 debug TX, 5 debug RX. Debug UART is 1.8 V: never connect 3.3 V to it.",
    "Card held by two M2 screws on 3 mm spacers; about 1.6 mm free under the module, so keep parts there under 1.2 mm.",
    "C38: 470 uF low ESR, as Quectel asks. The ceramic capacitors alone are 347 uF nominal, less at 3.3 V."])
gnds = (4, 9, 15, 18, 21, 26, 27, 29, 34, 35, 37, 40, 43, 50, "MP")
part("modem", "J3", "MPCIE", 32, 48, {**{g: "GND" for g in gnds}, **{v: "+3V3_MODEM" for v in (2, 39, 41, 52)},
    1: "MODEM_WAKE_N", 8: "SIM_VDD", 10: "M_SIM_IO", 12: "M_SIM_CLK", 14: "M_SIM_RST", 11: "M_RXD", 13: "M_TXD", 17: "MODEM_RI", 23: "M_CTS", 25: "M_RTS", 31: "M_DTR", 22: "M_PERST_N", 36: "M_USB_DN", 38: "M_USB_DP", 28: "M_DBG_RXD", 48: "M_DBG_TXD"})
row("modem", 17, [("100u", "+3V3_MODEM", "GND"), ("100u", "+3V3_MODEM", "GND"), ("100u", "+3V3_MODEM", "GND"), ("47u", "+3V3_MODEM", "GND"), ("100n", "+3V3_MODEM", "GND"), ("100n", "+3V3_MODEM", "GND"), ("1u", "+3V3_MODEM", "GND"), ("-", "C"),
    ("-", "C"), ("-", "C"), ("-", "C"), ("-", "C")], x0=52)
two("modem", "470u", "+3V3_MODEM", "GND", 115, 17, ref="C38")
# resistors in series: they limit the current if a pin of the ESP32 is left high while the modem is off
row("modem", 62, [("120R", "MODEM_RXD_MCU", "M_RXD"), ("120R", "MODEM_DTR", "M_DTR"), ("120R", "M_TXD", "MODEM_TXD_MCU"), ("100k", "+3V3_MODEM", "MODEM_RI"),
    ("100k", "MODEM_RST", "GND"), ("100n", "M_PERST_N", "GND"), ("22R", "M_SIM_IO", "SIM_IO"), ("22R", "M_SIM_CLK", "SIM_CLK"), ("22R", "M_SIM_RST", "SIM_RST"), ("100n", "SIM_VDD", "GND")], x0=62)
row("modem", 40, [("100k", "+3V3_MODEM", "M_RXD", {"ref": "R41"}), ("15k", "SIM_VDD", "SIM_IO", {"ref": "R42"}), ("100k", "+3V3_MODEM", "MODEM_WAKE_N", {"ref": "R54"}),
    ("120R", "MODEM_CTS_MCU", "M_CTS", {"ref": "R59"}), ("120R", "M_RTS", "MODEM_RTS_MCU", {"ref": "R60"})], x0=62)
part("modem", "Q6", "NFET", 68, 86, {1: "MODEM_RST", 2: "GND", 3: "M_PERST_N"})
part("modem", "J5", "SIM", 122, 88, {1: "SIM_VDD", 2: "SIM_RST", 3: "SIM_CLK", 5: "GND", 7: "SIM_IO", "SH": "GND"})
part("modem", "D11", "ESD4", 92, 88, {1: "SIM_IO", 3: "SIM_CLK", 4: "SIM_RST", 2: "GND", 5: "SIM_VDD"})
part("modem", "J8", "HDR5", 18, 90, {1: "GND", 2: "M_USB_DN", 3: "M_USB_DP", 4: "M_DBG_TXD", 5: "M_DBG_RXD"})
part("modem", "J6", "UFL", 36, 90, {1: "ANT", 2: "GND"}); part("modem", "J7", "M113", 50, 90, {1: "ANT", 2: "GND"})
FLAGS = ["+12V_F", "+12V_P", "GND", "+3V3", "+3V3_MODEM", "M_DBG_RXD", "M_DBG_TXD"]   # nets fed through passive parts; the generic socket symbol calls pins 28 and 48 power inputs

# ---------------------------------------------------------------- output
E = lambda s=1.27, extra="": f"(effects (font (size {s} {s})){extra})"
def label(net, x, y, a, key):
    j = "left" if a in (0, 90) else "right"
    return (f'(global_label "{net}" (shape passive) (at {x:.2f} {y:.2f} {a}) (fields_autoplaced yes) {E(1.27, f" (justify {j})")} (uuid "{uid("lab", key)}")'
            f' (property "Intersheetrefs" "${{INTERSHEET_REFS}}" (at {x:.2f} {y:.2f} 0) {E(1.27, " (hide yes)")}))\n')
def instance(sh, ref, lib, name, value, fp, lcsc, x, y, dnp, big, power=False):
    u = uid("sym", sh, ref); path = f"/{ROOT}/{uid('sheet', sh)}"
    rx, ry, vy = (x + 2.54, y - 1.27, y + 1.27) if not big else (x - big[0], y - big[1], y - big[1] + 2.54)
    ta = 90 if name in ROT else 0
    pr = lambda k, v, px, py, h=False: f'(property "{k}" "{v}" (at {px:.2f} {py:.2f} {ta}) {E(1.27, " (justify left)" + (" (hide yes)" if h else ""))})\n'
    s = (f'(symbol (lib_id "{lib}:{name}") (at {x:.2f} {y:.2f} {270 if name in ROT else 0}) (unit 1) (exclude_from_sim no) (in_bom {"no" if power or name=="TestPoint" else "yes"}) (on_board yes) (dnp {"yes" if dnp else "no"}) (uuid "{u}")\n'
         + pr("Reference", ref, rx, ry, power) + pr("Value", value, rx if not power else x - 1.5, vy if not power else y + 5, power and name == "PWR_FLAG") + pr("Footprint", fp, x, y, True) + pr("Datasheet", "", x, y, True) + pr("Description", "", x, y, True))
    if lcsc: s += pr("LCSC", lcsc, x, y, True)
    s += "".join(f'(pin "{n}" (uuid "{uid("pin", sh, ref, n)}"))\n' for n in pins(lib, name))
    return s + f'(instances (project "{PROJ}" (path "{path}" (reference "{ref}") (unit 1)))))\n'

intended, bom = {}, {}
def build(sh, page):
    d = SHEETS[sh]; body = ""; used = {}; g = 0
    def lib_use(l, n): used[f"{l}:{n}"] = symbol(l, n).replace(f'(symbol "{n}"', f'(symbol "{l}:{n}"', 1)
    for ref, kind, x, y, nets, dnp, val in d["parts"]:
        lib, name, value, fp, lcsc = P[kind]; lib_use(lib, name); pp = pins(lib, name)
        assert set(nets) <= set(pp), (ref, set(nets) - set(pp))
        big = None
        if len(pp) > 2 or lib == "Chlorophyll":
            wide = len(pp) > 3 or lib == "Chlorophyll" or lib == "Regulator_Linear"
            big = (max(abs(p[0]) for p in pp.values()) - 2.54, max(p[1] for p in pp.values()) + (3.81 if any(p[2] == 270 for p in pp.values()) else 7.62)) if wide else (-6.35, 1.27)
        body += instance(sh, ref, lib, name, val or value, fp, lcsc, x, y, dnp, big)
        assert ref not in bom, ref; bom[ref] = (value, lcsc, dnp, fp, kind in HAND)
        seen = {}
        for num, (px, py, a, typ) in pp.items():
            net = nets.get(num); X, Y = x + px, y - py; key = f"{sh}/{ref}/{num}"
            if net: intended.setdefault(net, set()).add((ref, num))
            if (X, Y) in seen: assert seen[X, Y] == net, key; continue
            seen[X, Y] = net
            if net is None:
                if typ != "no_connect": body += f'(no_connect (at {X:.2f} {Y:.2f}) (uuid "{uid("nc", key)}"))\n'
                continue
            dx, dy, la = {0: (-2.54, 0, 180), 180: (2.54, 0, 0), 270: (0, -2.54, 90), 90: (0, 2.54, 270)}[a]
            body += f'(wire (pts (xy {X:.2f} {Y:.2f}) (xy {X+dx:.2f} {Y+dy:.2f})) (stroke (width 0) (type default)) (uuid "{uid("wire", key)}"))\n'
            if net == "GND" and a == 90:
                g += 1; lib_use("power", "GND"); body += instance(sh, f"#PWR{page}{g:02d}", "power", "GND", "GND", "", "", X + dx, Y + dy, False, None, True)
            else: body += label(net, X + dx, Y + dy, la, key)
    if sh == "power":
        for i, n in enumerate(FLAGS):
            x, y = (70 + 10 * i) * 2.54, 94 * 2.54; lib_use("power", "PWR_FLAG")
            body += instance(sh, f"#FLG{i+1:02d}", "power", "PWR_FLAG", "PWR_FLAG", "", "", x, y, False, None, True) + label(n, x, y, 270, f"flag{n}")
    for i, t in enumerate(d["notes"]):
        body += f'(text "{t}" (exclude_from_sim no) (at 12.7 {262+4*i} 0) {E(1.6, " (justify left)")} (uuid "{uid("note", sh, i)}"))\n'
    libs = "".join(used.values())
    return (f'(kicad_sch (version 20231120) (generator "chlorophyll") (generator_version "1") (uuid "{uid("file", sh)}") (paper "A3")\n'
            f'(title_block (title "Chlorophyll TCU - {d["title"]}") (date "2026-12-31") (rev "A draft") (comment 1 "Draft: not reviewed, nothing built"))\n(lib_symbols\n{libs})\n{body})\n')

page = 2; boxes = ""
for i, sh in enumerate(SHEETS):
    Path(f"{sh}.kicad_sch").write_text(build(sh, page)); x, y = 30 + 90 * (i % 2), 40 + 45 * (i // 2)
    boxes += (f'(sheet (at {x} {y}) (size 70 25) (stroke (width 0.15) (type solid)) (fill (color 0 0 0 0)) (uuid "{uid("sheet", sh)}")\n'
              f'(property "Sheetname" "{sh}" (at {x} {y-1} 0) {E(1.8, " (justify left bottom)")})\n(property "Sheetfile" "{sh}.kicad_sch" (at {x} {y+26} 0) {E(1.27, " (justify left top)")})\n'
              f'(instances (project "{PROJ}" (path "/{ROOT}" (page "{page}")))))\n'); page += 1
Path(f"{PROJ}.kicad_sch").write_text(
    f'(kicad_sch (version 20231120) (generator "chlorophyll") (generator_version "1") (uuid "{ROOT}") (paper "A4")\n'
    f'(title_block (title "Chlorophyll TCU") (date "2026-12-31") (rev "A draft"))\n(lib_symbols)\n{boxes}'
    f'(sheet_instances (path "/" (page "1"))))\n')
Path("Chlorophyll.kicad_sym").write_text('(kicad_symbol_lib (version 20231120) (generator "chlorophyll")\n' + "".join(CUSTOM.values()) + ")\n")
Path("fp-lib-table").write_text('(fp_lib_table (version 7)\n (lib (name "Chlorophyll")(type "KiCad")(uri "${KIPRJMOD}/Chlorophyll.pretty")(options "")(descr "")))\n')
Path("sym-lib-table").write_text('(sym_lib_table (version 7)\n (lib (name "Chlorophyll")(type "KiCad")(uri "${KIPRJMOD}/Chlorophyll.kicad_sym")(options "")(descr "")))\n')
if not Path(f"{PROJ}.kicad_pro").exists():
    Path(f"{PROJ}.kicad_pro").write_text(json.dumps({"meta": {"filename": f"{PROJ}.kicad_pro", "version": 1}}, indent=2) + "\n")
if __name__ == "__main__":
    import sys
    if "--dump" in sys.argv:
        print(json.dumps({"nets": {n: sorted(map(list, p)) for n, p in intended.items()}, "bom": bom}))
    else: 
        import csv
        groups = {}
        for ref, (value, lcsc, dnp, fp, byhand) in bom.items():
            if not ref.startswith("TP"): groups.setdefault((value, fp.split(":")[-1], lcsc, dnp, byhand), []).append(ref)
        with open("bom.csv", "w", newline="") as f:
            w = csv.writer(f, lineterminator="\n"); w.writerow(["Comment", "Designator", "Footprint", "LCSC", "Qty", "Fitted by"])
            for (v, fp, l, dnp, byhand), refs in sorted(groups.items(), key=lambda g: g[1][0]):
                w.writerow([v, ",".join(refs), fp, l, len(refs), "not fitted" if dnp else "-" if v == "open" else "factory" if l and not byhand else "hand"])
        print(len(bom), "parts,", len(intended), "nets")

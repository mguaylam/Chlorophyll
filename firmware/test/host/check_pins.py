"""Compares the pins of the firmware with the ESP32-S3 module on the PCB.

Both the table (every net, in both directions) and the constants that the drivers use.
"""

import re
import subprocess
import sys
from pathlib import Path

PCB = Path(__file__).parents[3] / "hardware/chlorophyll-tcu/chlorophyll-tcu.kicad_pcb"

# Module pad -> GPIO. ESP32-S3-WROOM-1 datasheet v1.8, table 3-1. Other pads: power and EN.
PAD_TO_GPIO = {
    4: 4, 5: 5, 6: 6, 7: 7, 8: 15, 9: 16, 10: 17, 11: 18, 12: 8, 13: 19, 14: 20, 15: 3, 16: 46,
    17: 9, 18: 10, 19: 11, 20: 12, 21: 13, 22: 14, 23: 21, 24: 47, 25: 48, 26: 45, 27: 0, 28: 35,
    29: 36, 30: 37, 31: 38, 32: 39, 33: 40, 34: 41, 35: 42, 36: 44, 37: 43, 38: 2, 39: 1,
}  # fmt: skip

CONSTANT_TO_NET = {
    "kVbatSense": "VBAT_SENSE", "kAccN": "ACC_N", "kIgnN": "IGN_N",
    "kCanRxd": "CAN_RXD", "kCanTxd": "CAN_TXD_MCU", "kCanRs": "CAN_RS", "kCanWakeN": "CAN_WAKE_N",
    "kModemWakeN": "MODEM_WAKE_N", "kModemPowerOn": "MODEM_PWR_EN", "kModemRi": "MODEM_RI", "kModemDtr": "MODEM_DTR",
    "kModemReset": "MODEM_RST", "kModemTx": "MODEM_RXD_MCU", "kModemRx": "MODEM_TXD_MCU",
    "kModemRts": "MODEM_CTS_MCU", "kModemCts": "MODEM_RTS_MCU",
    "kActivationOn": "HSD_IN", "kActivationStatus": "HSD_STATUS",
    "kUsbDn": "USB_DN", "kUsbDp": "USB_DP", "kVbusSense": "VBUS_SENSE",
    "kBoot": "ESP_IO0", "kLed": "LED_A", "kConsoleTx": "PROG_TX", "kConsoleRx": "PROG_RX",
}  # fmt: skip


def pcb_pins() -> dict[int, str]:
    footprints = PCB.read_text().split("\n\t(footprint ")
    [module] = [f for f in footprints if '(property "Reference" "U3"' in f]
    pads = re.findall(r'\(pad "(\d+)"(.*?)\n\t\t\)', module, re.S)
    nets = {int(pad): re.search(r'\(net "([^"]*)"\)', body) for pad, body in pads}
    missing = PAD_TO_GPIO.keys() - nets.keys()
    assert not missing, f"module pads not found on the PCB: {sorted(missing)}"
    return {
        PAD_TO_GPIO[pad]: net[1]
        for pad, net in nets.items()
        if pad in PAD_TO_GPIO and net and not net[1].startswith("unconnected-")
    }


def firmware_pins(dump: str) -> tuple[dict[int, str], dict[str, int]]:
    lines = subprocess.run([dump], check=True, capture_output=True, text=True).stdout.splitlines()
    pins = [line.split() for line in lines]
    table = {int(gpio): name for gpio, name in pins if name not in CONSTANT_TO_NET}
    constants = {name: int(gpio) for gpio, name in pins if name in CONSTANT_TO_NET}
    return table, constants


def main() -> int:
    pcb = pcb_pins()
    firmware, constants = firmware_pins(sys.argv[1])
    for gpio in sorted(pcb.keys() | firmware.keys()):
        if pcb.get(gpio) != firmware.get(gpio):
            print(f"GPIO{gpio}: PCB {pcb.get(gpio)}, firmware {firmware.get(gpio)}")
    wrong = [name for name, net in CONSTANT_TO_NET.items() if pcb.get(constants.get(name)) != net]
    for name in wrong:
        print(f"{name} should be on {CONSTANT_TO_NET[name]}, it is on {pcb.get(constants.get(name))}")
    print(f"{len(firmware)} pins in the firmware, {len(pcb)} on the PCB")
    return pcb != firmware or bool(wrong)


if __name__ == "__main__":
    sys.exit(main())

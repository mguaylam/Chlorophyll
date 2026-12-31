// Prints the pins for check_pins.py: "<gpio> <net>" for the table, then "<gpio> <constant>" for the
// constants that the drivers use.

#include "board/pins.hpp"

#include <cstdio>

#define PIN(name) {#name, chlorophyll::board::name}

constexpr struct {
    const char* name;
    int gpio;
} kConstants[] = {
    PIN(kVbatSense), PIN(kAccN), PIN(kIgnN), PIN(kCanRxd), PIN(kCanTxd), PIN(kCanRs), PIN(kCanWakeN),
    PIN(kModemWakeN), PIN(kModemPowerOn), PIN(kModemRi), PIN(kModemDtr), PIN(kModemReset), PIN(kModemTx), PIN(kModemRx),
    PIN(kModemRts), PIN(kModemCts),
    PIN(kActivationOn), PIN(kActivationStatus), PIN(kUsbDn), PIN(kUsbDp), PIN(kVbusSense), PIN(kBoot), PIN(kLed),
    PIN(kConsoleTx), PIN(kConsoleRx),
};

int main() {
    for (const auto& pin : chlorophyll::board::kPins) {
        std::printf("%d %.*s\n", pin.gpio, static_cast<int>(pin.net.size()), pin.net.data());
    }
    for (const auto& constant : kConstants) std::printf("%d %s\n", constant.gpio, constant.name);
}

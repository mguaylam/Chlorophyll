#pragma once

// Pins of the Chlorophyll board, rev A. No ESP-IDF header here: the host tests compare this
// table with the PCB file. Reasons and datasheet references: docs/esp32-pins.md.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace chlorophyll::board {

// State of a pin from boot until the driver that owns it starts.
enum class Safe : std::uint8_t {
    kLeave,     // already set up by the chip: console and boot button
    kFloating,  // input and output off, no pull
    kInput,     // the board has its own pull resistor
    kPullDown,  // nothing is fitted on this net
    kLow,
    kHigh,
};

struct Pin {
    int gpio;
    std::string_view net;  // name in the schematic
    Safe safe;
};

// Power
inline constexpr int kVbatSense = 1;  // ADC1 channel 0, battery / 11
inline constexpr int kAccN = 2;       // low: power switch on ACC or ON
inline constexpr int kIgnN = 4;       // low: power switch on ON

// EV-CAN
inline constexpr int kCanRxd = 5;
inline constexpr int kCanTxd = 47;   // not among the pins that go low at power-up
inline constexpr int kCanRs = 7;     // high: the transceiver listens but cannot transmit
inline constexpr int kCanWakeN = 8;  // low during CAN traffic, long enough to wake the chip

// Modem
inline constexpr int kModemWakeN = 9;    // low 120 ms: message
inline constexpr int kModemPowerOn = 10;  // high: modem supply on
inline constexpr int kModemRi = 11;      // low 120 ms: message
inline constexpr int kModemDtr = 12;     // low: wakes the modem
inline constexpr int kModemReset = 13;   // high: pulls PERST# low
inline constexpr int kModemTx = 17;      // to the modem's RXD
inline constexpr int kModemRx = 18;      // from the modem's TXD
inline constexpr int kModemRts = 48;     // to the modem's CTS, low: it may send
inline constexpr int kModemCts = 16;     // from the modem's RTS, low: we may send

// 12 V activation output of 2011-2012 cars, not fitted
inline constexpr int kActivationOn = 14;
inline constexpr int kActivationStatus = 15;

// Navigation unit
inline constexpr int kUsbDn = 19;
inline constexpr int kUsbDp = 20;
inline constexpr int kVbusSense = 21;

// Service
inline constexpr int kBoot = 0;
inline constexpr int kLed = 38;  // high: on
inline constexpr int kConsoleTx = 43;
inline constexpr int kConsoleRx = 44;

// Applied in this order: the CAN driver is switched off before anything else.
inline constexpr std::array kPins{
    Pin{kCanRs, "CAN_RS", Safe::kHigh},
    Pin{kCanTxd, "CAN_TXD_MCU", Safe::kHigh},  // recessive
    Pin{kCanRxd, "CAN_RXD", Safe::kInput},
    Pin{kCanWakeN, "CAN_WAKE_N", Safe::kInput},
    Pin{kModemPowerOn, "MODEM_PWR_EN", Safe::kLow},
    Pin{kModemReset, "MODEM_RST", Safe::kLow},
    Pin{kModemTx, "MODEM_RXD_MCU", Safe::kFloating},  // must not feed a modem without supply
    Pin{kModemDtr, "MODEM_DTR", Safe::kFloating},     // same
    Pin{kModemRx, "MODEM_TXD_MCU", Safe::kFloating},
    Pin{kModemRts, "MODEM_CTS_MCU", Safe::kFloating},  // must not feed a modem without supply
    Pin{kModemCts, "MODEM_RTS_MCU", Safe::kFloating},
    Pin{kModemRi, "MODEM_RI", Safe::kInput},
    Pin{kModemWakeN, "MODEM_WAKE_N", Safe::kInput},
    Pin{kUsbDn, "USB_DN", Safe::kFloating},  // detaches the chip's own USB serial port
    Pin{kUsbDp, "USB_DP", Safe::kFloating},  // from the navigation unit
    Pin{kVbusSense, "VBUS_SENSE", Safe::kInput},
    Pin{kVbatSense, "VBAT_SENSE", Safe::kFloating},  // analog
    Pin{kAccN, "ACC_N", Safe::kInput},
    Pin{kIgnN, "IGN_N", Safe::kInput},
    Pin{kActivationOn, "HSD_IN", Safe::kPullDown},
    Pin{kActivationStatus, "HSD_STATUS", Safe::kPullDown},
    Pin{kLed, "LED_A", Safe::kLow},
    Pin{6, "EXP_IO6", Safe::kFloating},  // expansion header J9, nothing connected yet
    Pin{39, "EXP_IO39", Safe::kFloating},
    Pin{40, "EXP_IO40", Safe::kFloating},
    Pin{41, "EXP_IO41", Safe::kFloating},
    Pin{42, "EXP_IO42", Safe::kFloating},
    Pin{kBoot, "ESP_IO0", Safe::kLeave},
    Pin{kConsoleTx, "PROG_TX", Safe::kLeave},
    Pin{kConsoleRx, "PROG_RX", Safe::kLeave},
};

// All active low: one EXT1 "any low" group in deep sleep, without those that are already low. The modem's
// TXD is a third message bell: RI may stay quiet for data that arrives on an open connection. At 115,200
// bit/s at most, or the pulses are too short for the chip to know which pin woke it.
inline constexpr std::array kWakePins{kAccN, kIgnN, kCanWakeN, kModemRi, kModemWakeN, kModemRx};

namespace checks {

// ESP32-S3 datasheet v2.2, tables 2-1 and 3-1; WROOM-1 datasheet v1.8, table 3-1.
constexpr bool is_rtc(int gpio) { return gpio >= 0 && gpio <= 21; }
constexpr bool is_adc1(int gpio) { return gpio >= 1 && gpio <= 10; }
constexpr bool is_strapping(int gpio) { return gpio == 0 || gpio == 3 || gpio == 45 || gpio == 46; }
constexpr bool is_on_module(int gpio) {
    return (gpio >= 0 && gpio <= 21) || (gpio >= 35 && gpio <= 48);
}
constexpr bool is_used_by_psram(int gpio) { return gpio >= 35 && gpio <= 37; }

constexpr bool pins_are_usable() {
    for (const Pin& pin : kPins) {
        if (!is_on_module(pin.gpio) || is_used_by_psram(pin.gpio)) return false;
        if (is_strapping(pin.gpio) && pin.gpio != kBoot) return false;
    }
    return true;
}

constexpr bool pins_are_unique() {
    for (std::size_t i = 0; i < kPins.size(); ++i) {
        for (std::size_t j = i + 1; j < kPins.size(); ++j) {
            if (kPins[i].gpio == kPins[j].gpio || kPins[i].net == kPins[j].net) return false;
        }
    }
    return true;
}

constexpr bool wake_pins_work_in_deep_sleep() {
    for (int gpio : kWakePins) {
        if (!is_rtc(gpio)) return false;
    }
    return true;
}

static_assert(pins_are_usable());
static_assert(pins_are_unique());
static_assert(wake_pins_work_in_deep_sleep());
static_assert(is_rtc(kModemPowerOn), "must be held high in deep sleep");
static_assert(kCanTxd > 20, "GPIO1 to 20 go low for 60 us at power-up: that would transmit on the bus");
static_assert(is_adc1(kVbatSense), "ADC2 is shared with Wi-Fi");
static_assert(kUsbDn == 19 && kUsbDp == 20, "fixed by the chip");
static_assert(kPins.front().gpio == kCanRs, "the CAN driver goes off first");

}  // namespace checks
}  // namespace chlorophyll::board

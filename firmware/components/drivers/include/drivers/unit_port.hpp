#pragma once

#include "esp_err.h"

#include <cstdint>
#include <span>
#include <string_view>

// The serial ports that the navigation unit sees: two over USB, as with the factory TCU. Which one it talks to is not
// known, so both answer. In the emulator, one, on the second serial port of the chip.
namespace chlorophyll::unit_port {

inline constexpr int kPorts = 2;

esp_err_t start();

struct Received {
    int port = 0;
    std::size_t size = 0;
};
// Waits for bytes, a tenth of a second at most. From one task only.
Received read(std::span<std::uint8_t> buffer);

// False if the unit does not take them: unplugged, or stuck.
bool write(int port, std::string_view bytes);

// The unit dropped the line (DTR), or was unplugged, since the last call.
bool take_dropped(int port);

}  // namespace chlorophyll::unit_port

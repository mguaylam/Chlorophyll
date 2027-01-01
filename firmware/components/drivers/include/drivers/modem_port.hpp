#pragma once

#include "esp_err.h"

#include <cstddef>
#include <cstdint>
#include <span>

// The serial port of the modem. In the emulator, a Python script plays the modem at its other end.
namespace chlorophyll::modem_port {

// Drives the pins: only while the modem has its supply.
esp_err_t open();
void close();

// Neither of them waits. A write that does not fit is lost whole, as on a bad line.
std::size_t read(std::span<char> buffer);
bool write(const void* bytes, std::size_t size);

// Only for PPP. Otherwise the modem may always speak, and its own pin is ignored.
void flow_control(bool on);

void reset(bool active);  // PERST#, 150 to 460 ms

}  // namespace chlorophyll::modem_port

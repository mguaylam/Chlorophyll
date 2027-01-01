#pragma once

#include "core/settings.hpp"
#include "core/time.hpp"

#include "esp_err.h"

// The way to the Internet: a known Wi-Fi network. Cellular comes with the modem. In the emulator, which has
// no radio, a virtual network card takes its place.
namespace chlorophyll::network {

esp_err_t start(const Settings& settings);

// To be called every 10 ms: connects again after a loss.
void poll(Uptime now);

// An address was received. The clock is then set from the network by itself.
bool up();

// Before deep sleep.
void stop();

}  // namespace chlorophyll::network

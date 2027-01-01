#pragma once

#include "core/settings.hpp"
#include "core/time.hpp"

#include "esp_err.h"

#include <string>

// Wi-Fi: a known network, which leads to the Internet, and the TCU's own access point for the configuration page.
// Cellular comes with the modem. In the emulator, which has no radio, a virtual network card replaces both.
namespace chlorophyll::network {

// Once, before the rest. The radio stays off.
esp_err_t start();

// `settings` must outlive the network.
esp_err_t join(const Settings& settings);

esp_err_t open_access_point(const std::string& password);
void close_access_point();

// The configuration must not be offered to the other network, where anyone may be.
bool from_access_point(int socket);

// To be called every 10 ms: connects again after a loss.
void poll(Uptime now);

// An address was received from the known network. The clock is then set by itself.
bool up();

// Before deep sleep or a restart.
void stop();

}  // namespace chlorophyll::network

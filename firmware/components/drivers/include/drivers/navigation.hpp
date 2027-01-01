#pragma once

#include "core/settings.hpp"
#include "core/unit_modem.hpp"

#include "esp_err.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace chlorophyll {

// The navigation unit, on its USB cable: it finds the modem it expects, dials, and gets a network where the TCU is the
// only other computer. Design: docs/radio-gateway.md.
class Navigation {
public:
    Navigation();
    ~Navigation();

    esp_err_t start(const Settings& settings, std::string navi_id);

    // To be called often. Without a network or with too much data used today, every request is refused.
    void show(bool online, bool data_left);
    std::uint32_t take_bytes();  // exchanged with the internet since the last call
    std::optional<std::string> take_navi_id();  // a new one, to be kept

private:
    struct Parts;
    std::unique_ptr<Parts> parts_;
};

}  // namespace chlorophyll

#pragma once

#include "core/release.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace chlorophyll {

// What the configuration page shows.
struct PageStatus {
    std::string_view version;
    bool on_trial = false;  // this firmware is not kept yet
    bool configured = false;
    bool network = false;
    bool connected = false;  // to the broker
    bool ignition = false;
    std::optional<int> battery_mv{};
    std::string_view update_refusal{};  // empty: an update may start
    ReleaseStatus release{};
};

std::string to_json(const PageStatus& status);
std::string error_json(std::string_view error);

// Another web site open on the same phone could send requests to the TCU. It cannot ask for an address by number
// under its own name, nor add our header without a permission that the TCU never gives.
bool asked_by_number(std::string_view host);

}  // namespace chlorophyll

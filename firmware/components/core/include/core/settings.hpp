#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

namespace chlorophyll {

// What the owner enters once: how to reach the broker. Kept in flash as JSON.
struct Settings {
    std::string car_id;  // a random name, never the VIN
    std::string wifi_ssid;
    std::string wifi_password;  // empty: open network
    std::string broker_host;
    std::uint16_t broker_port = 8883;
    std::string broker_user;
    std::string broker_password;
    std::string broker_ca;  // certificate authority of the broker, PEM. Always TLS: there is no way around it
    std::string time_server = "pool.ntp.org";
    bool contacts_swapped = false;  // ACC and IGN, on a car wired the other way round

    bool operator==(const Settings&) const = default;
};

// The error is the name of the first field that cannot be right, or "json".
std::expected<Settings, std::string_view> parse_settings(std::string_view json);
std::string to_json(const Settings& settings);

}  // namespace chlorophyll

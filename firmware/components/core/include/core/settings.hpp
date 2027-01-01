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
    bool answer_car = true;  // the periodic frame of the factory box: without it, the car stores fault codes
    bool contacts_swapped = false;  // ACC and IGN, on a car wired the other way round

    bool operator==(const Settings&) const = default;
};

// The error is the name of the first field that cannot be right, or "json".
std::expected<Settings, std::string_view> parse_settings(std::string_view json);
std::string to_json(const Settings& settings);

// For the configuration page. Passwords never leave the TCU: it only says whether there is one.
std::string public_json(const Settings& settings);

// What the page sends back. A missing field does not change, with one exception: a password belongs to its
// network or its broker, and is forgotten with it. It must not be sent to another one.
std::expected<Settings, std::string_view> change_settings(const Settings& current, std::string_view json);

}  // namespace chlorophyll

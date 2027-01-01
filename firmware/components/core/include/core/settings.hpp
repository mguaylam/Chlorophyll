#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace chlorophyll {

struct WifiNetwork {
    std::string ssid;
    std::string password;  // empty: open network

    bool operator==(const WifiNetwork&) const = default;
};

// What the owner enters once: how to reach the broker. Kept in flash as JSON.
struct Settings {
    std::string car_id;  // a random name, never the VIN
    std::string access_password;  // of our own access point, chosen by the owner. Without settings, it is open
    std::vector<WifiNetwork> wifi;  // twenty at most, to bound the memory, the strongest one is used
    bool open_wifi = false;         // when none of ours works, try the open ones in range

    bool cellular = false;  // a modem with its SIM card is fitted
    std::string apn;        // of the carrier. Empty: the one of the SIM card
    std::string broker_host;
    std::uint16_t broker_port = 8883;
    std::string broker_user;
    std::string broker_password;
    std::string doorbell_user;  // may only read `cmd`. Kept by the modem, which rings while the car is parked. Empty: no doorbell
    std::string doorbell_password;
    std::string broker_ca;  // certificate authority of the broker, PEM. Always TLS: there is no way around it
    std::string time_server = "pool.ntp.org";
    bool answer_car = true;  // the periodic frame of the factory box: without it, the car stores fault codes
    bool contacts_swapped = false;  // ACC and IGN, on a car wired the other way round

    // Navigation unit. Off at first: how a real one behaves is not known yet.
    bool navigation = false;
    std::string vin;     // only for the unit, which asks for it
    std::string dcm_id;  // of the factory TCU, as registered with OpenCARWINGS
    std::string carwings_host;  // the OpenCARWINGS of the owner, always over HTTPS. Empty: no CARWINGS
    std::uint16_t carwings_port = 443;
    std::string carwings_key;
    std::string carwings_ca;  // PEM. Empty: the usual public authorities
    bool other_sites = false;
    int megabytes_per_day = 20;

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

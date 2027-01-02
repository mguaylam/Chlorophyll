#pragma once

#include "core/time.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace chlorophyll {

// EV-CAN of a 2015 Leaf, 500 kbit/s, 11-bit identifiers. Sources: docs/evcan-telemetry.md.
struct CanFrame {
    std::uint16_t id;
    std::uint8_t size;
    std::array<std::uint8_t, 8> data;

    bool operator==(const CanFrame&) const = default;
};

// Minutes to a full charge, for each kind of outlet. The car gives them even when it is not plugged in.
struct ChargeTimes {
    std::optional<int> at_100v;
    std::optional<int> at_200v;
    std::optional<int> at_200v_6kw;

    bool operator==(const ChargeTimes&) const = default;
};

// A missing value is unknown: never received since the car woke up, or marked invalid by the car.
struct CarState {
    std::optional<int> soc_permille{};
    std::optional<int> gids{};  // 1 GID = 80 Wh
    std::optional<int> soh_percent{};
    std::optional<bool> charging{};
    std::optional<bool> climate{};
    std::optional<bool> plugged{};
    std::optional<bool> quick_charging{};  // [TO CONFIRM: two public sources, never seen in a capture]
    std::optional<int> line_voltage{};     // 0, 100 or 200: the kind of outlet, not a measurement
    ChargeTimes minutes_to_full{};
    std::optional<bool> ready{};  // to drive
    std::optional<char> gear{};   // P, R, N or D, only while the car is on

    bool operator==(const CarState&) const = default;
};

// What the bus tells about the car. Listens only.
class Car {
public:
    void on_frame(const CanFrame& frame, Uptime now);

    bool awake(Uptime now) const;

    // Nothing heard for a second. Not the opposite of awake() just after a start: the TCU has to listen
    // for a second before it can say that the bus sleeps.
    bool asleep(Uptime now) const;

    // Frames are arriving, and the car said that its bus must stay awake.
    bool may_send(Uptime now) const;

    // Frames are arriving, and the car said that its bus must go to sleep.
    bool asks_for_sleep(Uptime now) const { return awake(now) && stay_awake_ == false; }

    const CarState& state() const { return state_; }

    // Uptime of the last frame that gave each value, to tell a new value from an old one.
    std::optional<Uptime> climate_seen() const { return climate_seen_; }
    std::optional<Uptime> charging_seen() const { return charging_seen_; }

    // State of charge and GIDs both known since the car woke up.
    bool battery_known() const { return state_.soc_permille && state_.gids; }

private:
    void decode(const CanFrame& frame, Uptime now);

    CarState state_;
    std::optional<Uptime> last_frame_;
    Uptime awake_since_{};
    std::optional<bool> stay_awake_;  // last order of the car, 0x50B
    std::optional<Uptime> climate_seen_;
    std::optional<Uptime> charging_seen_;
};

}  // namespace chlorophyll

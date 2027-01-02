#include "core/leaf.hpp"

#include <string_view>

namespace chlorophyll {
namespace {

// In 2015 captures, an awake bus is never quiet for more than about 50 ms.
constexpr Uptime kQuiet = 200ms;  // stop sending
constexpr Uptime kAsleep = 1s;    // the bus sleeps

// The first values after a wake-up are wrong. Valid GIDs came after 1.0 to 1.1 s in 2015 captures.
constexpr Uptime kSettling = 1100ms;

constexpr int kInvalid10Bits = 0x3FF;

constexpr int ten_bits(const CanFrame& frame) { return frame.data[0] << 2 | frame.data[1] >> 6; }

// Other values exist, for example with the climate on while driving: they mean unknown, not off.
std::optional<bool> climate(int first, int second) {
    if (first != 0x10) return std::nullopt;
    if (second == 0x4B || second == 0x71) return true;  // remote heating, cooling [TO MEASURE: OVMS only]
    if (second == 0x08) return false;                   // car off, climate off, in a 2015 capture
    return std::nullopt;
}

std::optional<int> up_to(int limit, int value) { return value <= limit ? std::optional(value) : std::nullopt; }

}  // namespace

bool Car::awake(Uptime now) const { return last_frame_ && !asleep(now); }

bool Car::asleep(Uptime now) const { return now - last_frame_.value_or(0ms) >= kAsleep; }

bool Car::may_send(Uptime now) const { return stay_awake_ == true && last_frame_ && now - *last_frame_ < kQuiet; }

void Car::on_frame(const CanFrame& frame, Uptime now) {
    if (!last_frame_ || asleep(now)) {
        *this = Car{};  // values from before the sleep are old
        awake_since_ = now;
    }
    last_frame_ = now;

    if (frame.id == 0x50B && frame.size >= 4) stay_awake_ = frame.data[3] >> 6 == 3;
    if (now - awake_since_ >= kSettling) decode(frame, now);
}

void Car::decode(const CanFrame& frame, Uptime now) {
    const auto& d = frame.data;
    switch (frame.id) {
        case 0x11A: {
            if (frame.size < 1) break;
            constexpr std::string_view kGears = "PRND";  // from 1. 0: car off, or lever between two positions
            const int lever = d[0] >> 4;
            state_.gear = lever >= 1 && lever <= 4 ? std::optional(kGears[lever - 1]) : std::nullopt;
            break;
        }
        case 0x50B:
            if (frame.size >= 3) state_.ready = (d[2] & 3) == 2;
            break;
        case 0x55B:
            if (frame.size < 2) break;
            state_.soc_permille = up_to(1000, ten_bits(frame));
            break;
        case 0x5BC:
            if (frame.size < 5) break;
            state_.gids = up_to(kInvalid10Bits - 1, ten_bits(frame));
            state_.soh_percent = up_to(100, d[4] >> 1);
            if (frame.size == 8) {
                const auto minutes = up_to(0x7FE, (d[6] << 8 | d[7]) & 0x1FFF);
                const int kind = (d[5] << 3 | d[6] >> 5) & 0x1F;
                if (kind == 5) state_.minutes_to_full.at_200v_6kw = minutes;
                if (kind == 8) state_.minutes_to_full.at_200v = minutes;
                if (kind == 11) state_.minutes_to_full.at_100v = minutes;
            }
            break;
        case 0x390: {
            if (frame.size < 6) break;
            const int status = d[5] >> 1 & 0x3F;  // 4 charging, 12 waiting for the timer, 2 finishing
            const int voltage = d[3] >> 3 & 3;    // 1 = 100 V, 2 = 200 V, 3 abnormal
            const bool cable = d[3] & 0x20;       // OVMS calls it the AC relay; also set while waiting for the timer
            // Status 4 alone also shows up before any current flows. In the 2015 captures, all at 120 V, the
            // battery only charges with a voltage too: docs/leaf-2015.md.
            const bool quick = d[4] & 0x40;
            state_.charging = (status == 4 && cable && voltage != 0) || quick;
            state_.quick_charging = quick;
            state_.line_voltage = voltage < 3 ? std::optional(voltage * 100) : std::nullopt;
            charging_seen_ = now;
            // 8 without cable nor voltage: a few seconds after the cable is pulled out, or the car switched off
            // without one. Status 0 comes in between, and says nothing.
            const bool plugged = cable || status == 2 || status == 12 || voltage != 0 || quick;
            state_.plugged = plugged ? std::optional(true) : status == 8 ? std::optional(false) : std::nullopt;
            break;
        }
        case 0x54B:
            if (frame.size < 2) break;
            state_.climate = climate(d[0], d[1]);
            if (state_.climate) climate_seen_ = now;
            break;
        default:
            break;
    }
}

}  // namespace chlorophyll

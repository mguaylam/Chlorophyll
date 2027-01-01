#include "core/presence.hpp"

namespace chlorophyll {
namespace {

constexpr Uptime kPeriod = 100ms;
constexpr std::uint8_t kCarOn = 0x46;
constexpr std::uint8_t kCarOff = 0x86;

// After a climate start, the factory box sent 16 times `46` before its usual `86` (Carwings capture).
constexpr Uptime kAfterRequest = 1650ms;

// Car off, not charging and not heating: in the captures, the bus falls asleep after about 10 s.
constexpr Uptime kLongestUnused = 10min;

}  // namespace

bool Presence::speaks(Uptime now, const Car& car, bool ignition) {
    const CarState& state = car.state();
    if (ignition || !car.awake(now) || state.charging == true || state.climate == true) used_at_ = now;
    return car.may_send(now) && now - used_at_ < kLongestUnused;
}

std::optional<TxFrame> Presence::poll(Uptime now, bool ignition) {
    if (last_sent_ && now - *last_sent_ < kPeriod) return std::nullopt;
    last_sent_ = now;
    const bool after_request = last_request_ && now - *last_request_ < kAfterRequest;
    return TxFrame({0x56E, 1, {ignition || after_request ? kCarOn : kCarOff}});
}

void Presence::on_command_frame(Uptime now, const CanFrame& frame) {
    if (frame.id != 0x56E) return;
    last_sent_ = now;
    if (frame.data[0] != kCarOn) last_request_ = now;  // `46` is no request
}

}  // namespace chlorophyll

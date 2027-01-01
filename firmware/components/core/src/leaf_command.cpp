#include "core/leaf_command.hpp"

#include <utility>

namespace chlorophyll {
namespace {

// 0x68C is the factory TCU's own wake-up frame. The other two imitate other modules: OVMS sends them
// to 2013-2015 cars, and they are known to work. They are only used if the car does not answer the first.
// On the one 2015 car where they were tried, the bus stayed silent after them, and only came up with the
// request itself: it is then sent without waiting for an answer.
constexpr CanFrame kWakeFrames[] = {{0x68C, 1, {}}, {0x679, 1, {}}, {0x5C0, 8, {}}};
constexpr int kWakeFrameCount = std::size(kWakeFrames);

constexpr Uptime kFallbackAfter = 1s;
constexpr Uptime kBlindAfter = 100ms;  // after the last wake-up frame, as OVMS does
constexpr Uptime kWakeTimeout = 3s;
constexpr Uptime kWakeLimit = 10s;  // even if the car hesitates between awake and asleep

constexpr int kRepeats = 24;
constexpr Uptime kPeriod = 100ms;
constexpr Uptime kEndDelay = 900ms;  // `46` ends a climate request, 1 s after the 23rd frame

constexpr Uptime kSilenceTimeout = 10s;   // for a car silent since its wake-up [TO MEASURE]
constexpr Uptime kConfirmTimeout = 30s;   // [TO MEASURE]
constexpr Uptime kRefreshTimeout = 10s;   // the car stays awake about 8 s

constexpr CanFrame request(std::uint8_t value) { return {0x56E, 1, {value}}; }
constexpr CanFrame kNoRequest = request(0x46);

constexpr CanFrame frame_of(Action action) {
    switch (action) {
        case Action::kClimateOn: return request(0x4E);
        case Action::kClimateOff: return request(0x56);
        case Action::kChargeStart: return request(0x66);
        case Action::kRefresh: break;    // waking the car is enough
        case Action::kConfigure: break;  // nothing to do with the car
    }
    std::unreachable();
}

}  // namespace

std::optional<TxFrame> LeafCommand::poll(Uptime now, const Car& car) {
    switch (progress_) {
        case Progress::kWaking: return wake(now, car);
        case Progress::kSending: return send(now, car);
        case Progress::kConfirming: return confirm(now, car);
        case Progress::kConfirmed:
        case Progress::kFailed: return std::nullopt;
    }
    std::unreachable();
}

std::optional<TxFrame> LeafCommand::wake(Uptime now, const Car& car) {
    if (now - start_ >= kWakeLimit) {
        fail(Reason::kNoAnswer);
        return std::nullopt;
    }
    if (car.may_send(now)) {
        enter(action_ == Action::kRefresh ? Progress::kConfirming : Progress::kSending, now);
        return poll(now, car);
    }
    if (!car.asleep(now)) {
        if (step_ == 0) phase_start_ = now;  // starting to listen, or the car falls asleep: wait
        return std::nullopt;
    }
    if (now - phase_start_ >= kWakeTimeout) {
        fail(Reason::kNoAnswer);
        return std::nullopt;
    }
    // A refresh has no request to send: it can only wait.
    if (step_ == kWakeFrameCount && action_ != Action::kRefresh && now - last_sent_ >= kBlindAfter) {
        blind_ = true;
        enter(Progress::kSending, now);
        return send(now, car);
    }
    if (step_ == kWakeFrameCount || (step_ == 1 && now - phase_start_ < kFallbackAfter)) return std::nullopt;
    last_sent_ = now;
    return TxFrame(kWakeFrames[step_++]);
}

std::optional<TxFrame> LeafCommand::send(Uptime now, const Car& car) {
    if (!may_send(now, car)) {
        wake_again(now);
        return std::nullopt;
    }
    if (step_ > 0 && now - last_sent_ < kPeriod) return std::nullopt;
    last_sent_ = now;
    if (++step_ == kRepeats) enter(Progress::kConfirming, now);
    return TxFrame(frame_of(action_));
}

// Blind, the car has not said yet that its bus stays awake. Its first answer ends that.
bool LeafCommand::may_send(Uptime now, const Car& car) {
    if (car.may_send(now)) blind_ = false;
    return car.may_send(now) || (blind_ && !car.asks_for_sleep(now));
}

std::optional<TxFrame> LeafCommand::confirm(Uptime now, const Car& car) {
    if (car.awake(now)) blind_ = false;  // it answered at last, and has the normal time to obey
    if (action_ == Action::kClimateOn && !end_sent_) {
        if (now - phase_start_ < kEndDelay) return std::nullopt;
        end_sent_ = true;
        if (may_send(now, car)) return TxFrame(kNoRequest);
    }
    if (shown_by(car)) {
        enter(Progress::kConfirmed, now);
    } else if (blind_ && now - phase_start_ >= kSilenceTimeout) {
        fail(Reason::kNoAnswer);
    } else if (now - phase_start_ >= (action_ == Action::kRefresh ? kRefreshTimeout : kConfirmTimeout)) {
        fail(Reason::kNotConfirmed);
    }
    return std::nullopt;
}

// Only values received after the last request count.
bool LeafCommand::shown_by(const Car& car) const {
    const auto is_new = [&](std::optional<Uptime> seen) { return seen && *seen > phase_start_; };
    switch (action_) {
        case Action::kClimateOn: return is_new(car.climate_seen()) && car.state().climate == true;
        case Action::kClimateOff: return is_new(car.climate_seen()) && car.state().climate == false;
        case Action::kChargeStart: return is_new(car.charging_seen()) && car.state().charging == true;
        case Action::kRefresh: return car.battery_known();
        case Action::kConfigure: return true;
    }
    std::unreachable();
}

// The car went to sleep in the middle, for example ten seconds after it was switched off.
void LeafCommand::wake_again(Uptime now) {
    if (retried_) return fail(Reason::kCarAsleep);
    retried_ = true;
    start_ = now;
    enter(Progress::kWaking, now);
}

void LeafCommand::enter(Progress progress, Uptime now) {
    progress_ = progress;
    phase_start_ = now;
    step_ = 0;
}

void LeafCommand::fail(Reason reason) {
    progress_ = Progress::kFailed;
    failure_ = reason;
}

}  // namespace chlorophyll

#include "core/parking.hpp"

#include <algorithm>

namespace chlorophyll {
namespace {

using namespace std::chrono;

// Every value here is a proposal, to be set after measurements on the car.
constexpr seconds kLongParking = days{7};
constexpr seconds kVeryLongParking = days{14};

constexpr seconds kCheckIn = 15min;
constexpr seconds kCheckInNoDoorbell = 30min;  // a modem that searches for a network uses a lot
constexpr seconds kCheckInSaving = 1h;
constexpr seconds kCheckInStored = 6h;
constexpr seconds kCheckInVeryLow = 24h;
constexpr seconds kShortest = 5s;

seconds interval(const Parked& parked, bool saving) {
    if (parked.battery >= Battery::kVeryLow) return kCheckInVeryLow;
    if (parked.unused_for >= kVeryLongParking) return kCheckInStored;
    const seconds usual = saving ? kCheckInSaving : parked.doorbell_ready ? kCheckIn : kCheckInNoDoorbell;
    if (parked.doorbell_ready) return usual;
    // An underground garage since the 12 V was connected: twice as long each time.
    return std::min(usual * (1 << std::min(parked.sleeps_without_time, 4)), kCheckInStored);
}

}  // namespace

std::optional<SleepPlan> rest_after_crashes(int crashes_in_a_row) {
    constexpr int kTries = 3;
    if (crashes_in_a_row < kTries) return std::nullopt;
    return SleepPlan{false, false, 1h};
}

SleepPlan plan_sleep(const Parked& parked) {
    const bool empty = parked.battery == Battery::kEmpty;
    if (empty && !parked.alert_waiting) return {false, false, std::nullopt};

    const bool saving = parked.battery != Battery::kGood || parked.unused_for >= kLongParking;
    seconds duration = interval(parked, saving);
    if (parked.planned_in && !empty) duration = std::min(duration, *parked.planned_in - kEarly);
    const bool modem_on = !saving && parked.doorbell_ready;
    return {modem_on, modem_on && parked.bell_allowed, std::max(duration, kShortest)};
}

}  // namespace chlorophyll

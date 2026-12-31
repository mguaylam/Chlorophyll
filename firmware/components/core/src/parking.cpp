#include "core/parking.hpp"

#include "core/rules.hpp"

#include <algorithm>

namespace chlorophyll {
namespace {

using namespace std::chrono;

// Every value here is a proposal, to be set after measurements on the car.
constexpr int kModemBackOnMv = kMinBatteryMv + 300;  // the voltage rises by itself once the load is gone
constexpr seconds kLongParking = days{7};
constexpr seconds kVeryLongParking = days{14};

constexpr seconds kCheckIn = 15min;
constexpr seconds kCheckInNoDoorbell = 30min;  // a modem that searches for a network uses a lot
constexpr seconds kCheckInSaving = 1h;
constexpr seconds kLongestCheckIn = 6h;
constexpr seconds kShortest = 5s;

seconds interval(const Parked& parked, bool saving) {
    seconds result = saving ? kCheckInSaving : parked.doorbell_ready ? kCheckIn : kCheckInNoDoorbell;
    if (saving && parked.unused_for >= kVeryLongParking) result = kLongestCheckIn;
    // An underground garage since the 12 V was connected: twice as long each time.
    if (!parked.doorbell_ready) result *= 1 << std::min(parked.sleeps_without_time, 4);
    return std::min(result, kLongestCheckIn);
}

}  // namespace

SleepPlan plan_sleep(const Parked& parked) {
    const int battery_limit = parked.was_saving ? kModemBackOnMv : kMinBatteryMv;
    const bool saving = parked.battery_mv.value_or(0) < battery_limit || parked.unused_for >= kLongParking;

    seconds duration = interval(parked, saving);
    if (parked.planned_in) duration = std::min(duration, *parked.planned_in - kEarly);
    const bool modem_on = !saving && parked.doorbell_ready;
    return {saving, modem_on, modem_on && parked.bell_allowed, std::max(duration, kShortest)};
}

}  // namespace chlorophyll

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
constexpr seconds kCheckInSavingLong = 6h;

constexpr seconds kShortest = 5s;

seconds interval(const Parked& parked, bool saving) {
    if (saving) return parked.now - parked.since >= kVeryLongParking ? kCheckInSavingLong : kCheckInSaving;
    return parked.doorbell_ready ? kCheckIn : kCheckInNoDoorbell;
}

}  // namespace

SleepPlan plan_sleep(const Parked& parked) {
    const int battery_limit = parked.was_saving ? kModemBackOnMv : kMinBatteryMv;
    const bool saving = parked.battery_mv.value_or(0) < battery_limit || parked.now - parked.since >= kLongParking;

    WallTime check_in = parked.now + interval(parked, saving);
    if (parked.planned_command) check_in = std::min(check_in, *parked.planned_command - kEarly);
    const bool modem_on = !saving && parked.doorbell_ready;
    return {saving, modem_on, modem_on && parked.bell_allowed, std::max(check_in, parked.now + kShortest)};
}

}  // namespace chlorophyll

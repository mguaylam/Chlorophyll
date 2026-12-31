#include "core/link.hpp"
#include "core/parking.hpp"
#include "core/service.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;
using std::chrono::days;

namespace {
const Parked kParked{.battery_mv = 12600, .doorbell_ready = true, .unused_for = 2h};
}  // namespace

TEST_CASE("cellular first, then Wi-Fi") {
    LinkSelector links(0ms);
    CHECK(links.poll(0ms, false, true) == Link::kNone);
    CHECK_FALSE(links.wifi_wanted());

    SUBCASE("cellular works: the Wi-Fi radio stays off") {
        CHECK(links.poll(10s, true, false) == Link::kCellular);
        CHECK(links.poll(10min, true, false) == Link::kCellular);
        CHECK_FALSE(links.wifi_wanted());
    }
    SUBCASE("no network at all") {
        CHECK(links.poll(1min, false, false) == Link::kNone);
        CHECK(links.wifi_wanted());
    }
    SUBCASE("cellular that comes and goes counts as not working") {
        int on_wifi = 0;
        for (Uptime t = 0ms; t < 1h; t += 1s) on_wifi += links.poll(t, t % 45s < 5s, true) == Link::kWifi;
        CHECK(on_wifi > 3500);
    }
    SUBCASE("a short failure after a good hour does not turn Wi-Fi on") {
        links.poll(10s, true, false);
        links.poll(1h, true, false);
        links.poll(1h + 44s, false, false);
        CHECK_FALSE(links.wifi_wanted());
        links.poll(1h + 45s, false, false);
        CHECK(links.wifi_wanted());
    }
    SUBCASE("Wi-Fi replaces cellular, until cellular is steady again") {
        CHECK(links.poll(1min, false, true) == Link::kWifi);
        CHECK(links.poll(2min, true, true) == Link::kWifi);
        CHECK(links.poll(3min, false, true) == Link::kWifi);  // it failed again
        CHECK(links.poll(4min, true, true) == Link::kWifi);
        CHECK(links.poll(6min - 1s, true, true) == Link::kWifi);
        CHECK(links.poll(6min, true, true) == Link::kCellular);
        CHECK_FALSE(links.wifi_wanted());
    }
    SUBCASE("Wi-Fi is lost while cellular works: no waiting") {
        CHECK(links.poll(1min, false, true) == Link::kWifi);
        CHECK(links.poll(61s, true, true) == Link::kWifi);
        CHECK(links.poll(62s, true, false) == Link::kCellular);
    }
}

TEST_CASE("parked with the doorbell ready") { CHECK(plan_sleep(kParked) == SleepPlan{false, true, true, 15min}); }

TEST_CASE("without a doorbell, the modem is cut and only check-ins remain") {
    Parked parked = kParked;
    parked.doorbell_ready = false;
    CHECK(plan_sleep(parked) == SleepPlan{false, false, false, 30min});
}

TEST_CASE("without network since the 12 V was connected, the TCU tries less and less often") {
    Parked parked = kParked;
    parked.sleeps_without_time = 3;
    CHECK(plan_sleep(parked).duration == 15min);  // the doorbell works: no need
    parked.doorbell_ready = false;
    CHECK(plan_sleep(parked).duration == 4h);
    parked.sleeps_without_time = 32;
    CHECK(plan_sleep(parked).duration == 6h);
    parked.sleeps_without_time = 1;
    parked.battery_mv = 11000;
    CHECK(plan_sleep(parked).duration == 2h);
}

TEST_CASE("a doorbell that rings too often is ignored until the next check-in") {
    Parked parked = kParked;
    parked.bell_allowed = false;
    CHECK(plan_sleep(parked) == SleepPlan{false, true, false, 15min});
}

TEST_CASE("a low 12 V battery or a long parking cuts the modem") {
    Parked parked = kParked;
    parked.battery_mv = 11999;
    CHECK(plan_sleep(parked) == SleepPlan{true, false, false, 1h});

    parked = kParked;
    parked.unused_for = days{7};
    CHECK(plan_sleep(parked) == SleepPlan{true, false, false, 1h});
    parked.unused_for = days{14};
    CHECK(plan_sleep(parked) == SleepPlan{true, false, false, 6h});
}

TEST_CASE("the modem comes back only once the battery has clearly recovered") {
    Parked parked = kParked;
    parked.was_saving = true;
    parked.battery_mv = 12100;
    CHECK_FALSE(plan_sleep(parked).modem_on);
    parked.battery_mv = 12299;
    CHECK_FALSE(plan_sleep(parked).modem_on);
    parked.battery_mv = 12300;
    CHECK(plan_sleep(parked).modem_on);
}

TEST_CASE("the TCU wakes up just before a planned command") {
    Parked parked = kParked;
    parked.planned_in = 10min;
    CHECK(plan_sleep(parked).duration == 9min);
    parked.planned_in = 10h;
    CHECK(plan_sleep(parked).duration == 15min);
    parked.planned_in = -1h;  // never a wake-up in the past
    CHECK(plan_sleep(parked).duration == 5s);
}

TEST_CASE("updates: on Wi-Fi, car off, nothing waiting, good battery") {
    const UpdateConditions good{true, false, false, 12600};
    CHECK(may_update(good));
    UpdateConditions c = good;
    c.on_wifi = false;
    CHECK_FALSE(may_update(c));
    c = good, c.car_on = true;
    CHECK_FALSE(may_update(c));
    c = good, c.command_waiting = true;
    CHECK_FALSE(may_update(c));
    c = good, c.battery_mv = 12199;
    CHECK_FALSE(may_update(c));
    c = good, c.battery_mv.reset();
    CHECK_FALSE(may_update(c));
}

TEST_CASE("ignition three times in 10 s opens the configuration") {
    ConfigurationGesture gesture(false);
    const auto on_off = [&](Uptime at) {
        const bool opened = gesture.on_ignition(true, at);
        gesture.on_ignition(false, at + 1s);
        return opened;
    };
    gesture.on_ignition(false, 0s);

    SUBCASE("fast enough, and once") {
        CHECK_FALSE(on_off(1s));
        CHECK_FALSE(on_off(4s));
        CHECK(on_off(8s));
        CHECK_FALSE(on_off(10s));
    }
    SUBCASE("too slow, then fast enough") {
        CHECK_FALSE(on_off(1s));
        CHECK_FALSE(on_off(8s));
        CHECK_FALSE(on_off(12s));
        CHECK(on_off(16s));
    }
    SUBCASE("exactly 10 s") {
        CHECK_FALSE(on_off(1s));
        CHECK_FALSE(on_off(4s));
        CHECK(on_off(11s));
    }
    SUBCASE("a little more") {
        CHECK_FALSE(on_off(1s));
        CHECK_FALSE(on_off(4s));
        CHECK_FALSE(on_off(11001ms));
    }
    SUBCASE("ignition left on counts once") {
        for (Uptime t = 1s; t < 9s; t += 1s) CHECK_FALSE(gesture.on_ignition(true, t));
    }
}

TEST_CASE("a TCU that starts with the ignition on counts it only if it was woken by it") {
    for (const bool woken : {true, false}) {
        ConfigurationGesture gesture(woken);
        CHECK_FALSE(gesture.on_ignition(true, 200ms));
        gesture.on_ignition(false, 1s);
        CHECK_FALSE(gesture.on_ignition(true, 2s));
        gesture.on_ignition(false, 3s);
        CHECK(gesture.on_ignition(true, 4s) == woken);
        gesture.on_ignition(false, 5s);
        CHECK(gesture.on_ignition(true, 6s) == !woken);
    }
}

TEST_CASE("bouncing contacts do not open the configuration") {
    ConfigurationGesture gesture(false);
    gesture.on_ignition(false, 0s);
    for (Uptime t = 1s; t < 1200ms; t += 20ms) {
        CHECK_FALSE(gesture.on_ignition(true, t));
        CHECK_FALSE(gesture.on_ignition(false, t + 10ms));
    }
}

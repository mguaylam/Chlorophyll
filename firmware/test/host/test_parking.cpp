#include "core/link.hpp"
#include "core/parking.hpp"
#include "core/service.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;
using std::chrono::days;

namespace {
const Parked kParked{.doorbell_ready = true, .unused_for = 2h};
}  // namespace

TEST_CASE("cellular first, then Wi-Fi") {
    LinkSelector links(0ms);
    CHECK(links.poll(0ms, false, true, true) == Link::kNone);
    CHECK_FALSE(links.wifi_wanted());

    SUBCASE("cellular works: the Wi-Fi radio stays off") {
        CHECK(links.poll(10s, true, false, true) == Link::kCellular);
        CHECK(links.poll(10min, true, false, true) == Link::kCellular);
        CHECK_FALSE(links.wifi_wanted());
    }
    SUBCASE("no network at all") {
        CHECK(links.poll(1min, false, false, true) == Link::kNone);
        CHECK(links.wifi_wanted());
    }
    SUBCASE("cellular that comes and goes counts as not working") {
        int on_wifi = 0;
        for (Uptime t = 0ms; t < 1h; t += 1s) on_wifi += links.poll(t, t % 45s < 5s, true, true) == Link::kWifi;
        CHECK(on_wifi > 3500);
    }
    SUBCASE("a short failure after a good hour does not turn Wi-Fi on") {
        links.poll(10s, true, false, true);
        links.poll(1h, true, false, true);
        links.poll(1h + 44s, false, false, true);
        CHECK_FALSE(links.wifi_wanted());
        links.poll(1h + 45s, false, false, true);
        CHECK(links.wifi_wanted());
    }
    SUBCASE("Wi-Fi replaces cellular, until cellular is steady again") {
        CHECK(links.poll(1min, false, true, true) == Link::kWifi);
        CHECK(links.poll(2min, true, true, true) == Link::kWifi);
        CHECK(links.poll(3min, false, true, true) == Link::kWifi);  // it failed again
        CHECK(links.poll(4min, true, true, true) == Link::kWifi);
        CHECK(links.poll(6min - 1s, true, true, true) == Link::kWifi);
        CHECK(links.poll(6min, true, true, true) == Link::kCellular);
        CHECK_FALSE(links.wifi_wanted());
    }
    SUBCASE("cellular has an address, but does not lead to the broker") {
        CHECK(links.poll(10s, true, true, false) == Link::kCellular);
        CHECK(links.poll(69s, true, true, false) == Link::kCellular);
        CHECK_FALSE(links.wifi_wanted());
        CHECK(links.poll(70s, true, false, false) != Link::kWifi);  // the radio only starts
        CHECK(links.wifi_wanted());
        CHECK(links.poll(75s, true, true, false) == Link::kWifi);
        CHECK(links.poll(30min, true, true, true) == Link::kWifi);
        CHECK(links.poll(32min, true, true, true) == Link::kWifi);
        CHECK(links.poll(35min, true, true, true) == Link::kCellular);  // another try
    }
    SUBCASE("neither does the Wi-Fi: cellular again as soon as it is gone") {
        links.poll(10s, true, false, false);
        links.poll(70s, true, true, false);
        CHECK(links.poll(71s, true, true, false) == Link::kWifi);
        CHECK(links.poll(72s, true, false, false) == Link::kCellular);
    }
    SUBCASE("Wi-Fi is lost while cellular works: no waiting") {
        CHECK(links.poll(1min, false, true, true) == Link::kWifi);
        CHECK(links.poll(61s, true, true, true) == Link::kWifi);
        CHECK(links.poll(62s, true, false, true) == Link::kCellular);
    }
}

TEST_CASE("parked with the doorbell ready") { CHECK(plan_sleep(kParked) == SleepPlan{true, true, 15min}); }

TEST_CASE("without a doorbell, the modem is cut and only check-ins remain") {
    Parked parked = kParked;
    parked.doorbell_ready = false;
    CHECK(plan_sleep(parked) == SleepPlan{false, false, 30min});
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
    parked.battery = Battery::kLow;
    CHECK(plan_sleep(parked).duration == 2h);
}

TEST_CASE("a doorbell that rings too often is ignored until the next check-in") {
    Parked parked = kParked;
    parked.bell_allowed = false;
    CHECK(plan_sleep(parked) == SleepPlan{true, false, 15min});
}

TEST_CASE("the lower the 12 V battery, the less the TCU does") {
    Parked parked = kParked;
    parked.battery = Battery::kLow;
    CHECK(plan_sleep(parked) == SleepPlan{false, false, 1h});
    parked.battery = Battery::kVeryLow;
    CHECK(plan_sleep(parked) == SleepPlan{false, false, 24h});
    parked.battery = Battery::kEmpty;
    parked.planned_in = 1h;
    CHECK(plan_sleep(parked) == SleepPlan{false, false, std::nullopt});  // only the car wakes it up
    parked.alert_waiting = true;
    CHECK(plan_sleep(parked) == SleepPlan{false, false, 24h});  // to tell the owner, not for the command
}

TEST_CASE("a stored car is still watched, less often") {
    Parked parked = kParked;
    parked.unused_for = days{7} - 1s;
    CHECK(plan_sleep(parked).modem_on);
    parked.unused_for = days{7};
    CHECK(plan_sleep(parked) == SleepPlan{false, false, 1h});
    parked.unused_for = days{14};
    CHECK(plan_sleep(parked) == SleepPlan{false, false, 6h});
    parked.unused_for = days{300};
    CHECK(plan_sleep(parked) == SleepPlan{false, false, 6h});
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

TEST_CASE("the configuration opens by itself only when it is needed") {
    ConfigurationWindow window(true);
    const auto run = [&](Uptime from, Uptime to, bool configured, bool ignition, bool connected) {
        for (Uptime t = from; t <= to; t += 1s) window.poll(t, configured, ignition, connected);
        return window.is_open(to);
    };

    SUBCASE("first start, not configured: ten minutes, then with the car on") {
        CHECK(run(0s, 10min - 1s, false, false, false));
        CHECK_FALSE(run(10min, 1h, false, false, false));
        CHECK(run(1h, 1h + 1s, false, true, false));
    }
    SUBCASE("configured: closed, car on or off") {
        CHECK_FALSE(run(0s, 1h, true, false, false));
        CHECK_FALSE(run(1h, 2h, true, true, true));
    }
    SUBCASE("car on without network: after ten minutes, until ten minutes after") {
        run(0s, 1h, true, false, false);  // parked without network: that does not count
        CHECK_FALSE(run(1h, 1h + 9min, true, true, false));
        CHECK(run(1h + 9min, 1h + 11min, true, true, false));
        CHECK(run(1h + 11min, 1h + 20min, true, true, true));
        CHECK_FALSE(run(1h + 20min, 1h + 22min, true, true, true));
    }
    SUBCASE("on request") {
        window.request(1h);
        CHECK(window.is_open(1h + 10min - 1s));
        CHECK_FALSE(window.is_open(1h + 10min));
    }
}

TEST_CASE("waking up from deep sleep is not a first start") {
    ConfigurationWindow window(false);
    window.poll(0s, false, false, false);
    CHECK_FALSE(window.is_open(1s));
}

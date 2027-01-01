// From the command of the user to the confirmation by the car, in a simulated world.

#include "simulation.hpp"

#include <doctest/doctest.h>

#include <algorithm>

using namespace chlorophyll;
using namespace chlorophyll::sim;

namespace {

using Statuses = std::vector<std::string>;

// A car parked for a while, the TCU in deep sleep.
struct ParkedCar : World {
    ParkedCar() { settle(); }

    void settle() {
        REQUIRE(run_until([&] { return asleep(); }, 20min));
        run(1s);
    }
    bool answered(std::size_t results, Uptime limit = 2min) {
        return run_until([&] { return broker.results.size() >= results; }, limit);
    }
};

}  // namespace

TEST_CASE_FIXTURE(ParkedCar, "climate_on, from a sleeping car to the confirmation") {
    const Uptime asked = now();
    broker.publish_command(command("climate_on"));

    REQUIRE(answered(3));
    CHECK(broker.statuses() == Statuses{"received", "sent", "confirmed"});
    CHECK(car.heating());
    CHECK(now() - asked < 20s);
    CHECK(car.requests_received == 24);
    run(1s);
    REQUIRE_FALSE(broker.states.empty());
    CHECK(broker.states.back().contains(R"("soc":53.4,"gids":118,"soh":82)"));
    CHECK(broker.states.back().contains(R"("climate":true)"));

    settle();  // the car stops heating by itself after 15 min
    CHECK(broker.states.back().contains(R"("climate":false)"));
    CHECK(car.requests_received == 24);
    CHECK(car.mistakes.empty());
}

TEST_CASE_FIXTURE(ParkedCar, "a parked night: many check-ins, not one frame to the car") {
    run(10h);
    CHECK(car.frames_received == 0);
    CHECK_FALSE(car.awake());
    CHECK(broker.results.empty());
    CHECK(wake_ups >= 38);
    CHECK(wake_ups <= 42);  // one every 15 min
}

TEST_CASE_FIXTURE(ParkedCar, "a lost bell only costs the wait until the next check-in") {
    bells_work = false;
    broker.publish_command(command("climate_on", 20min));
    REQUIRE(answered(3, 16min));
    CHECK(broker.statuses().back() == "confirmed");
}

TEST_CASE_FIXTURE(ParkedCar, "without cellular, the command comes over Wi-Fi") {
    cellular = false;
    wifi = true;
    broker.publish_command(command("climate_on", 1h));
    REQUIRE(answered(3, 40min));
    CHECK(broker.statuses().back() == "confirmed");
    CHECK(last_link == Link::kWifi);
}

TEST_CASE_FIXTURE(ParkedCar, "an old command does not start the heater when the network comes back") {
    cellular = false;
    broker.publish_command(command("climate_on", 10min));
    run(2h);
    cellular = true;
    REQUIRE(answered(2, 1h));
    CHECK(broker.statuses() == Statuses{"received", "expired"});
    CHECK(car.frames_received == 0);
}

TEST_CASE_FIXTURE(ParkedCar, "a planned command runs on time, even if the network is gone by then") {
    broker.publish_command(R"({"action":"climate_on","not_before":"2026-12-29T22:45:00Z",)"
                           R"("expires_at":"2026-12-29T23:00:00Z"})");
    REQUIRE(answered(1));
    settle();
    CHECK(car.frames_received == 0);
    cellular = false;

    REQUIRE(run_until([&] { return car.heating(); }, 5h));
    CHECK(time() >= *parse_time("2026-12-29T22:45:00Z"));
    CHECK(time() < *parse_time("2026-12-29T22:46:00Z"));
}

TEST_CASE_FIXTURE(ParkedCar, "several commands run one after the other") {
    broker.publish_command(command("climate_on"));
    broker.publish_command(command("charge_start"));
    broker.publish_command(command("climate_off"));
    REQUIRE(answered(9, 3min));
    CHECK(std::ranges::count(broker.statuses(), "confirmed") == 3);
    CHECK_FALSE(car.heating());
    CHECK(car.charging());
    CHECK(car.mistakes.empty());
}

TEST_CASE_FIXTURE(ParkedCar, "a refresh reads the car without any request") {
    broker.publish_command(command("refresh"));
    REQUIRE(answered(3));
    CHECK(broker.statuses().back() == "confirmed");
    CHECK(car.requests_received == 0);
    run(2s);
    CHECK_FALSE(broker.states.empty());
}

TEST_CASE_FIXTURE(ParkedCar, "a car that does not react is reported as such") {
    SUBCASE("it wakes up but ignores the request") {
        car.obeys = false;
        broker.publish_command(command("climate_on"));
        REQUIRE(answered(3));
        CHECK(broker.results.back().contains(R"("status":"failed","reason":"not_confirmed")"));
    }
    SUBCASE("it does not wake up") {
        car.wakes_up_with_fallback = false;
        broker.publish_command(command("climate_on"));
        REQUIRE(answered(3));
        CHECK(broker.results.back().contains(R"("status":"failed","reason":"no_answer")"));
        CHECK(car.frames_received == 3 + 24 + 1);
        CHECK(car.mistakes.empty());
    }
}

TEST_CASE_FIXTURE(ParkedCar, "refused without touching the car") {
    SUBCASE("low 12 V battery") { battery_mv = 11799; }
    SUBCASE("car on") { set_ignition(true), run(30s); }
    broker.publish_command(command("climate_on", 2h));
    REQUIRE(answered(2, 70min));
    CHECK(broker.statuses().back() == "rejected");
    CHECK(car.requests_received == 0);
}

TEST_CASE_FIXTURE(ParkedCar, "switching the car on stops a command at once") {
    broker.publish_command(command("climate_on"));
    REQUIRE(run_until([&] { return car.requests_received == 10; }, 1min));
    set_ignition(true);
    REQUIRE(answered(2));
    CHECK(broker.results.back().contains(R"("reason":"car_on")"));
    CHECK(car.requests_received == 10);
}

TEST_CASE_FIXTURE(ParkedCar, "with the car on, the state is published but nothing is asked") {
    set_ignition(true);
    run(10min);
    CHECK_FALSE(asleep());
    CHECK(broker.states.size() == 1);  // nothing changed since
    CHECK(car.requests_received == 0);
    set_ignition(false);
    settle();
}

TEST_CASE_FIXTURE(ParkedCar, "a flood of commands cannot keep the car awake") {
    for (int i = 0; i < 24; ++i) {  // one hour
        broker.publish_command(command("refresh"));
        run(150s);
    }
    CHECK(std::ranges::count(broker.statuses(), "confirmed") <= 8);  // 6, then one every 30 min
}

TEST_CASE_FIXTURE(ParkedCar, "a flood of rings cannot keep the TCU awake") {
    const int before = wake_ups;
    for (int i = 0; i < 120; ++i) {  // two hours
        broker.publish_command("nonsense");
        run(1min);
    }
    // Six at once, one every 30 min, the check-ins, and the ring that is one too many after each of them.
    CHECK(wake_ups - before <= 6 + 4 + 2 * 8);
    CHECK(car.frames_received == 0);
}

TEST_CASE("power lost at any moment: the command runs at most once, and its end is always reported") {
    for (Uptime cut = 0ms; cut < 16s; cut += 70ms) {
        CAPTURE(cut.count());
        ParkedCar world;
        world.broker.publish_command(world.command("climate_on"));
        world.run(cut);
        world.cut_power();
        world.run(2min);

        // The end may be reported twice, but always the same.
        std::vector<std::string> ends;
        for (const std::string& result : world.broker.results) {
            if (result.contains("confirmed") || result.contains("failed")) ends.push_back(result);
        }
        CHECK_FALSE(ends.empty());
        CHECK(std::ranges::count(ends, ends.front()) == std::ssize(ends));
        CHECK(world.car.requests_received <= 25);
        CHECK(world.car.mistakes.empty());
        CHECK(world.broker.waiting().empty());
    }
}

TEST_CASE_FIXTURE(ParkedCar, "a planned command that runs without network is reported when the network returns") {
    broker.publish_command(R"({"action":"climate_on","not_before":"2026-12-29T20:00:00Z",)"
                           R"("expires_at":"2026-12-29T20:15:00Z"})");
    REQUIRE(answered(1));
    settle();
    cellular = false;
    REQUIRE(run_until([&] { return car.heating(); }, 2h));
    run(1h);
    CHECK(broker.results.size() == 1);
    cellular = true;
    run(1h);
    CHECK(broker.statuses().back() == "confirmed");
    CHECK(broker.states.back().contains(R"("climate":false)"));
}

TEST_CASE_FIXTURE(ParkedCar, "a planned command survives a power cut, even if the network is slow to return") {
    broker.publish_command(R"({"action":"climate_on","not_before":"2026-12-29T22:45:00Z",)"
                           R"("expires_at":"2026-12-29T23:00:00Z"})");
    REQUIRE(answered(1));
    settle();
    SUBCASE("slow modem") { modem_starts = 60s; }
    SUBCASE("Wi-Fi only") { cellular = false, wifi = true; }
    SUBCASE("no network for an hour") {
        cellular = false;
        cut_power();
        run(1h);
        cellular = true;
    }
    cut_power();
    REQUIRE(run_until([&] { return car.heating(); }, 5h));
    CHECK(time() < *parse_time("2026-12-29T22:46:00Z"));
}

TEST_CASE_FIXTURE(ParkedCar, "a connection that comes and goes does not keep the TCU awake") {
    unstable = 3s;
    awake_for = 0s;
    run(4h);
    CHECK(awake_for <= 16 * 3min + 1min);  // 3 min at most every 15 min
    CHECK(car.frames_received == 0);
}

TEST_CASE_FIXTURE(ParkedCar, "refused commands do not keep the TCU awake") {
    battery_mv = 11500;
    awake_for = 0s;
    for (Uptime t = 0s; t < 4h; t += 4s) {
        broker.publish_command(command("climate_on"));
        run(4s);
    }
    CHECK(awake_for <= 6 * 3min);  // the modem is cut, and the TCU sleeps until the car is used
    CHECK(car.frames_received == 0);
}

TEST_CASE_FIXTURE(World, "12 V connected in an underground garage: the TCU tries less and less often") {
    cellular = false;
    awake_for = 0s;
    run(24h);
    CHECK(wake_ups <= 9);
    CHECK(awake_for <= 9 * 91s);
    cellular = true;
    REQUIRE(run_until([&] { return plan && plan->bell_on; }, 7h));
}

TEST_CASE_FIXTURE(ParkedCar, "a flash that stops working: nothing is acknowledged, nothing runs") {
    flash_works = false;
    broker.publish_command(command("climate_on", 1h));
    run(20min);
    CHECK(car.frames_received == 0);
    CHECK(broker.waiting().size() == 1);
    CHECK(awake_for < 10min);
    flash_works = true;
    REQUIRE(answered(3, 16min));
    CHECK(broker.statuses().back() == "confirmed");
}

TEST_CASE_FIXTURE(ParkedCar, "a car stored all winter: the owner is told, then the TCU leaves the battery alone") {
    run(24h * 20);  // still watched after 20 days, every 6 h
    CHECK(broker.alerts.empty());
    const int before = wake_ups;
    run(24h);
    CHECK(wake_ups - before == 4);

    battery_mv = 11750;
    run(24h);
    REQUIRE(broker.alerts.size() == 1);
    CHECK(broker.alerts[0].contains("battery_12v_low"));

    battery_mv = 11550;
    run(24h * 2);
    REQUIRE(broker.alerts.size() == 2);
    CHECK(broker.alerts[1].contains("battery_12v_empty"));
    const int stopped = wake_ups;
    run(24h * 5);
    CHECK(wake_ups == stopped);
    CHECK(car.frames_received == 0);

    set_ignition(true);  // the owner is back, the car charges the battery
    battery_mv = 14000;
    run(1min);
    set_ignition(false);
    settle();
    CHECK(plan->bell_on);
}

TEST_CASE_FIXTURE(ParkedCar, "no network when the battery gets empty: the owner is told the next day") {
    cellular = false;
    battery_mv = 11550;
    run(2h);
    CHECK(broker.alerts.empty());
    cellular = true;
    run(25h);
    REQUIRE(broker.alerts.size() == 1);
    CHECK(broker.alerts[0].contains("battery_12v_empty"));
    const int stopped = wake_ups;
    run(24h * 5);
    CHECK(wake_ups == stopped);
}

TEST_CASE_FIXTURE(ParkedCar, "the owner sees the voltage of a stored car, at each check-in") {
    run(24h * 15);
    broker.batteries.clear();
    battery_mv = 12300;
    awake_for = 0s;
    run(24h);
    CHECK(broker.batteries.size() == 4);  // every 6 h
    CHECK(broker.batteries.back().contains(R"("battery_12v":12.3)"));
    CHECK(awake_for < 4 * 40s);
    CHECK(car.frames_received == 0);
}

TEST_CASE_FIXTURE(ParkedCar, "a car that only comes up with the request itself") {
    car.wakes_up_with_fallback = false;
    car.wakes_up_with_request = true;
    broker.publish_command(command("climate_on"));
    REQUIRE(answered(3));
    CHECK(broker.statuses() == Statuses{"received", "sent", "confirmed"});
    CHECK(car.mistakes.empty());
}

TEST_CASE_FIXTURE(ParkedCar, "the car hears its telematics box as long as it wants to, and not longer") {
    set_ignition(true);
    run(5min);
    REQUIRE(car.presence.size() > 2900);  // every 100 ms
    CHECK(car.presence.size() <= 3001);
    CHECK(car.presence.back().second == 0x46);
    for (std::size_t i = 1; i < car.presence.size(); ++i) {
        CHECK(car.presence[i].first - car.presence[i - 1].first == 100ms);
    }

    const Uptime off = now();
    set_ignition(false);
    settle();
    CHECK(car.presence.back().second == 0x86);
    CHECK(car.presence.back().first - off <= 10100ms);  // the car asks for sleep after 10 s
    CHECK(car.presence.back().first - off >= 9900ms);
    CHECK(car.mistakes.empty());

    const int frames = car.frames_received;
    run(10h);
    CHECK(car.frames_received == frames);
    CHECK_FALSE(car.awake());
}

TEST_CASE_FIXTURE(ParkedCar, "after a request, the box answers as the factory one did") {
    broker.publish_command(command("climate_on"));
    REQUIRE(answered(3));
    run(3s);
    REQUIRE(car.presence.size() > 20);
    for (int i = 0; i < 16; ++i) CHECK(car.presence[i].second == 0x46);
    CHECK(car.presence[16].second == 0x86);
    CHECK(car.heating());
    settle();
    CHECK(car.mistakes.empty());
}

TEST_CASE_FIXTURE(ParkedCar, "even a car that our own frames keep awake falls asleep") {
    car.kept_awake_by_any_frame = true;
    set_ignition(true);
    run(1min);
    set_ignition(false);
    run(11min);
    CHECK_FALSE(car.awake());
    const int frames = car.frames_received;
    run(10h);
    CHECK(car.frames_received == frames);
}

TEST_CASE_FIXTURE(ParkedCar, "the answer to the car can be turned off") {
    answer_car = false;
    set_ignition(true);
    run(5min);
    set_ignition(false);
    settle();
    CHECK(car.frames_received == 0);
}

TEST_CASE_FIXTURE(ParkedCar, "a tired 12 V battery silences the answer, unless the car is on") {
    battery_mv = 11700;
    run(2h);
    car.switch_on(true, now());  // awake, without the ignition
    run(1min);
    CHECK(car.presence.empty());
    set_ignition(true);
    run(1s);
    CHECK_FALSE(car.presence.empty());
}

TEST_CASE_FIXTURE(ParkedCar, "the TCU stays awake for the navigation unit, but not until the 12 V battery is empty") {
    unit_on = true;
    REQUIRE(run_until([&] { return !asleep(); }, 20min));
    run(3h);
    CHECK_FALSE(asleep());
    SUBCASE("the unit goes off") { unit_on = false; }
    SUBCASE("the battery gets low") { battery_mv = 11700; }
    CHECK(run_until([&] { return asleep(); }, 2h));
}

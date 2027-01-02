#include "core/tcu.hpp"

#include <doctest/doctest.h>

#include <map>
#include <vector>

using namespace chlorophyll;

namespace {

const WallTime kStart = *parse_time("2026-12-29T19:00:00Z");
constexpr CanFrame kKeepAwake{0x50B, 7, {0, 0, 0, 0xC0}};
constexpr CanFrame kSoc{0x55B, 8, {0x85, 0x80}};
constexpr CanFrame kGids{0x5BC, 8, {0x1D, 0x80, 0, 0, 82 << 1}};
constexpr CanFrame kCharging{0x390, 8, {0, 0, 0, 0x28, 0, 4 << 1}};
constexpr CanFrame kNotCharging{0x390, 8, {0, 0, 0, 0, 0, 12 << 1}};

struct Desk : Outside {
    std::vector<std::string> results, states, alerts, batteries;
    std::string flash;
    bool flash_works = true;
    bool may_transmit = true;
    int transmitted = 0;

    Memory memory;
    Tcu tcu{*this, memory, ""};
    Tcu::Inputs inputs{0ms, kStart, 12600, false, true};

    bool broker_acknowledges = true;
    int last_number = 0, acknowledged = 0;
    std::map<Topic, int> number_of;  // the last one of each topic

    std::optional<int> publish(Topic topic, const std::string& message) override {
        switch (topic) {
            case Topic::kResult: results.push_back(message); break;
            case Topic::kState: states.push_back(message); break;
            case Topic::kAlert: alerts.push_back(message); break;
            case Topic::kBattery: batteries.push_back(message); break;
        }
        return number_of[topic] = ++last_number;
    }
    bool save_queue(std::string_view json) override {
        if (flash_works) flash = json;
        return flash_works;
    }
    void allow_transmit(bool allowed) override { may_transmit = allowed; }
    void transmit(const TxFrame&) override { ++transmitted; }

    void run(Uptime duration, std::initializer_list<CanFrame> every_100_ms = {}) {
        for (const Uptime end = inputs.now + duration; inputs.now < end;) {
            inputs.now += 10ms;
            if (inputs.now.count() % 100 == 0) {
                for (const CanFrame& frame : every_100_ms) tcu.on_frame(frame, inputs.now);
            }
            tcu.poll(inputs);
            while (broker_acknowledges && acknowledged < last_number) tcu.on_published(++acknowledged);
        }
    }
    bool send(std::string_view action) {
        return tcu.on_command(R"({"action":")" + std::string(action) + R"(","expires_at":"2026-12-29T20:00:00Z"})",
                              inputs.time);
    }
};

}  // namespace

TEST_CASE_FIXTURE(Desk, "a command that cannot be stored is left to the broker") {
    flash_works = false;
    CHECK_FALSE(send("climate_on"));
    CHECK(results.empty());
    run(1s);
    CHECK(transmitted == 0);

    flash_works = true;
    CHECK(send("climate_on"));
    run(10ms);
    CHECK(results.size() == 1);
}

TEST_CASE_FIXTURE(Desk, "a bad message is refused and acknowledged, so that it does not come back forever") {
    CHECK(tcu.on_command("nonsense", kStart));
    run(10ms);
    CHECK(results.back().contains("bad_message"));
    CHECK(flash.empty());
}

TEST_CASE_FIXTURE(Desk, "a ninth command is refused") {
    inputs.time.reset();
    for (int i = 0; i < 9; ++i) {
        CHECK(tcu.on_command(R"({"id":")" + std::to_string(i) +
                                 R"(","action":"refresh","expires_at":"2026-12-29T20:00:00Z"})", {}));
    }
    run(10ms);
    CHECK(results.back() == R"({"v":1,"id":"8","status":"rejected","reason":"queue_full"})");
}

TEST_CASE_FIXTURE(Desk, "the transceiver may transmit only while a command runs") {
    CHECK_FALSE(may_transmit);
    send("climate_on");
    run(10ms);
    CHECK(may_transmit);
    run(15s);  // no car answers
    CHECK(results.back().contains("no_answer"));
    CHECK_FALSE(may_transmit);
}

TEST_CASE_FIXTURE(Desk, "a command waits for the time to be known") {
    inputs.time.reset();
    send("climate_on");
    run(20s);
    CHECK(results.size() == 1);
    CHECK_FALSE(tcu.may_sleep(inputs));

    SUBCASE("it comes") {
        inputs.time = kStart;
        run(1s);
        CHECK(transmitted > 0);
    }
    SUBCASE("it does not: refused") {
        run(11s);
        CHECK(results.back().contains("clock_not_set"));
        CHECK(transmitted == 0);
    }
}

TEST_CASE_FIXTURE(Desk, "the state is published at once when something is switched, else every minute") {
    run(2s, {kKeepAwake, kSoc, kGids, kNotCharging});
    CHECK(states.empty());  // the car may not have sent everything yet
    run(500ms, {kKeepAwake, kSoc, kGids, kNotCharging});
    CHECK(states.size() == 1);
    run(1s, {kKeepAwake, kSoc, kGids, kCharging});
    CHECK(states.size() == 2);
    run(30s, {kKeepAwake, {0x55B, 8, {0x86, 0x00}}, kGids, kCharging});
    CHECK(states.size() == 2);
    run(31s, {kKeepAwake, {0x55B, 8, {0x86, 0x00}}, kGids, kCharging});
    CHECK(states.size() == 3);
    run(10min, {kKeepAwake, {0x55B, 8, {0x86, 0x00}}, kGids, kCharging});
    CHECK(states.size() == 3);
}

TEST_CASE_FIXTURE(Desk, "sleep: soon with the broker, later without, never with the car on") {
    run(4900ms);
    CHECK_FALSE(tcu.may_sleep(inputs));
    run(200ms);
    CHECK(tcu.may_sleep(inputs));

    inputs.connected = false;
    run(80s);
    CHECK_FALSE(tcu.may_sleep(inputs));
    run(11s);
    CHECK(tcu.may_sleep(inputs));
    inputs.connected = true;  // just connected: the broker needs a moment
    run(1s);
    CHECK_FALSE(tcu.may_sleep(inputs));

    inputs.ignition = true;
    run(1h);
    CHECK_FALSE(tcu.may_sleep(inputs));
}

TEST_CASE_FIXTURE(Desk, "a weak battery must recover clearly before the modem stays on again") {
    const auto modem_on = [&](int mv) {
        inputs.battery_mv = mv;
        run(3s);
        return tcu.plan_sleep(inputs, true).modem_on;
    };
    CHECK(modem_on(12600));
    CHECK_FALSE(modem_on(11900));
    CHECK_FALSE(modem_on(12200));
    CHECK(modem_on(12300));
    CHECK_FALSE(tcu.plan_sleep(inputs, false).modem_on);  // no network: nothing to do with the battery
    CHECK(modem_on(12100));
    inputs.time.reset();  // the battery is protected without the time too
    CHECK_FALSE(modem_on(11900));
}

TEST_CASE_FIXTURE(Desk, "a short dip is not an empty battery") {
    run(3s);
    inputs.battery_mv = 11000;
    run(1900ms);
    inputs.battery_mv = 12600;
    run(100ms);
    inputs.battery_mv = 11000;
    run(1900ms);
    CHECK(tcu.plan_sleep(inputs, true).modem_on);
    CHECK(alerts.empty());
}

TEST_CASE_FIXTURE(Desk, "the owner is told once per level, and the message is kept until the broker has it") {
    inputs.battery_mv = 11900;
    run(3s);
    CHECK(alerts.empty());
    broker_acknowledges = false;
    inputs.battery_mv = 11700;
    run(1min);
    REQUIRE(alerts.size() == 1);
    CHECK(alerts[0].contains(R"("type":"battery_12v_low")"));
    CHECK_FALSE(tcu.may_sleep(inputs));

    Tcu next(*this, memory, flash);  // after deep sleep
    next.poll({10ms, kStart, 11700, false, true});
    REQUIRE(alerts.size() == 2);
    CHECK(alerts[1] == alerts[0]);
    next.on_published(last_number);
    for (Uptime t = 20ms; t < 10s; t += 10ms) next.poll({t, kStart, 11500, false, true});
    REQUIRE(alerts.size() == 3);
    CHECK(alerts[2].contains(R"("type":"battery_12v_empty")"));
    next.on_published(last_number);
    CHECK_FALSE(next.plan_sleep(inputs, true).duration);
    next.on_sleep(inputs);

    for (Uptime t = 10s; t < 15s; t += 10ms) next.poll({t, kStart, 11950, false, true});
    CHECK(alerts.size() == 3);  // it recovers a little: no news
    CHECK(next.plan_sleep(inputs, true).duration == 24h);
}

TEST_CASE_FIXTURE(Desk, "the configure command opens the configuration for ten minutes, without the car") {
    run(1s);
    CHECK_FALSE(tcu.configuration_open(inputs.now));
    send("configure");
    run(1s);
    CHECK(results.back().contains("confirmed"));
    CHECK(tcu.configuration_open(inputs.now));
    CHECK_FALSE(may_transmit);
    CHECK(transmitted == 0);
    run(9min);
    CHECK_FALSE(tcu.may_sleep(inputs));
    run(1min);
    CHECK_FALSE(tcu.configuration_open(inputs.now));
    run(5s);
    CHECK(tcu.may_sleep(inputs));
}

TEST_CASE_FIXTURE(Desk, "a TCU that is not configured opens at its first start only") {
    inputs.configured = false;
    inputs.connected = false;
    run(1s);
    CHECK(tcu.configuration_open(inputs.now));
    Tcu next(*this, memory, flash);
    next.poll({10ms, {}, 12600, false, false, false});
    CHECK_FALSE(next.configuration_open(10ms));
}

TEST_CASE_FIXTURE(Desk, "after a week without use, the modem is cut until someone uses the car") {
    run(1s);
    *inputs.time += std::chrono::days{7};
    run(1s);
    CHECK_FALSE(tcu.plan_sleep(inputs, true).modem_on);

    SUBCASE("ignition") {
        inputs.ignition = true;
        run(1s);
    }
    SUBCASE("a command") {
        tcu.on_command(R"({"action":"refresh","expires_at":"2027-01-06T00:00:00Z"})", inputs.time);
        run(1s);
    }
    CHECK(tcu.plan_sleep(inputs, true).modem_on);
}

TEST_CASE_FIXTURE(Desk, "a refresh publishes the state even if nothing changed") {
    run(3s, {kKeepAwake, kSoc, kGids, kNotCharging});
    CHECK(states.size() == 1);
    send("refresh");
    run(1s, {kKeepAwake, kSoc, kGids, kNotCharging});
    CHECK(results.back().contains("confirmed"));
    CHECK(states.size() == 2);
}

TEST_CASE_FIXTURE(Desk, "a command valid for more than two days is refused, or it could hold the queue forever") {
    CHECK(tcu.on_command(R"({"action":"climate_on","expires_at":"9999-01-01T00:00:00Z"})", inputs.time));
    run(100ms);
    CHECK(results.back().contains("too_far_ahead"));
    CHECK(transmitted == 0);
    CHECK_FALSE(flash.contains(R"("waiting":[{)"));
}

TEST_CASE_FIXTURE(Desk, "the TCU stays up when a planned command is close") {
    tcu.on_command(R"({"action":"refresh","not_before":"2026-12-29T19:02:00Z","expires_at":"2026-12-29T19:30:00Z"})",
                   inputs.time);
    run(10s);
    CHECK(tcu.may_sleep(inputs));
    inputs.time = kStart + 1min;
    CHECK_FALSE(tcu.may_sleep(inputs));
}

TEST_CASE_FIXTURE(Desk, "a message is kept until the broker has it, and published again after a disconnection") {
    broker_acknowledges = false;
    tcu.on_command("nonsense", kStart);
    run(10s);
    CHECK(results.size() == 1);
    CHECK_FALSE(tcu.may_sleep(inputs));
    const int old_number = number_of[Topic::kResult];
    inputs.connected = false;
    run(1s);
    CHECK(results.size() == 1);
    inputs.connected = true;
    run(1s);
    CHECK(results.size() == 2);
    tcu.on_published(number_of[Topic::kBattery]);
    tcu.on_published(old_number);  // the old number means nothing any more
    run(6s);
    CHECK_FALSE(tcu.may_sleep(inputs));
    tcu.on_published(number_of[Topic::kResult]);
    CHECK(tcu.may_sleep(inputs));
}

TEST_CASE_FIXTURE(Desk, "a broker that never acknowledges does not keep the TCU awake") {
    broker_acknowledges = false;
    tcu.on_command("nonsense", kStart);
    run(3min - 10ms);
    CHECK_FALSE(tcu.may_sleep(inputs));
    run(10ms);
    CHECK(tcu.may_sleep(inputs));
}

TEST_CASE_FIXTURE(Desk, "deep sleep before the broker has the result: it is published at the next start") {
    broker_acknowledges = false;
    send("climate_on");
    run(15s);  // no car answers
    results.clear();

    Tcu next(*this, memory, flash);
    next.poll({10ms, kStart, 12600, false, true});
    REQUIRE(results.size() == 1);
    CHECK(results[0].contains("no_answer"));
    next.on_published(number_of[Topic::kResult]);

    Tcu last(*this, memory, flash);
    last.poll({10ms, kStart, 12600, false, true});
    CHECK(results.size() == 1);
}

TEST_CASE_FIXTURE(Desk, "deep sleep before the broker has the state: it is published at the next start") {
    broker_acknowledges = false;
    run(3s, {kKeepAwake, kSoc, kGids, kNotCharging});
    REQUIRE(states.size() == 1);
    Tcu next(*this, memory, flash);
    next.poll({10ms, kStart + 1h, 12600, false, true});
    REQUIRE(states.size() == 2);
    CHECK(states[1] == states[0]);
}

TEST_CASE_FIXTURE(Desk, "the last values before the car goes to sleep are published") {
    run(3s, {kKeepAwake, kSoc, kGids, kNotCharging});
    run(5s, {kKeepAwake, {0x55B, 8, {0x6E, 0x00}}, kGids, kNotCharging});
    CHECK(states.size() == 1);
    *inputs.time += 8s;
    run(990ms);  // silent, but not for long enough to say that it sleeps
    *inputs.time += 2s;
    run(1s);
    REQUIRE(states.size() == 2);
    CHECK(states[1].contains(R"("soc":44)"));
    CHECK(states[1].contains(R"("at":"2026-12-29T19:00:08Z")"));  // when they were read
    run(1min);
    CHECK(states.size() == 2);
}

TEST_CASE_FIXTURE(Desk, "driving without network: only the latest state is published") {
    inputs.connected = false;
    for (std::uint8_t soc = 0x85; soc > 0x70; --soc) run(1min, {kKeepAwake, {0x55B, 8, {soc, 0}}, kGids, kNotCharging});
    CHECK(states.empty());
    inputs.connected = true;
    run(1s);
    CHECK(states.size() == 1);
}

TEST_CASE_FIXTURE(Desk, "flash fails after the command was stored: it is refused, not run at each restart") {
    inputs.time.reset();
    send("climate_on");
    flash_works = false;
    inputs.time = kStart;
    run(1s);
    CHECK(results.back().contains("storage_failed"));
    CHECK(transmitted == 0);
    CHECK_FALSE(may_transmit);

    flash_works = true;  // a second chance before sleep
    tcu.on_sleep(inputs);
    CHECK_FALSE(flash.contains(R"("waiting":[{)"));
}

TEST_CASE_FIXTURE(Desk, "without the time: waits for it if connected, refuses nothing without network") {
    inputs.time.reset();
    run(20s);
    CHECK_FALSE(tcu.may_sleep(inputs));  // the network may still give it
    run(11s);
    CHECK(tcu.may_sleep(inputs));

    inputs.connected = false;
    run(1s);
    send("climate_on");
    run(2min);
    CHECK(results.empty());
    CHECK(tcu.may_sleep(inputs));  // the command stays in flash
    CHECK(flash.contains(R"("waiting":[{"action":"climate_on")"));
}

TEST_CASE_FIXTURE(Desk, "each message from the broker leaves it time for the next one") {
    run(10s);
    CHECK(tcu.may_sleep(inputs));
    tcu.on_command("nonsense", kStart);
    run(4900ms);
    CHECK_FALSE(tcu.may_sleep(inputs));
    run(200ms);
    CHECK(tcu.may_sleep(inputs));
}

TEST_CASE_FIXTURE(Desk, "the TCU waits for the broker to have the state") {
    broker_acknowledges = false;
    run(3s, {kKeepAwake, kSoc, kGids, kNotCharging});
    run(1min);
    tcu.on_published(number_of[Topic::kBattery]);
    CHECK_FALSE(tcu.may_sleep(inputs));
    tcu.on_published(number_of[Topic::kState]);
    CHECK(tcu.may_sleep(inputs));
}

TEST_CASE_FIXTURE(Desk, "a battery under load is not judged, but it may get better") {
    const auto level_after = [&](int mv) {
        inputs.battery_mv = mv;
        run(1min);
        return memory.battery;
    };
    SUBCASE("ignition") { inputs.ignition = true; }
    SUBCASE("accessories") { inputs.accessory = true; }
    CHECK(level_after(11550) == Battery::kGood);
    CHECK(alerts.empty());

    // The load is gone: the voltage counts again, from now on only.
    inputs.ignition = inputs.accessory = false;
    inputs.battery_mv = 11950;
    run(1900ms);
    CHECK(memory.battery == Battery::kGood);
    run(200ms);
    CHECK(memory.battery == Battery::kLow);

    inputs.ignition = true;
    CHECK(level_after(14000) == Battery::kGood);
}

TEST_CASE_FIXTURE(Desk, "a car awake without ignition loads the battery too") {
    inputs.battery_mv = 11550;
    run(1min, {kKeepAwake});
    CHECK(memory.battery == Battery::kGood);
}

TEST_CASE_FIXTURE(Desk, "a noisy voltage near a limit still counts, with the milder level") {
    for (int i = 0; i < 300; ++i) {
        inputs.battery_mv = i % 2 == 0 ? 11790 : 11810;
        run(10ms);
    }
    CHECK(memory.battery == Battery::kLow);
}

TEST_CASE_FIXTURE(Desk, "commands follow the level of the battery, not one sample") {
    run(3s);
    SUBCASE("a short dip only delays them") {
        for (const std::optional<int> dip : {std::optional(11000), std::optional<int>()}) {
            inputs.battery_mv = dip;
            send(dip ? "refresh" : "climate_on");
            run(1s);
            CHECK(results.back().contains("received"));
            inputs.battery_mv = 12600;
            run(10ms);
            CHECK(may_transmit);
            run(20s);
        }
    }
    SUBCASE("one unreadable sample, with a low battery") {
        inputs.battery_mv = 11900;
        run(3s);
        inputs.battery_mv.reset();
        send("climate_on");
        run(1s);
        inputs.battery_mv = 11900;
        run(10ms);
        CHECK(may_transmit);
    }
    SUBCASE("a very low battery refuses until it is clearly better") {
        inputs.battery_mv = 11700;
        run(3s);
        inputs.battery_mv = 12050;
        send("climate_on");
        run(3s);
        CHECK(results.back().contains("battery_12v_low"));
        inputs.battery_mv = 12100;
        send("climate_off");
        run(3s);
        CHECK(may_transmit);
    }
    SUBCASE("unreadable for good") {
        inputs.battery_mv.reset();
        send("climate_on");
        run(3s);
        CHECK(results.back().contains("battery_12v_low"));
        CHECK(transmitted == 0);
    }
    SUBCASE("low with the car on") {
        inputs.ignition = true;
        inputs.battery_mv = 11000;
        send("refresh");
        run(3s);
        CHECK(results.back().contains("battery_12v_low"));
        CHECK(transmitted == 0);
        CHECK(memory.battery == Battery::kGood);
    }
}

TEST_CASE_FIXTURE(Desk, "no sleep while a command waits for the battery to be known") {
    run(3min + 1s);
    CHECK(tcu.may_sleep(inputs));
    inputs.battery_mv = 11000;
    run(10ms);
    send("climate_on");
    CHECK_FALSE(tcu.may_sleep(inputs));
    run(3s);
    CHECK(results.back().contains("battery_12v_low"));
    CHECK(tcu.may_sleep(inputs));
}

TEST_CASE_FIXTURE(Desk, "a worse alert replaces the one on its way") {
    run(3s);
    broker_acknowledges = false;
    inputs.battery_mv = 11700;
    run(3s);
    const int first = last_number;
    inputs.battery_mv = 11500;
    run(3s);
    REQUIRE(alerts.size() == 2);
    CHECK(alerts[1].contains("battery_12v_empty"));
    tcu.on_published(first);
    CHECK(memory.unsent_warning);  // that was the other one
    tcu.on_published(last_number);
    CHECK_FALSE(memory.unsent_warning);
}

TEST_CASE_FIXTURE(Desk, "the last alert gets three more tries, then the TCU stops") {
    memory.warning_tries = 3;  // of an older alert
    inputs.connected = false;
    inputs.battery_mv = 11500;
    run(3s);
    for (int i = 0; i < 3; ++i) {
        CHECK(tcu.plan_sleep(inputs, false).duration == 24h);
        tcu.on_sleep(inputs);
    }
    CHECK_FALSE(tcu.plan_sleep(inputs, false).duration);
}

TEST_CASE_FIXTURE(Desk, "after the configuration closes, there is time to connect") {
    inputs.connected = false;
    inputs.configured = false;
    run(9min);
    tcu.on_configuration_used(inputs.now);
    run(9min);
    CHECK(tcu.configuration_open(inputs.now));
    inputs.configured = true;
    run(1min);
    CHECK_FALSE(tcu.configuration_open(inputs.now));
    run(89s);
    CHECK_FALSE(tcu.may_sleep(inputs));
    run(1s);
    CHECK(tcu.may_sleep(inputs));
    tcu.on_configuration_used(inputs.now);  // a closed page stays closed
    CHECK_FALSE(tcu.configuration_open(inputs.now));
}

TEST_CASE_FIXTURE(Desk, "with the car on, the configuration opens when it is needed") {
    memory.first_start = false;
    inputs.ignition = true;
    SUBCASE("not configured") {
        inputs.configured = false;
        run(10ms);
        CHECK(tcu.configuration_open(inputs.now));
    }
    SUBCASE("no network for ten minutes") {
        inputs.connected = false;
        run(10min - 10ms);
        CHECK_FALSE(tcu.configuration_open(inputs.now));
        run(20ms);
        CHECK(tcu.configuration_open(inputs.now));
    }
    SUBCASE("connected") {
        run(11min);
        CHECK_FALSE(tcu.configuration_open(inputs.now));
    }
}

TEST_CASE_FIXTURE(Desk, "no sleep during an update") {
    inputs.updating = true;
    run(5min);
    CHECK_FALSE(tcu.may_sleep(inputs));
    inputs.updating = false;
    CHECK(tcu.may_sleep(inputs));
}

TEST_CASE_FIXTURE(Desk, "a command waits for the end of an update") {
    inputs.updating = true;
    CHECK(send("climate_on"));
    run(1min);
    CHECK(transmitted == 0);
    CHECK_FALSE(tcu.running());
    CHECK(tcu.busy(inputs.time));
    inputs.updating = false;
    run(1s);
    CHECK(transmitted > 0);
    CHECK(tcu.running());
}

TEST_CASE("the configuration opens again after a restart that it asked for") {
    Desk desk;
    desk.memory.first_start = false;
    desk.memory.configuring = true;
    Tcu tcu{desk, desk.memory, ""};
    CHECK(tcu.configuration_open(9min));
    CHECK_FALSE(tcu.configuration_open(10min));
    CHECK_FALSE(desk.memory.configuring);  // once only
}

TEST_CASE_FIXTURE(Desk, "a ring without the time is not counted: check-ins only") {
    tcu.on_bell({});
    CHECK_FALSE(tcu.plan_sleep(inputs, true).bell_on);
    tcu.on_bell(kStart);
    CHECK(tcu.plan_sleep(inputs, true).bell_on);
}

TEST_CASE_FIXTURE(Desk, "the voltage of the parked car is published once per wake-up") {
    run(1min);
    REQUIRE(batteries.size() == 1);
    CHECK(batteries[0] == R"({"v":1,"at":"2026-12-29T19:00:00Z","battery_12v":12.6})");
    Tcu next(*this, memory, flash);
    next.poll({10ms, kStart, 12500, false, true});
    CHECK(batteries.size() == 2);
}

TEST_CASE_FIXTURE(Desk, "a voltage that says nothing about the battery at rest is not published") {
    SUBCASE("car on") { inputs.ignition = true; }
    SUBCASE("short dip") { inputs.battery_mv = 11000; }
    SUBCASE("unreadable") { inputs.battery_mv.reset(); }
    SUBCASE("time unknown") { inputs.time.reset(); }
    run(1900ms);
    CHECK(batteries.empty());
    inputs = {inputs.now, kStart, 12600, false, true};
    run(10ms);
    CHECK(batteries.size() == 1);
}

TEST_CASE_FIXTURE(Desk, "the voltage is sent again after a disconnection, and awaited before sleep") {
    broker_acknowledges = false;
    run(10s);
    CHECK(batteries.size() == 1);
    CHECK_FALSE(tcu.may_sleep(inputs));
    inputs.connected = false;
    run(1s);
    inputs.connected = true;
    run(1s);
    CHECK(batteries.size() == 2);
    broker_acknowledges = true;
    run(5s);
    CHECK(tcu.may_sleep(inputs));
}

namespace {

// Charger frames seen in the 2015 and 2017 captures.
constexpr CanFrame kStopping{0x390, 8, {0, 0, 0, 0x28, 0, 2 << 1}};
constexpr CanFrame kTimerWaits{0x390, 8, {0, 0, 0, 0x20, 0, 12 << 1}};
constexpr CanFrame kUnplugged{0x390, 8, {0, 0, 0, 0, 0, 8 << 1}};
constexpr CanFrame kQuick{0x390, 8, {0, 0, 0, 0, 0x40, 1 << 1}};
constexpr CanFrame kFullSoc{0x55B, 8, {960 >> 2, 0}};

}  // namespace

TEST_CASE_FIXTURE(Desk, "a charge that ends by itself is told once") {
    run(5s, {kKeepAwake, kSoc, kGids, kCharging});
    run(1s, {kKeepAwake, kSoc, kGids, kStopping});
    run(5s, {kKeepAwake, kSoc, kGids, kTimerWaits});
    CHECK(alerts.empty());  // the cable may be on its way out
    run(1min, {kKeepAwake, kSoc, kGids, kTimerWaits});
    REQUIRE(alerts.size() == 1);
    CHECK(alerts[0].contains(R"("type":"charge_finished")"));
    CHECK(alerts[0].contains(R"("soc":53.4)"));
    CHECK(alerts[0].contains(R"("quick":false)"));
    run(1min);
    CHECK(alerts.size() == 1);
}

TEST_CASE_FIXTURE(Desk, "a cable pulled out in the middle of a charge is not the end of it") {
    run(5s, {kKeepAwake, kSoc, kGids, kCharging});
    run(4s, {kKeepAwake, kSoc, kGids, kStopping});
    run(1min, {kKeepAwake, kSoc, kGids, kUnplugged});
    run(1min);
    CHECK(alerts.empty());
    CHECK(states.back().contains(R"("plugged":false)"));
}

TEST_CASE_FIXTURE(Desk, "the end of a charge is told even if the charger no longer sees the cable, or the car sleeps at once") {
    SUBCASE("full") {
        run(5s, {kKeepAwake, kFullSoc, kGids, kCharging});
        run(15s, {kKeepAwake, kFullSoc, kGids, kUnplugged});
    }
    SUBCASE("asleep") {
        run(5s, {kKeepAwake, kSoc, kGids, kCharging});
        run(1s, {kKeepAwake, kSoc, kGids, kStopping});
        run(3s);
    }
    SUBCASE("quick charger") {
        run(5s, {kKeepAwake, kSoc, kGids, kQuick});
        run(15s, {kKeepAwake, kSoc, kGids, kUnplugged});
        REQUIRE(alerts.size() == 1);
        CHECK(alerts[0].contains(R"("quick":true)"));
    }
    CHECK(alerts.size() == 1);
}

TEST_CASE_FIXTURE(Desk, "a charge that pauses, or a car that goes silent, says nothing") {
    run(5s, {kKeepAwake, kSoc, kGids, kCharging});
    SUBCASE("pause") {
        run(8s, {kKeepAwake, kSoc, kGids, kStopping});
        run(1min, {kKeepAwake, kSoc, kGids, kCharging});
    }
    SUBCASE("silence") { run(1min); }
    CHECK(alerts.empty());
}

TEST_CASE_FIXTURE(Desk, "a car parked without its cable is told once, after each use") {
    run(1min, {kKeepAwake, kSoc, kGids, kUnplugged});
    CHECK(alerts.empty());  // not used
    for (std::size_t use = 1; use <= 2; ++use) {
        inputs.ignition = true;
        run(1min, {kKeepAwake, kSoc, kGids, kUnplugged});
        inputs.ignition = false;
        run(10s, {kKeepAwake, kSoc, kGids, kUnplugged});
        CHECK(alerts.size() == use - 1);
        run(1min);
        REQUIRE(alerts.size() == use);
        CHECK(alerts.back().contains(R"("type":"not_plugged_in")"));
    }
}

TEST_CASE_FIXTURE(Desk, "no reminder if the cable is in, or not known") {
    inputs.ignition = true;
    run(10s, {kKeepAwake, kSoc, kGids, kUnplugged});
    inputs.ignition = false;
    SUBCASE("in") { run(10s, {kKeepAwake, kSoc, kGids, kTimerWaits}); }
    SUBCASE("not known") { run(10s, {kKeepAwake, kSoc, kGids, {0x390, 8, {}}}); }
    run(1min);
    CHECK(alerts.empty());
}

TEST_CASE_FIXTURE(Desk, "a reminder waits for the broker, and does not take the place of a battery alert") {
    inputs.connected = false;
    inputs.ignition = true;
    run(10s, {kKeepAwake, kSoc, kGids, kUnplugged});
    inputs.ignition = false;
    run(10s, {kKeepAwake, kSoc, kGids, kUnplugged});
    inputs.battery_mv = 11700;
    run(10s);
    CHECK(alerts.empty());

    Tcu next(*this, memory, flash);  // after deep sleep
    const Tcu::Inputs later{10ms, kStart, 11700, false, true};
    next.poll(later);
    REQUIRE(alerts.size() == 2);
    CHECK(alerts[0].contains("battery_12v_low"));
    CHECK(alerts[1].contains("not_plugged_in"));
    const int notice = number_of[Topic::kAlert];
    next.on_published(notice);
    CHECK_FALSE(memory.unsent_notice);
    CHECK(memory.unsent_warning);
    next.on_published(notice - 1);
    CHECK_FALSE(memory.unsent_warning);
}

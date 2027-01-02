#include "core/leaf.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;

namespace {

constexpr CanFrame kKeepAwake{0x50B, 7, {0, 0, 0, 0xC0}};
constexpr CanFrame kGoToSleep{0x50B, 7, {0, 0, 0, 0x00}};

// A car awake long enough for its values to be valid.
struct Awake {
    Car car;
    Uptime now = 10s;

    Awake() {
        for (int i = 0; i < 20; ++i) receive(kKeepAwake);
    }
    void receive(const CanFrame& frame) { car.on_frame(frame, now += 100ms); }
};

}  // namespace

TEST_CASE_FIXTURE(Awake, "battery values") {
    receive({0x55B, 8, {0x85, 0x80}});                    // 534
    receive({0x5BC, 8, {0x1D, 0x80, 0, 0, 82 << 1 | 1}});  // 118, mux bit set
    CHECK(car.state().soc_permille == 534);
    CHECK(car.state().gids == 118);
    CHECK(car.state().soh_percent == 82);
    CHECK(car.battery_known());
}

TEST_CASE_FIXTURE(Awake, "values marked invalid by the car stay unknown") {
    receive({0x55B, 8, {0xFF, 0xC0}});
    receive({0x5BC, 8, {0xFF, 0xC0, 0, 0, 0x7F << 1}});
    CHECK_FALSE(car.state().soc_permille);
    CHECK_FALSE(car.state().gids);
    CHECK_FALSE(car.state().soh_percent);
    receive({0x55B, 8, {0xFA, 0x40}});  // 100.1 %
    CHECK_FALSE(car.state().soc_permille);
    receive({0x55B, 8, {0xFA, 0x00}});
    CHECK(car.state().soc_permille == 1000);
    receive({0x55B, 8, {0xFF, 0xC0}});  // no longer valid: the old value goes
    CHECK_FALSE(car.state().soc_permille);
}

TEST_CASE_FIXTURE(Awake, "charger") {
    CHECK_FALSE(car.state().charging);
    receive({0x390, 8, {0, 0, 0, 0, 0, 4 << 1}});  // status 4 alone
    CHECK(car.state().charging == false);
    CHECK_FALSE(car.state().plugged);
    receive({0x390, 8, {0, 0, 0, 0x08, 0, 4 << 1}});  // a voltage, but no cable
    CHECK(car.state().charging == false);
    receive({0x390, 8, {0, 0, 0, 0x20, 0, 4 << 1}});  // about to charge, no voltage yet
    CHECK(car.state().charging == false);
    CHECK(car.state().plugged == true);
    receive({0x390, 8, {4, 11, 0, 0x30, 0, 4 << 1}});  // 200 V
    CHECK(car.state().charging == true);
    receive({0x390, 8, {4, 11, 0, 0x28, 0, 4 << 1}});
    CHECK(car.state().charging == true);
    CHECK(car.state().plugged == true);
    receive({0x390, 8, {0, 0, 0, 0x20, 0, 12 << 1}});
    CHECK(car.state().charging == false);
    CHECK(car.state().plugged == true);
    receive({0x390, 8, {}});
    CHECK(car.state().charging == false);
    CHECK_FALSE(car.state().plugged);
    receive({0x390, 8, {0, 0, 0, 0, 0, 2 << 1}});  // finishing
    CHECK(car.state().plugged == true);
    receive({0x390, 8, {0, 0, 0, 0x20}});
    CHECK(car.state().plugged == true);
    receive({0x390, 8, {0, 0, 0, 2 << 3}});  // 200 V, not charging
    CHECK(car.state().charging == false);
    CHECK(car.state().plugged == true);
}

TEST_CASE_FIXTURE(Awake, "climate") {
    receive({0x54B, 8, {0x10, 0x4B}});
    CHECK(car.state().climate == true);
    receive({0x54B, 8, {0x10, 0x08}});  // car off, climate off, in a 2015 capture
    CHECK(car.state().climate == false);
    receive({0x54B, 8, {0x10, 0x71}});
    CHECK(car.state().climate == true);
    const auto seen = car.climate_seen();
    for (int other : {0x47, 0x76, 0x78}) {  // climate on by hand, in 2015 captures: not known as off
        receive({0x54B, 8, {0x10, static_cast<std::uint8_t>(other)}});
        CHECK_FALSE(car.state().climate);
    }
    receive({0x54B, 8, {0x00, 0x4B}});
    CHECK_FALSE(car.state().climate);
    CHECK(car.climate_seen() == seen);
}

TEST_CASE_FIXTURE(Awake, "short frames are ignored") {
    for (std::uint16_t id : {0x55B, 0x5BC, 0x390, 0x54B, 0x50B}) receive({id, 1, {0x10, 0x4B, 0, 0, 0xFF, 0x08}});
    CHECK_FALSE(car.state().soc_permille);
    CHECK_FALSE(car.state().charging);
    CHECK_FALSE(car.state().climate);
    CHECK(car.may_send(now - 400ms));  // the last good 0x50B still holds
}

TEST_CASE_FIXTURE(Awake, "sending is allowed only while the car keeps its bus awake") {
    CHECK(car.may_send(now + 199ms));
    CHECK_FALSE(car.may_send(now + 200ms));
    CHECK(car.awake(now + 999ms));
    CHECK_FALSE(car.asleep(now + 999ms));
    CHECK(car.asleep(now + 1s));
    receive(kGoToSleep);
    CHECK_FALSE(car.may_send(now));
    CHECK(car.awake(now));
}

TEST_CASE("frames alone do not allow sending: the car must have said that its bus stays awake") {
    Car car;
    car.on_frame({0x55B, 8, {0x85, 0x80}}, 5s);
    CHECK(car.awake(5s));
    CHECK_FALSE(car.may_send(5s));
}

TEST_CASE("the first second after a wake-up is not trusted, and old values are dropped") {
    Awake awake;
    awake.receive({0x55B, 8, {0x85, 0x80}});
    awake.now += 1h;
    awake.receive({0x55B, 8, {0x01, 0x00}});
    CHECK_FALSE(awake.car.state().soc_permille);
    awake.now += 500ms;
    awake.receive({0x55B, 8, {0x01, 0x00}});
    CHECK_FALSE(awake.car.state().soc_permille);
    awake.now += 200ms;
    awake.receive({0x55B, 8, {0x01, 0x00}});  // 900 ms
    CHECK_FALSE(awake.car.state().soc_permille);
    awake.now += 100ms;
    awake.receive({0x55B, 8, {0x85, 0x80}});
    CHECK(awake.car.state().soc_permille == 534);
}

TEST_CASE("a car not heard yet is neither awake nor asleep, until the TCU has listened for a second") {
    CHECK_FALSE(Car{}.awake(999ms));
    CHECK_FALSE(Car{}.asleep(999ms));
    CHECK(Car{}.asleep(1s));
}

TEST_CASE_FIXTURE(Awake, "cable pulled out: status 8, without cable nor voltage") {
    receive({0x390, 8, {0, 0, 0, 0x28, 0, 2 << 1}});
    CHECK(car.state().plugged == true);
    receive({0x390, 8, {0, 0, 0, 0, 0, 0}});
    CHECK_FALSE(car.state().plugged);
    receive({0x390, 8, {0, 0, 0, 0, 0, 8 << 1}});
    CHECK(car.state().plugged == false);
    CHECK(car.state().line_voltage == 0);
    receive({0x390, 8, {0, 0, 0, 0x28, 0, 4 << 1}});
    CHECK(car.state().line_voltage == 100);
    receive({0x390, 8, {0, 0, 0, 0x38, 0, 4 << 1}});  // abnormal
    CHECK_FALSE(car.state().line_voltage);
}

TEST_CASE_FIXTURE(Awake, "quick charger") {
    receive({0x390, 8, {0, 0, 0, 0, 0x40, 1 << 1}});
    CHECK(car.state().quick_charging == true);
    CHECK(car.state().charging == true);
    CHECK(car.state().plugged == true);
}

TEST_CASE_FIXTURE(Awake, "minutes to a full charge, one kind of outlet per frame") {
    const auto time = [&](int kind, int minutes) {
        receive({0x5BC, 8, {0x1D, 0x80, 0, 0, 82 << 1, static_cast<std::uint8_t>(kind >> 3),
                            static_cast<std::uint8_t>((kind & 7) << 5 | minutes >> 8), static_cast<std::uint8_t>(minutes)}});
    };
    time(5, 180);
    time(8, 240);
    time(11, 630);
    time(18, 90);  // to 80 %: not reported by the factory TCU
    CHECK(car.state().minutes_to_full == ChargeTimes{630, 240, 180});
    time(8, 0x1FFF);
    CHECK(car.state().minutes_to_full == ChargeTimes{630, {}, 180});
}

TEST_CASE_FIXTURE(Awake, "ready to drive, and gear") {
    receive({0x50B, 7, {0, 0, 2, 0xC0}});
    CHECK(car.state().ready == true);
    receive({0x50B, 7, {0, 0, 0, 0xC0}});
    CHECK(car.state().ready == false);
    CHECK_FALSE(car.state().gear);
    const std::string_view gears = "PRND";
    for (int i = 0; i < 4; ++i) {
        receive({0x11A, 8, {static_cast<std::uint8_t>((i + 1) << 4)}});
        CHECK(car.state().gear == gears[i]);
    }
    receive({0x11A, 8, {}});
    CHECK_FALSE(car.state().gear);
}

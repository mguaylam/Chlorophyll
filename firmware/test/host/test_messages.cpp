#include "core/messages.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;

namespace {
const WallTime kAt = *parse_time("2026-12-29T19:12:41Z");
}

TEST_CASE("results") {
    CHECK(result_message("7f3c9a", Status::kConfirmed, {}, kAt) ==
          R"({"v":1,"id":"7f3c9a","status":"confirmed","at":"2026-12-29T19:12:41Z"})");
    CHECK(result_message("", Status::kRejected, Reason::kClockNotSet, {}) ==
          R"({"v":1,"status":"rejected","reason":"clock_not_set"})");
    CHECK(result_message("a\"b\n", Status::kSent, {}, {}) == R"({"v":1,"id":"a\"b\n","status":"sent"})");
}

TEST_CASE("the state of docs/mqtt.md, and unknown values left out") {
    const CarState state{534, 118, 82, false, true, true};
    CHECK(state_message(state, 12612, kAt) ==
          R"({"v":1,"at":"2026-12-29T19:12:41Z","soc":53.4,"gids":118,"soh":82,)"
          R"("plugged":true,"charging":false,"climate":true,"battery_12v":12.6})");
    CHECK(state_message({}, 11960, kAt) == R"({"v":1,"at":"2026-12-29T19:12:41Z","battery_12v":12.0})");
    CHECK(state_message({}, {}, kAt) == R"({"v":1,"at":"2026-12-29T19:12:41Z"})");
}

TEST_CASE("link") {
    CHECK(online_message() == R"({"v":1,"status":"online"})");
    CHECK(sleeping_message(kAt) == R"({"v":1,"status":"sleeping","next_check_in":"2026-12-29T19:12:41Z"})");
    CHECK(sleeping_message({}) == R"({"v":1,"status":"sleeping"})");
    CHECK(lost_message() == R"({"v":1,"status":"lost"})");
}

TEST_CASE("the 12 V battery") {
    CHECK(battery_message(12560, kAt) == R"({"v":1,"at":"2026-12-29T19:12:41Z","battery_12v":12.6})");
}

TEST_CASE("alerts about the 12 V battery") {
    CHECK(alert_message(Alert::kBatteryLow, 11790, kAt) ==
          R"({"v":1,"type":"battery_12v_low","at":"2026-12-29T19:12:41Z","battery_12v":11.8})");
    CHECK(alert_message(Alert::kBatteryEmpty, {}, {}) == R"({"v":1,"type":"battery_12v_empty"})");
}

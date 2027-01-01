#include "core/page.hpp"
#include "core/service.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;

TEST_CASE("an update needs a car at rest and a good 12 V battery") {
    CHECK(update_refusal({false, false, 12600}) == "");
    CHECK(update_refusal({false, false, 12200}) == "");
    CHECK(update_refusal({true, false, 14000}) == "car_on");
    CHECK(update_refusal({false, true, 12600}) == "command_waiting");
    CHECK(update_refusal({false, false, 12199}) == "battery_12v_low");
    CHECK(update_refusal({false, false, {}}) == "battery_12v_low");
}

TEST_CASE("a new firmware is kept once it can be reached, and replaced otherwise") {
    CHECK(judge_new_firmware(0ms, false, true) == Trial::kWait);
    CHECK(judge_new_firmware(9min, false, true) == Trial::kWait);
    CHECK(judge_new_firmware(10min, false, false) == Trial::kGoBack);
    CHECK(judge_new_firmware(29s, true, true) == Trial::kWait);  // it could still crash
    CHECK(judge_new_firmware(29s, true, false) == Trial::kWait);
    CHECK(judge_new_firmware(30s, true, true) == Trial::kKeep);
    CHECK(judge_new_firmware(10min, true, false) == Trial::kKeep);
}

TEST_CASE("the page only answers to an address by number") {
    CHECK(asked_by_number("192.168.4.1"));
    CHECK(asked_by_number("192.168.4.1:80"));
    CHECK_FALSE(asked_by_number(""));
    CHECK_FALSE(asked_by_number("evil.example"));
    CHECK_FALSE(asked_by_number("192.168.4.1.evil.example"));
}

TEST_CASE("the status leaves out a voltage that cannot be read") {
    PageStatus status{.version = "1", .update_refusal = "car_on"};
    CHECK(to_json(status) == R"({"version":"1","on_trial":false,"configured":false,"network":false,)"
                             R"("connected":false,"ignition":false,"update_refusal":"car_on",)"
                             R"("release":{"step":"idle","tag":"","percent":0,"error":""}})");
    status.battery_mv = 12600;
    CHECK(to_json(status).contains(R"("battery_mv":12600)"));
}

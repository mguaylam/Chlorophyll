#include "core/command.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;

namespace {

Reason refusal(std::string_view json) {
    const auto command = parse_command(json);
    REQUIRE_FALSE(command);
    return command.error().reason;
}

}  // namespace

TEST_CASE("the example of docs/mqtt.md") {
    const auto command = parse_command(R"({"action": "climate_on", "expires_at": "2026-12-29T19:30:00Z"})");
    REQUIRE(command);
    CHECK(*command == Command{Action::kClimateOn, *parse_time("2026-12-29T19:30:00Z")});
}

TEST_CASE("every field, and an unknown one") {
    const auto command = parse_command(R"({"v": 1, "id": "7f3c9a", "action": "charge_start", "new": {"a": [1]},
        "not_before": "2026-12-30T06:45:00Z", "expires_at": "2026-12-30T07:00:00Z"})");
    REQUIRE(command);
    CHECK(command->action == Action::kChargeStart);
    CHECK(command->id == "7f3c9a");
    CHECK(command->not_before == parse_time("2026-12-30T06:45:00Z"));
}

TEST_CASE("bad messages") {
    CHECK(refusal("") == Reason::kBadMessage);
    CHECK(refusal("climate_on") == Reason::kBadMessage);
    CHECK(refusal("[]") == Reason::kBadMessage);
    CHECK(refusal(R"({"action": "climate_on")") == Reason::kBadMessage);
    CHECK(refusal(R"({"action": 1, "expires_at": "2026-12-29T19:30:00Z"})") == Reason::kBadMessage);
    CHECK(refusal(R"({"expires_at": "2026-12-29T19:30:00Z"})") == Reason::kBadMessage);
    CHECK(refusal(std::string(kMaxCommandSize + 1, ' ')) == Reason::kBadMessage);
}

TEST_CASE("an expiry is required, and must be a time") {
    CHECK(refusal(R"({"action": "climate_on"})") == Reason::kBadMessage);
    CHECK(refusal(R"({"action": "climate_on", "expires_at": "soon"})") == Reason::kBadMessage);
    CHECK(refusal(R"({"action": "climate_on", "expires_at": 1798572605})") == Reason::kBadMessage);
}

TEST_CASE("a command cannot expire before it starts") {
    CHECK(refusal(R"({"action": "climate_on", "not_before": "2026-12-29T19:30:00Z",
                      "expires_at": "2026-12-29T19:30:00Z"})") == Reason::kBadMessage);
}

TEST_CASE("only the listed actions exist") {
    for (const char* action : {"charge_stop", "unlock", "raw", "Climate_On", ""}) {
        CAPTURE(action);
        CHECK(refusal(std::string(R"({"action": ")") + action + R"(", "expires_at": "2026-12-29T19:30:00Z"})") ==
              Reason::kUnknownAction);
    }
}

TEST_CASE("another version of the format") {
    CHECK(refusal(R"({"v": true, "action": "climate_on", "expires_at": "2026-12-29T19:30:00Z"})") ==
          Reason::kUnsupportedVersion);
    CHECK(refusal(R"({"v": 2, "action": "climate_on", "expires_at": "2026-12-29T19:30:00Z"})") ==
          Reason::kUnsupportedVersion);
}

TEST_CASE("a refusal keeps the id, so that the sender can match it") {
    const auto command = parse_command(R"({"id": "abc", "action": "unlock", "expires_at": "2026-12-29T19:30:00Z"})");
    REQUIRE_FALSE(command);
    CHECK(command.error().id == "abc");
    CHECK(refusal(R"({"id": ")" + std::string(kMaxIdSize + 1, 'x') + R"(", "action": "refresh"})") ==
          Reason::kBadMessage);
}

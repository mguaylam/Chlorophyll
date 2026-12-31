#include "core/time.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;

TEST_CASE("times are read and written in UTC") {
    const auto time = parse_time("2026-12-29T19:30:05Z");
    REQUIRE(time);
    CHECK(time->time_since_epoch().count() == 1798572605);
    CHECK(format_time(*time) == "2026-12-29T19:30:05Z");
}

TEST_CASE("the forms written by Home Assistant are accepted") {
    const auto time = parse_time("2026-12-29T19:30:05Z");
    CHECK(parse_time("2026-12-29T19:30:05.123456+00:00") == time);
    CHECK(parse_time("2026-12-29T14:30:05-05:00") == time);
    CHECK(parse_time("2026-12-30T01:00:05+05:30") == time);
}

TEST_CASE("anything else is refused") {
    for (const char* text : {"", "2026", "2026-12-29", "2026-12-29T19:30Z", "2026-12-29T19:30:05", "2026-12-29 19:30:05Z",
                             "2026-13-29T19:30:05Z", "2026-02-30T19:30:05Z", "2026-12-29T24:00:00Z",
                             "2026-12-29T19:60:05Z", "2026-12-29T19:30:05Zx", "2026-12-29T19:30:05.Z",
                             "2026-12-29T19:30:05+0000", "-026-12-29T19:30:05Z", "2026-12-29T19:30:05+15:00"}) {
        CAPTURE(text);
        CHECK_FALSE(parse_time(text));
    }
}

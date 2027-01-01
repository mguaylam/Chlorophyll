#include "core/departure.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;
using Step = Departure::Step;

TEST_CASE("without a connection, there is no one to tell") {
    Departure departure;
    CHECK(departure.poll(0ms, false, false) == Step::kNone);
    CHECK(departure.poll(10ms, true, false) == Step::kSleep);
}

TEST_CASE("the broker is told, then left, then the TCU sleeps") {
    Departure departure;
    CHECK(departure.poll(0ms, false, true) == Step::kNone);
    CHECK(departure.poll(10ms, true, true) == Step::kTell);
    CHECK(departure.poll(20ms, true, true) == Step::kNone);
    CHECK_FALSE(departure.disconnecting());
    departure.told();
    CHECK(departure.poll(30ms, true, true) == Step::kDisconnect);
    CHECK(departure.disconnecting());
    CHECK(departure.poll(40ms, true, true) == Step::kNone);
    CHECK(departure.poll(50ms, true, false) == Step::kSleep);
}

TEST_CASE("a broker that does not answer cannot keep the TCU awake") {
    Departure departure;
    CHECK(departure.poll(0ms, true, true) == Step::kTell);
    CHECK(departure.poll(2990ms, true, true) == Step::kNone);
    CHECK(departure.poll(3000ms, true, true) == Step::kDisconnect);
    CHECK(departure.poll(3990ms, true, true) == Step::kNone);
    CHECK(departure.poll(4000ms, true, true) == Step::kSleep);
}

TEST_CASE("a command that arrives at the last moment keeps the TCU there") {
    Departure departure;
    CHECK(departure.poll(0ms, true, true) == Step::kTell);
    CHECK(departure.poll(10ms, false, true) == Step::kTakeBack);
    departure.told();  // too late: it was for the goodbye that was taken back
    CHECK(departure.poll(20ms, false, true) == Step::kNone);
    CHECK(departure.poll(5s, true, true) == Step::kTell);
    CHECK(departure.poll(5010ms, true, true) == Step::kNone);
}

TEST_CASE("the connection is lost during the goodbye") {
    Departure departure;
    CHECK(departure.poll(0ms, true, true) == Step::kTell);
    CHECK(departure.poll(10ms, true, false) == Step::kNone);
    CHECK(departure.poll(20ms, true, false) == Step::kSleep);
}

TEST_CASE("the car is switched on after the goodbye") {
    Departure departure;
    departure.poll(0ms, true, true);
    departure.told();
    CHECK(departure.poll(10ms, true, true) == Step::kDisconnect);
    CHECK(departure.poll(20ms, false, true) == Step::kNone);
    CHECK_FALSE(departure.disconnecting());  // the Tcu must see that the connection is gone
}

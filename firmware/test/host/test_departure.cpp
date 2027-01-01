#include "core/departure.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;
using Step = Departure::Step;

TEST_CASE("without a connection, there is no one to tell") {
    Departure departure;
    CHECK(departure.poll(0ms, false, false, true) == Step::kNone);
    CHECK(departure.poll(10ms, true, false, true) == Step::kPark);
    CHECK_FALSE(departure.disconnecting());
    CHECK(departure.poll(20ms, true, false, true) == Step::kSleep);
}

TEST_CASE("the broker is told, then left, then the TCU sleeps") {
    Departure departure;
    CHECK(departure.poll(0ms, false, true, true) == Step::kNone);
    CHECK(departure.poll(10ms, true, true, true) == Step::kTell);
    CHECK(departure.poll(20ms, true, true, true) == Step::kNone);
    CHECK_FALSE(departure.disconnecting());
    departure.told();
    CHECK(departure.poll(30ms, true, true, true) == Step::kDisconnect);
    CHECK(departure.disconnecting());
    CHECK(departure.poll(40ms, true, true, true) == Step::kNone);
    CHECK(departure.poll(50ms, true, false, false) == Step::kPark);
    CHECK(departure.poll(60ms, true, false, false) == Step::kNone);
    CHECK(departure.disconnecting());
    CHECK(departure.poll(20s, true, false, true) == Step::kSleep);
}

TEST_CASE("a broker that does not answer cannot keep the TCU awake") {
    Departure departure;
    CHECK(departure.poll(0ms, true, true, true) == Step::kTell);
    CHECK(departure.poll(2990ms, true, true, true) == Step::kNone);
    CHECK(departure.poll(3000ms, true, true, true) == Step::kDisconnect);
    CHECK(departure.poll(3990ms, true, true, true) == Step::kNone);
    CHECK(departure.poll(4000ms, true, true, true) == Step::kPark);
    CHECK(departure.poll(4010ms, true, true, true) == Step::kSleep);
}

TEST_CASE("a command that arrives at the last moment keeps the TCU there") {
    Departure departure;
    CHECK(departure.poll(0ms, true, true, true) == Step::kTell);
    CHECK(departure.poll(10ms, false, true, true) == Step::kTakeBack);
    departure.told();  // too late: it was for the goodbye that was taken back
    CHECK(departure.poll(20ms, false, true, true) == Step::kNone);
    CHECK(departure.poll(5s, true, true, true) == Step::kTell);
    CHECK(departure.poll(5010ms, true, true, true) == Step::kNone);
}

TEST_CASE("the connection is lost during the goodbye") {
    Departure departure;
    CHECK(departure.poll(0ms, true, true, true) == Step::kTell);
    CHECK(departure.poll(10ms, true, false, true) == Step::kNone);
    CHECK(departure.poll(20ms, true, false, true) == Step::kPark);
}

TEST_CASE("a modem that never gets ready cannot keep the TCU awake") {
    Departure departure;
    CHECK(departure.poll(0ms, true, false, false) == Step::kPark);
    CHECK(departure.poll(89s, true, false, false) == Step::kNone);
    CHECK(departure.poll(90s, true, false, false) == Step::kSleep);
}

TEST_CASE("the car is used while the modem gets ready") {
    Departure departure;
    departure.poll(0ms, true, true, true);
    departure.told();
    departure.poll(10ms, true, true, true);
    CHECK(departure.poll(20ms, true, false, false) == Step::kPark);
    CHECK(departure.parking());
    CHECK(departure.poll(10s, false, false, false) == Step::kStay);
    CHECK_FALSE(departure.disconnecting());
    CHECK_FALSE(departure.parking());
    CHECK(departure.poll(11s, true, true, true) == Step::kTell);
}

TEST_CASE("the car is switched on after the goodbye") {
    Departure departure;
    departure.poll(0ms, true, true, true);
    departure.told();
    CHECK(departure.poll(10ms, true, true, true) == Step::kDisconnect);
    CHECK(departure.poll(20ms, false, true, true) == Step::kStay);
    CHECK_FALSE(departure.disconnecting());  // the Tcu must see that the connection is gone
}

#include "core/sealed.hpp"
#include "core/tcu.hpp"
#include "core/wake.hpp"

#include <doctest/doctest.h>

#include <cstring>

using namespace chlorophyll;

namespace {
constexpr WakePins kPins{0b0011, 0b0100, 0b1000};
constexpr std::uint32_t kAllHigh = 0b1111;
}  // namespace

TEST_CASE("what wakes a parked TCU") {
    CHECK(plan_wake_up({true, true, 15min}, kPins, kAllHigh) == WakeUp{0b1111, 15min});
    CHECK(plan_wake_up({false, false, 1h}, kPins, kAllHigh) == WakeUp{0b0111, 1h});         // no bell wanted
    CHECK(plan_wake_up({false, false, {}}, kPins, kAllHigh) == WakeUp{0b0111, {}});         // stopped: only the car
    CHECK(plan_wake_up({true, true, 15min}, kPins, 0b0110) == WakeUp{0b0110, 15min});       // low pins left out
}

TEST_CASE("a busy bus is left out, and tried again soon") {
    CHECK(plan_wake_up({true, true, 15min}, kPins, 0b1011) == WakeUp{0b1011, 5min});
    CHECK(plan_wake_up({true, true, 1min}, kPins, 0b1011) == WakeUp{0b1011, 1min});
    CHECK(plan_wake_up({false, false, {}}, kPins, 0b1011) == WakeUp{0b0011, 5min});
}

TEST_CASE("a contact that bounces is not believed") {
    Steady ignition(false);
    CHECK_FALSE(ignition.poll(0ms, true));
    CHECK_FALSE(ignition.poll(40ms, true));
    CHECK_FALSE(ignition.poll(45ms, false));
    CHECK_FALSE(ignition.poll(50ms, true));
    CHECK_FALSE(ignition.poll(99ms, true));
    CHECK(ignition.poll(100ms, true));
    CHECK(ignition.poll(110ms, false));
    CHECK_FALSE(ignition.poll(160ms, false));
}

TEST_CASE("memory that survives a crash is believed only if it is whole") {
    Sealed<Memory> memory;
    std::memset(static_cast<void*>(&memory), 0xA5, sizeof(memory));  // noise, the 12 V was just connected
    CHECK_FALSE(memory.open());
    CHECK(memory.value().first_start);

    memory.value().battery = Battery::kVeryLow;
    memory.seal();
    CHECK(memory.open());
    CHECK(memory.value().battery == Battery::kVeryLow);

    memory.value().warning_tries = 2;  // a crash before the seal
    CHECK_FALSE(memory.open());
    CHECK(memory.value().battery == Battery::kGood);

    std::memset(static_cast<void*>(&memory), 0, sizeof(memory));  // zeros are noise too
    CHECK_FALSE(memory.open());
}

#include "core/kept.hpp"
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
    CHECK(plan_wake_up({true, true, 15min}, kPins, kAllHigh, kAllHigh) == WakeUp{0b1111, 15min});
    CHECK(plan_wake_up({false, false, 1h}, kPins, kAllHigh, kAllHigh) == WakeUp{0b0111, 1h});         // no bell wanted
    CHECK(plan_wake_up({false, false, {}}, kPins, kAllHigh, kAllHigh) == WakeUp{0b0111, {}});         // stopped: only the car
    CHECK(plan_wake_up({true, true, 15min}, kPins, 0b0110, 0b0110) == WakeUp{0b0110, 15min});       // low pins left out
}

TEST_CASE("a busy bus is left out, and tried again soon") {
    CHECK(plan_wake_up({true, true, 15min}, kPins, 0b1011, 0b1011) == WakeUp{0b1011, 5min});
    CHECK(plan_wake_up({true, true, 1min}, kPins, 0b1011, 0b1011) == WakeUp{0b1011, 1min});
    CHECK(plan_wake_up({false, false, {}}, kPins, 0b1011, 0b1011) == WakeUp{0b0011, 5min});
}

TEST_CASE("the ignition goes on while the TCU falls asleep: it wakes up at once") {
    CHECK(plan_wake_up({true, true, 15min}, kPins, 0b1111, 0b1101) == WakeUp{0b1101, 1s});
    CHECK(plan_wake_up({false, false, {}}, kPins, 0b1111, 0b1101) == WakeUp{0b0101, 1s});
    CHECK(plan_wake_up({true, true, 15min}, kPins, 0b1101, 0b1101) == WakeUp{0b1101, 15min});  // it already was
}

TEST_CASE("a firmware that keeps crashing rests") {
    CHECK_FALSE(rest_after_crashes(0));
    CHECK_FALSE(rest_after_crashes(2));
    CHECK(rest_after_crashes(3) == SleepPlan{false, false, 1h});
}

TEST_CASE("a contact that bounces is not believed") {
    Steady ignition(false);
    CHECK_FALSE(ignition.poll(0ms, true));
    CHECK_FALSE(ignition.poll(40ms, true));
    CHECK_FALSE(ignition.poll(45ms, false));
    CHECK_FALSE(ignition.poll(50ms, true));
    CHECK_FALSE(ignition.poll(99ms, true));
    CHECK(ignition.changing());
    CHECK(ignition.poll(100ms, true));
    CHECK_FALSE(ignition.changing());
    CHECK(ignition.poll(110ms, false));
    CHECK_FALSE(ignition.poll(160ms, false));
}

TEST_CASE("memory that survives a crash is believed only if it is whole") {
    Kept<Memory> kept;
    const auto damage = [&](std::size_t byte) { reinterpret_cast<unsigned char*>(&kept)[byte] ^= 1; };
    for (const int noise : {0x00, 0xA5, 0xFF}) {  // the 12 V was just connected
        std::memset(static_cast<void*>(&kept), noise, sizeof(kept));
        CHECK_FALSE(kept.load());

        Memory memory;
        for (int i = 1; i <= 5; ++i) {
            memory.warning_tries = i;
            kept.store(memory);
            REQUIRE(kept.load());
            CHECK(kept.load()->warning_tries == i);
        }
        CHECK(kept.load()->first_start);

        // A crash while the sixth is written: the fifth is still there.
        const auto before = kept;
        memory.warning_tries = 6;
        kept.store(memory);
        const bool first = std::memcmp(&before, &kept, sizeof(kept) / 2) != 0;
        damage(first ? 0 : sizeof(kept) / 2);
        REQUIRE(kept.load());
        CHECK(kept.load()->warning_tries == 5);
        memory.warning_tries = 7;
        kept.store(memory);
        CHECK(kept.load()->warning_tries == 7);
    }
}

TEST_CASE("another version of the firmware cannot read the kept memory") {
    Kept<int> kept;
    kept.store(5, 1);
    CHECK(kept.load(1) == 5);
    CHECK_FALSE(kept.load(2));
    kept.store(6, 2);
    CHECK(kept.load(2) == 6);
}

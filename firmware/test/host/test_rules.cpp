#include "core/rules.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;

namespace {

const WallTime kNow = *parse_time("2026-12-29T19:00:00Z");
const Command kHeat{Action::kClimateOn, kNow + 5min};
const Command kRefresh{Action::kRefresh, kNow + 5min};
const Conditions kGood{kNow, Battery::kGood, false};

Verdict judge_once(const Command& command, const Conditions& conditions) {
    RateLimiter limiter;
    return judge(command, conditions, limiter);
}

}  // namespace

TEST_CASE("a normal command runs") { CHECK(judge_once(kHeat, kGood).ruling == Ruling::kRun); }

TEST_CASE("an expired command never runs, from the very second it expires") {
    Conditions late = kGood;
    late.now = kHeat.expires_at;
    CHECK(judge_once(kHeat, late).ruling == Ruling::kExpired);
    late.now = kHeat.expires_at - 1s;
    CHECK(judge_once(kHeat, late).ruling == Ruling::kRun);
}

TEST_CASE("a command valid for more than 48 h is refused") {
    Command far = kHeat;
    far.expires_at = *kGood.now + kHorizon;
    CHECK(judge_once(far, kGood).ruling == Ruling::kRun);
    far.expires_at += 1s;
    CHECK(judge_once(far, kGood).reason == Reason::kTooFarAhead);
}

TEST_CASE("without the time, nothing runs") {
    Conditions no_clock = kGood;
    no_clock.now.reset();
    CHECK(judge_once(kRefresh, no_clock).reason == Reason::kClockNotSet);
}

TEST_CASE("a low or unreadable 12 V battery refuses") {
    Conditions low = kGood;
    low.battery = Battery::kVeryLow;
    CHECK(judge_once(kRefresh, low).reason == Reason::kBatteryLow);
    low.battery = Battery::kLow;
    CHECK(judge_once(kRefresh, low).ruling == Ruling::kRun);
    low.battery.reset();
    CHECK(judge_once(kHeat, low).reason == Reason::kBatteryLow);
}

TEST_CASE("with the car on, only a refresh is allowed") {
    Conditions driving = kGood;
    driving.car_on = true;
    CHECK(judge_once(kHeat, driving).reason == Reason::kCarOn);
    CHECK(judge_once(kRefresh, driving).ruling == Ruling::kRun);
}

TEST_CASE("a flood of commands is slowed down") {
    RateLimiter limiter;
    for (int i = 0; i < RateLimiter::kBurst; ++i) CHECK(limiter.try_take(kNow));
    CHECK_FALSE(limiter.try_take(kNow));
    CHECK_FALSE(limiter.try_take(kNow + RateLimiter::kRefill - 1s));
    CHECK(limiter.try_take(kNow + RateLimiter::kRefill));
    CHECK_FALSE(limiter.try_take(kNow + RateLimiter::kRefill));

    SUBCASE("a long rest gives back the whole burst, not more") {
        for (int i = 0; i < RateLimiter::kBurst; ++i) CHECK(limiter.try_take(kNow + 24h));
        CHECK_FALSE(limiter.try_take(kNow + 24h));
    }
    SUBCASE("a clock corrected backwards does not block it for long") {
        CHECK_FALSE(limiter.try_take(kNow - 24h));
        CHECK(limiter.try_take(kNow - 24h + RateLimiter::kRefill));
    }
}

TEST_CASE("a refused command does not use the allowance") {
    RateLimiter limiter;
    Conditions low = kGood;
    low.battery = Battery::kEmpty;
    for (int i = 0; i < 20; ++i) judge(kHeat, low, limiter);
    CHECK(judge(kHeat, kGood, limiter).ruling == Ruling::kRun);
}

TEST_CASE("levels of the 12 V battery") {
    const auto level = [](int mv, Battery previous) { return battery_level(mv, previous); };
    CHECK(level(12000, Battery::kGood) == Battery::kGood);
    CHECK(level(11999, Battery::kGood) == Battery::kLow);
    CHECK(level(11800, Battery::kGood) == Battery::kLow);
    CHECK(level(11799, Battery::kGood) == Battery::kVeryLow);
    CHECK(level(11600, Battery::kGood) == Battery::kVeryLow);
    CHECK(level(11599, Battery::kGood) == Battery::kEmpty);

    // Each level is left 0.3 V above its limit.
    CHECK(level(11899, Battery::kEmpty) == Battery::kEmpty);
    CHECK(level(11900, Battery::kEmpty) == Battery::kVeryLow);
    CHECK(level(12099, Battery::kVeryLow) == Battery::kVeryLow);
    CHECK(level(12100, Battery::kVeryLow) == Battery::kLow);
    CHECK(level(12299, Battery::kLow) == Battery::kLow);
    CHECK(level(12300, Battery::kLow) == Battery::kGood);
    CHECK(level(13800, Battery::kEmpty) == Battery::kGood);  // the car charges it

    CHECK(battery_level({}, Battery::kGood) == Battery::kLow);
    CHECK(battery_level({}, Battery::kEmpty) == Battery::kEmpty);
}

TEST_CASE("opening the configuration is allowed with the car on") {
    Conditions driving = kGood;
    driving.car_on = true;
    CHECK(judge_once({Action::kConfigure, kHeat.expires_at}, driving).ruling == Ruling::kRun);
}

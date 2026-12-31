#include "core/rules.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;

namespace {

const WallTime kNow = *parse_time("2026-12-29T19:00:00Z");
const Command kHeat{Action::kClimateOn, kNow + 5min};
const Command kRefresh{Action::kRefresh, kNow + 5min};
const Conditions kGood{kNow, 12600, false};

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
    low.battery_mv = kMinBatteryMv - 1;
    CHECK(judge_once(kRefresh, low).reason == Reason::kBatteryLow);
    low.battery_mv = kMinBatteryMv;
    CHECK(judge_once(kRefresh, low).ruling == Ruling::kRun);
    low.battery_mv.reset();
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
    low.battery_mv = 11000;
    for (int i = 0; i < 20; ++i) judge(kHeat, low, limiter);
    CHECK(judge(kHeat, kGood, limiter).ruling == Ruling::kRun);
}

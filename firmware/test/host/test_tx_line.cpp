#include "core/tx_line.hpp"

#include <doctest/doctest.h>

#include <vector>

using namespace chlorophyll;

namespace {

// The CAN driver in short: each frame stays on the wire until it is acknowledged or given up.
struct Wire {
    Car car;
    TxLine line;
    Uptime acknowledged_after = 1h;
    std::vector<CanFrame> seen;
    std::vector<Uptime> seen_at;

    void run(Action action) {
        LeafCommand command(action, 0ms);
        for (Uptime now = 0ms; !command.done(); now += 10ms) {
            if (!seen.empty() && now - seen_at.back() >= acknowledged_after) line.finished();
            if (line.stuck(now)) line.finished();
            if (const auto tx = line.next(now)) {
                seen.push_back(tx->frame());
                seen_at.push_back(now);
            }
            if (const auto tx = command.poll(now, car)) line.push(*tx);
        }
    }
};

}  // namespace

TEST_CASE_FIXTURE(Wire, "on a bus where nobody acknowledges, every frame still reaches the wire, in order") {
    run(Action::kChargeStart);
    REQUIRE(seen.size() == 3 + 24);
    CHECK(seen[0].id == 0x68C);
    CHECK(seen[1].id == 0x679);
    CHECK(seen[2].id == 0x5C0);
    for (std::size_t i = 3; i < seen.size(); ++i) CHECK(seen[i] == CanFrame{0x56E, 1, {0x66}});
    for (std::size_t i = 2; i < seen.size(); ++i) CHECK(seen_at[i] - seen_at[i - 1] >= 100ms);
}

TEST_CASE_FIXTURE(Wire, "on a bus that acknowledges, frames leave without delay") {
    acknowledged_after = 0ms;
    run(Action::kChargeStart);
    REQUIRE(seen.size() == 3 + 24);
    CHECK(seen_at[2] - seen_at[1] == 10ms);
    CHECK(seen_at[3] - seen_at[2] == 100ms);
}

TEST_CASE_FIXTURE(Wire, "frames that wait are forgotten with the command") {
    LeafCommand command(Action::kRefresh, 0ms);
    const auto frame = command.poll(1s, car);
    REQUIRE(frame);
    for (int i = 0; i < 10; ++i) line.push(*frame);
    CHECK(line.next(1s));
    CHECK_FALSE(line.next(1s));  // one at a time
    CHECK_FALSE(line.stuck(1099ms));
    CHECK(line.stuck(1100ms));
    line.clear();
    CHECK_FALSE(line.stuck(2s));
    CHECK_FALSE(line.next(2s));
}

// Damaged messages must never crash the TCU, nor give a command that breaks the rules.
// Useful above all with -DSANITIZE=ON.

#include "core/queue.hpp"

#include <doctest/doctest.h>

#include <random>

using namespace chlorophyll;

TEST_CASE("randomly damaged commands") {
    const std::string good = R"({"v":1,"id":"7f3c9a","action":"climate_on","not_before":"2026-12-29T19:00:00Z",)"
                             R"("expires_at":"2026-12-29T19:30:00Z","more":[{"a":null},1.5e3,"\u00e9"]})";
    REQUIRE(parse_command(good));

    std::mt19937 random(2015);  // always the same sequence
    const auto below = [&](std::size_t limit) { return random() % limit; };
    int accepted = 0;
    for (int i = 0; i < 20000; ++i) {
        std::string json = good;
        for (auto changes = 1 + below(4); changes > 0; --changes) {
            const auto at = below(json.size());
            switch (below(3)) {
                case 0: json[at] = static_cast<char>(random()); break;
                case 1: json.erase(at, 1 + below(20)); break;
                case 2: json.insert(at, json.substr(below(json.size()), below(20))); break;
            }
        }
        if (const auto command = parse_command(json)) {
            ++accepted;
            CHECK(command->id.size() <= kMaxIdSize);
            CHECK((!command->not_before || *command->not_before < command->expires_at));
        }
        CommandQueue::from_json(R"({"started":)" + json + R"(,"waiting":[)" + json + "]}");
    }
    CHECK(accepted > 0);
}

#include "core/queue.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;

namespace {

using Added = CommandQueue::Added;

const WallTime kNow = *parse_time("2026-12-29T19:00:00Z");

Command command(std::string id, std::optional<WallTime> not_before = {}) {
    return {Action::kRefresh, kNow + 1h, not_before, std::move(id)};
}

std::string run_next(CommandQueue& queue, WallTime now) {
    const auto started = queue.start_next(now);
    queue.finish_started("end");
    return started ? started->id : "none";
}

}  // namespace

TEST_CASE("commands run in the order received") {
    CommandQueue queue;
    CHECK(run_next(queue, kNow) == "none");
    CHECK(queue.add(command("a")) == Added::kNew);
    CHECK(queue.add(command("b")) == Added::kNew);
    CHECK(run_next(queue, kNow) == "a");
    CHECK(run_next(queue, kNow) == "b");
    CHECK(queue.empty());
}

TEST_CASE("a command delivered twice runs once: waiting, running, finished, and after a restart") {
    CommandQueue queue;
    queue.add(command("a"));
    CHECK(queue.add(command("a")) == Added::kKnown);
    queue.start_next(kNow);
    CHECK(queue.add(command("a")) == Added::kKnown);
    queue.finish_started("end");
    CHECK(queue.add(command("a")) == Added::kKnown);
    CHECK(CommandQueue::from_json(queue.to_json()).add(command("a")) == Added::kKnown);
    CHECK(queue.empty());

    for (const char* id : {"b", "c", "d", "e", "f", "g", "h", "i"}) {  // only the last eight are remembered
        queue.add(command(id));
        run_next(queue, kNow);
    }
    CHECK(queue.add(command("b")) == Added::kKnown);
    CHECK(queue.add(command("a")) == Added::kNew);
}

TEST_CASE("commands may arrive while another one runs") {
    CommandQueue queue;
    queue.add(command("planned", kNow + 1min));
    queue.add(command("a"));
    CHECK(queue.start_next(kNow)->id == "a");
    for (int i = 0; i < 6; ++i) queue.add(command(std::to_string(i)));
    CHECK(queue.started()->id == "a");
    queue.finish_started("end");  // even if the planned one has become due
    CHECK(run_next(queue, kNow + 1min) == "planned");
}

TEST_CASE("a full queue refuses") {
    CommandQueue queue;
    for (std::size_t i = 0; i < CommandQueue::kCapacity; ++i) CHECK(queue.add(command(std::to_string(i))) == Added::kNew);
    CHECK(queue.add(command("one more")) == Added::kFull);
    CHECK(queue.add(command("0")) == Added::kKnown);
}

TEST_CASE("planned commands always leave room for immediate ones") {
    CommandQueue queue;
    for (std::size_t i = 0; i < CommandQueue::kMaxPlanned; ++i) {
        CHECK(queue.add(command(std::to_string(i), kNow + 30min)) == Added::kNew);
    }
    CHECK(queue.add(command("one more", kNow + 30min)) == Added::kFull);
    CHECK(queue.add(command("now")) == Added::kNew);
}

TEST_CASE("a planned command waits without holding back the others") {
    CommandQueue queue;
    queue.add(command("late", kNow + 40min));
    queue.add(command("planned", kNow + 30min));
    CHECK(queue.next_planned() == kNow + 30min);
    CHECK_FALSE(queue.has_due(kNow));
    queue.add(command("now"));
    CHECK(queue.has_due(kNow));
    CHECK(run_next(queue, kNow) == "now");
    CHECK(run_next(queue, kNow + 30min - 1s) == "none");
    CHECK(run_next(queue, kNow + 30min) == "planned");
    CHECK(queue.next_planned() == kNow + 40min);
}

TEST_CASE("without the time, planned commands wait") {
    CommandQueue queue;
    queue.add(command("planned", kNow + 30min));
    CHECK_FALSE(queue.has_due({}));
    CHECK_FALSE(queue.start_next({}));
    queue.add(command("now"));
    CHECK(queue.has_due({}));
    CHECK(queue.start_next({})->id == "now");
}

TEST_CASE("a command too far ahead comes out at once, to be refused") {
    CommandQueue queue;
    queue.add({Action::kRefresh, kNow + 48h + 1s, kNow + 24h, "far"});
    CHECK(queue.start_next(kNow)->id == "far");
    CommandQueue other;
    other.add({Action::kRefresh, kNow + 48h, kNow + 24h, "near"});
    CHECK_FALSE(other.start_next(kNow));
}

TEST_CASE("a result is kept, restarts included, until the broker has it") {
    CommandQueue queue;
    for (int i = 0; i < 9; ++i) {
        queue.add(command(std::to_string(i)));
        queue.start_next(kNow);
        queue.finish_started("end of " + std::to_string(i));
        if (i == 3) queue.delivered("end of 3");
    }
    CommandQueue restored = CommandQueue::from_json(queue.to_json());
    REQUIRE(restored.finished().size() == CommandQueue::kRemembered);
    CHECK(restored.finished()[0].result == "end of 0");  // number 3, delivered, made room
    CHECK(restored.finished()[3].result == "end of 4");
    restored.delivered("end of 4");
    restored.delivered("unknown");
    CHECK(restored.finished()[3].result.empty());
    CHECK(restored.finished()[4].result == "end of 5");
    CHECK(restored.add(command("4")) == Added::kKnown);
}

TEST_CASE("a restart loses nothing") {
    CommandQueue queue;
    const Command full{Action::kClimateOn, kNow + 1h, kNow + 30min, R"(quote " and é)"};
    queue.add(full);
    queue.add(command(""));
    CommandQueue restored = CommandQueue::from_json(queue.to_json());
    CHECK(restored.to_json() == queue.to_json());
    CHECK(run_next(restored, kNow) == "");
    CHECK(restored.start_next(kNow + 30min) == full);
}

TEST_CASE("a command that was running is known as such after a restart") {
    CommandQueue queue;
    queue.add(command("a"));
    queue.add(command("b"));
    queue.start_next(kNow);

    CommandQueue restored = CommandQueue::from_json(queue.to_json());
    CHECK(restored.started()->id == "a");
    restored.finish_started("end");
    CHECK_FALSE(restored.started());
    CHECK(run_next(restored, kNow) == "b");
}

TEST_CASE("damaged storage gives an empty queue, not a crash") {
    for (const char* json : {"", "{", "null", "{}", "[]", "[1, null, {}]", R"({"waiting":[1,null,{"action":"unlock"}]})",
                             R"({"waiting":{},"started":3,"finished":"x"})"}) {
        CAPTURE(json);
        CommandQueue queue = CommandQueue::from_json(json);
        CHECK(queue.empty());
        CHECK_FALSE(queue.started());
    }
}

TEST_CASE("a queue read from storage respects the limits") {
    std::string json = R"({"waiting":[)";
    for (int i = 0; i < 20; ++i) {
        json += std::string(i ? "," : "") + R"({"action":"refresh","expires_at":"2026-12-29T20:00:00Z","id":")" +
                std::to_string(i) + "\"}";
    }
    CHECK(CommandQueue::from_json(json + "]}").size() == CommandQueue::kCapacity);
}

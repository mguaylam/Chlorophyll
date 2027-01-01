#include "core/leaf_command.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <functional>
#include <vector>

using namespace chlorophyll;

namespace {

constexpr CanFrame kKeepAwake{0x50B, 7, {0, 0, 0, 0xC0}};
constexpr CanFrame kGoToSleep{0x50B, 7, {0, 0, 0, 0x00}};
constexpr CanFrame kHeating{0x54B, 8, {0x10, 0x4B}};
constexpr CanFrame kCharging{0x390, 8, {0, 0, 0, 0x28, 0, 4 << 1}};
constexpr CanFrame kClimateOff{0x54B, 8, {0x10, 0x08}};

struct Sent {
    Uptime at;
    CanFrame frame;
};

// Runs a command on a small scripted car, 10 ms at a time.
struct Bench {
    Car car;
    Uptime now = 100s;
    std::vector<Sent> sent;
    std::function<void()> car_does = [] {};  // every 100 ms

    LeafCommand run(Action action, Uptime limit = 60s) {
        const Uptime start = now;
        LeafCommand command(action, now);
        while (!command.done() && now - start < limit) {
            if (now.count() % 100 == 0) car_does();
            if (const auto tx = command.poll(now, car)) sent.push_back({now - start, tx->frame()});
            now += 10ms;
        }
        return command;
    }
    void receive(const CanFrame& frame) { car.on_frame(frame, now); }
    int count(std::uint8_t request) const {
        return static_cast<int>(std::ranges::count_if(
            sent, [&](const Sent& s) { return s.frame.id == 0x56E && s.frame.data[0] == request; }));
    }
    bool was_sent(std::uint16_t id) const {
        return std::ranges::contains(sent, id, [](const Sent& s) { return s.frame.id; });
    }
};

}  // namespace

TEST_CASE_FIXTURE(Bench, "climate on, from a sleeping car to the confirmation") {
    car_does = [&] {
        if (!was_sent(0x68C)) return;
        receive(kKeepAwake);
        receive(count(0x4E) >= 5 ? kHeating : kClimateOff);
    };
    const auto command = run(Action::kClimateOn);

    CHECK(command.progress() == LeafCommand::Progress::kConfirmed);
    REQUIRE(sent.size() == 1 + 24 + 1);
    CHECK(sent[0].frame == CanFrame{0x68C, 1, {}});
    CHECK(count(0x4E) == 24);
    for (int i = 2; i <= 24; ++i) CHECK(sent[i].at - sent[i - 1].at == 100ms);
    CHECK(sent[25].frame == CanFrame{0x56E, 1, {0x46}});
    CHECK(sent[25].at - sent[23].at == 1s);
}

TEST_CASE_FIXTURE(Bench, "the other wake-up frames are used only without an answer") {
    car_does = [&] {
        if (was_sent(0x5C0)) receive(kKeepAwake), receive(kClimateOff);
    };
    const auto command = run(Action::kClimateOff);
    CHECK(command.progress() == LeafCommand::Progress::kConfirmed);
    CHECK(sent[0].frame.id == 0x68C);
    CHECK(sent[1].frame == CanFrame{0x679, 1, {}});
    CHECK(sent[1].at == 1s);
    CHECK(sent[2].frame == CanFrame{0x5C0, 8, {}});
    CHECK(count(0x56) == 24);
    CHECK(count(0x46) == 0);
}

TEST_CASE_FIXTURE(Bench, "a car that never answers gets each request once, not more") {
    const auto command = run(Action::kClimateOn);
    CHECK(command.progress() == LeafCommand::Progress::kFailed);
    CHECK(command.failure() == Reason::kNoAnswer);
    CHECK(sent.size() == 3 + 24 + 1);
    CHECK(now - 100s < 15s);
}

TEST_CASE_FIXTURE(Bench, "a car that stays silent until the request still obeys") {
    car_does = [&] {
        if (count(0x4E) >= 3) receive(kKeepAwake), receive(kHeating);
    };
    const auto command = run(Action::kClimateOn);
    CHECK(command.progress() == LeafCommand::Progress::kConfirmed);
    REQUIRE(was_sent(0x5C0));
    CHECK(sent[3].at - sent[2].at == 100ms);
    CHECK(count(0x4E) == 24);
}

TEST_CASE_FIXTURE(Bench, "without an answer, the request stops as soon as the car asks for sleep") {
    int orders = 0;
    car_does = [&] {
        if (count(0x4E) == 3 && ++orders <= 5) receive(kGoToSleep);
    };
    run(Action::kClimateOn);
    CHECK(sent[5].frame.id == 0x56E);
    CHECK(sent[6].frame.id == 0x68C);  // woken again, once, after its sleep
    CHECK(sent[6].at - sent[5].at > 1s);
}

TEST_CASE_FIXTURE(Bench, "once the car answered, a quiet bus stops the request again") {
    car_does = [&] {
        if (count(0x4E) == 3) receive(kKeepAwake);
    };
    run(Action::kClimateOn);
    CHECK(sent[8].frame.id == 0x68C);
}

TEST_CASE_FIXTURE(Bench, "a car that talks without saying whether it stays awake gets the normal time to confirm") {
    Uptime all_sent{};
    car_does = [&] {
        if (count(0x4E) < 24) return;
        if (all_sent == 0ms) all_sent = now;
        receive(now - all_sent < 10s ? kClimateOff : kHeating);
    };
    CHECK(run(Action::kClimateOn).progress() == LeafCommand::Progress::kConfirmed);
}

TEST_CASE_FIXTURE(Bench, "a car that only answers after the last request") {
    Uptime all_sent{};
    std::vector<CanFrame> answer;
    car_does = [&] {
        if (count(0x66) < 24) return;
        if (all_sent == 0ms) all_sent = now;
        if (now - all_sent < 5s) return;
        receive(kKeepAwake);
        for (const CanFrame& frame : answer) receive(frame);
    };
    SUBCASE("and obeys") {
        answer = {kCharging};
        CHECK(run(Action::kChargeStart).progress() == LeafCommand::Progress::kConfirmed);
    }
    SUBCASE("and does not obey: it did wake up") {
        CHECK(run(Action::kChargeStart).failure() == Reason::kNotConfirmed);
    }
}

TEST_CASE_FIXTURE(Bench, "a refresh has nothing to send to a silent car") {
    CHECK(run(Action::kRefresh).failure() == Reason::kNoAnswer);
    CHECK(sent.size() == 3);
}

TEST_CASE_FIXTURE(Bench, "an awake car is not woken again") {
    receive(kKeepAwake);
    car_does = [&] {
        receive(kKeepAwake);
        receive(kCharging);
    };
    const auto command = run(Action::kChargeStart);
    CHECK(command.progress() == LeafCommand::Progress::kConfirmed);
    CHECK(sent.size() == 24);
    CHECK(count(0x66) == 24);
}

TEST_CASE_FIXTURE(Bench, "nothing is sent once the car asks for sleep; it is woken again, once") {
    receive(kKeepAwake);
    int orders = 0;
    car_does = [&] {
        if (count(0x4E) < 10) return receive(kKeepAwake);
        if (!was_sent(0x68C)) {
            if (++orders <= 5) receive(kGoToSleep);  // then silence
            return;
        }
        receive(kKeepAwake), receive(kHeating);
    };
    SUBCASE("then it works") {
        CHECK(run(Action::kClimateOn).progress() == LeafCommand::Progress::kConfirmed);
        CHECK(sent[9].at + 1s < sent[10].at);
        CHECK(sent[10].frame.id == 0x68C);
        CHECK(count(0x4E) == 10 + 24);
    }
    SUBCASE("it goes to sleep again") {
        car_does = [&] {
            const int n = count(0x4E);
            if (n < 10 || (n < 20 && was_sent(0x68C))) receive(kKeepAwake);
        };
        CHECK(run(Action::kClimateOn).failure() == Reason::kCarAsleep);
        CHECK(count(0x4E) < 26);
    }
}

TEST_CASE_FIXTURE(Bench, "a TCU that just started listens before it sends anything") {
    now = 0s;
    SUBCASE("the bus is awake") {
        car_does = [&] {
            if (now >= 500ms) receive(kKeepAwake), receive(kHeating);
        };
        CHECK(run(Action::kClimateOn).progress() == LeafCommand::Progress::kConfirmed);
        CHECK_FALSE(was_sent(0x68C));
    }
    SUBCASE("the bus was told to sleep") {
        car_does = [&] {
            if (now >= 100ms && now < 800ms) receive(kGoToSleep);
        };
        run(Action::kClimateOn);
        CHECK(sent[0].frame.id == 0x68C);
        CHECK(sent[0].at >= 1700ms);
    }
}

TEST_CASE_FIXTURE(Bench, "the frame that ends a climate request is dropped if the car asks for sleep first") {
    receive(kKeepAwake);
    car_does = [&] { receive(count(0x4E) < 24 ? kKeepAwake : kGoToSleep); };
    run(Action::kClimateOn);
    CHECK(sent.size() == 24);
    CHECK(count(0x46) == 0);
}

TEST_CASE_FIXTURE(Bench, "nothing more is sent on a bus that went quiet") {
    receive(kKeepAwake);
    run(Action::kClimateOn);
    CHECK(sent[1].frame.id == 0x56E);  // the quiet lasts 200 ms
    CHECK(sent[2].frame.id == 0x68C);  // one more try, from the start
    CHECK(count(0x4E) == 2 + 24);
}

TEST_CASE_FIXTURE(Bench, "a car falling asleep is left alone, then woken") {
    receive(kGoToSleep);
    car_does = [&] {
        if (was_sent(0x68C)) receive(kKeepAwake), receive(kClimateOff);
    };
    const auto command = run(Action::kClimateOff);
    CHECK(command.progress() == LeafCommand::Progress::kConfirmed);
    CHECK(sent[0].at == 1s);
}

TEST_CASE_FIXTURE(Bench, "a car that always asks for sleep does not hold the TCU forever") {
    car_does = [&] { receive(kGoToSleep); };
    const auto command = run(Action::kClimateOn);
    CHECK(command.failure() == Reason::kNoAnswer);
    CHECK(sent.empty());
}

TEST_CASE_FIXTURE(Bench, "sent is not confirmed: only the car can confirm") {
    car_does = [&] { receive(kKeepAwake), receive(kClimateOff); };
    const auto command = run(Action::kClimateOn);
    CHECK(command.failure() == Reason::kNotConfirmed);
}

TEST_CASE_FIXTURE(Bench, "a value from before the request does not confirm it") {
    for (int i = 0; i < 15; ++i) now += 100ms, receive(kHeating);
    car_does = [&] { receive(kKeepAwake); };
    CHECK(run(Action::kClimateOn).failure() == Reason::kNotConfirmed);
}

TEST_CASE_FIXTURE(Bench, "nor for the other requests") {
    for (int i = 0; i < 15; ++i) now += 100ms, receive(kClimateOff), receive(kCharging);
    car_does = [&] { receive(kKeepAwake); };
    CHECK(run(Action::kClimateOff).failure() == Reason::kNotConfirmed);
    CHECK(run(Action::kChargeStart).failure() == Reason::kNotConfirmed);
}

TEST_CASE_FIXTURE(Bench, "how long the TCU waits") {
    const auto duration = [&](Action action) {
        const Uptime start = now;
        run(action);
        return now - start;
    };
    CHECK(duration(Action::kRefresh) == 3s + 10ms);  // no answer
    receive(kGoToSleep);
    car_does = [&] { receive(kGoToSleep); };
    CHECK(duration(Action::kRefresh) == 10s + 10ms);  // neither awake nor asleep
    receive(kKeepAwake);
    car_does = [&] { receive(kKeepAwake); };
    CHECK(duration(Action::kRefresh) == 10s + 10ms);  // no values
    CHECK(duration(Action::kChargeStart) == 2300ms + 30s + 10ms);
}

TEST_CASE_FIXTURE(Bench, "refresh wakes the car and waits for valid values") {
    car_does = [&] {
        if (sent.empty()) return;
        receive(kKeepAwake);
        receive({0x55B, 8, {0x85, 0x80}});
        receive({0x5BC, 8, {0x1D, 0x80, 0, 0, 82 << 1}});
    };
    const auto command = run(Action::kRefresh);
    CHECK(command.progress() == LeafCommand::Progress::kConfirmed);
    CHECK(sent.size() == 1);
    CHECK(count(0x46) == 0);
}

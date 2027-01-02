#pragma once

// A parked Leaf, a cellular modem, a Wi-Fi network and an MQTT broker, small enough to read in one go.
// They follow docs/leaf-2015.md, docs/cellular-wake.md and docs/mqtt.md, not a real car: what those
// pages mark as unknown is unknown here too. The network is as unkind as a real one: messages take time,
// and those on their way are lost with the connection, at deep sleep and when the power is cut.

#include "core/link.hpp"
#include "core/tcu.hpp"

#include <algorithm>
#include <array>
#include <deque>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace chlorophyll::sim {

constexpr Uptime kStep = 10ms;

class Leaf {
public:
    bool wakes_up_by_itself = false;     // answers 0x68C, the factory TCU's frame
    bool wakes_up_with_fallback = true;  // answers 0x5C0
    bool wakes_up_with_request = false;  // after 0x5C0, silent until the request: seen on a 2015 car
    bool obeys = true;
    bool kept_awake_by_any_frame = false;  // not seen on a car: the worst one for its battery

    int frames_received = 0;
    int requests_received = 0;
    std::vector<std::pair<Uptime, std::uint8_t>> presence;  // `46` and `86`, on the same identifier
    std::vector<std::string> mistakes;  // what a TCU must never do

    void receive(const CanFrame& frame, Uptime now) {
        ++frames_received;
        if (frame.id == 0x5C0) listens_until_ = now + 4s;
        const bool request_wakes = wakes_up_with_request && now < listens_until_;
        if (frame.id == 0x56E && !awake_ && request_wakes) wake(now);
        if (frame.id == 0x56E) return request(frame.data[0], now);
        const bool answers = (frame.id == 0x68C && wakes_up_by_itself) || (frame.id == 0x5C0 && wakes_up_with_fallback);
        if (!awake_ && answers) wake(now);
    }

    void switch_on(bool on, Uptime now) {
        ignition_ = on;
        if (on && !awake_) wake(now);
        if (!on) keep_until_ = now + 10s;
    }

    // The frames of the last 10 ms.
    std::vector<CanFrame> run(Uptime now) {
        if (!awake_) return {};
        if (now >= heats_until_) heating_ = false;
        const bool keep = ignition_ || heating_ || now < keep_until_;
        if (keep) sleep_at_ = now + 900ms;
        if (now >= sleep_at_) awake_ = false;
        if (!awake_) return {};

        const bool settled = now - woke_at_ >= 1s;
        const auto high = [&](int value) { return static_cast<std::uint8_t>(settled ? value >> 2 : 0xFF); };
        const auto low = [&](int value) { return static_cast<std::uint8_t>(settled ? value << 6 : 0xC0); };
        const std::array<CanFrame, 5> frames{{
            {0x50B, 7, {0, 0, 0, static_cast<std::uint8_t>(keep ? 0xC0 : 0x00)}},
            {0x55B, 8, {high(534), low(534)}},
            {0x5BC, 8, {high(118), low(118), 0, 0, 82 << 1}},
            {0x390, 8, {0, 0, 0, static_cast<std::uint8_t>(charging_ ? 0x28 : 0), 0, static_cast<std::uint8_t>(charging_ ? 4 << 1 : 8 << 1)}},
            {0x54B, 8, {0x10, static_cast<std::uint8_t>(heating_ ? 0x4B : 0x08)}},
        }};
        // Each one every 100 ms, but not at the same time.
        const auto turn = static_cast<std::size_t>(now.count() % 100 / 10);
        if (turn == 0) asks_for_sleep_ = !keep;
        return turn % 2 == 0 ? std::vector{frames[turn / 2]} : std::vector<CanFrame>{};
    }

    bool awake() const { return awake_; }
    bool heating() const { return heating_; }
    bool charging() const { return charging_; }

private:
    void wake(Uptime now) {
        awake_ = true;
        asks_for_sleep_ = false;
        woke_at_ = now;
        keep_until_ = now + 8s;
        sleep_at_ = keep_until_;
    }

    void request(std::uint8_t value, Uptime now) {
        if (!awake_ && now >= listens_until_) mistakes.push_back("request to a sleeping car");
        if (asks_for_sleep_) mistakes.push_back("request after the car asked for sleep");
        if (value == 0x46 || value == 0x86) {
            presence.emplace_back(now, value);
            if (kept_awake_by_any_frame) keep_until_ = now + 8s;
            return;
        }
        ++requests_received;
        keep_until_ = now + 8s;
        if (!obeys) return;
        if (value == 0x4E) heating_ = true, heats_until_ = now + 15min;
        if (value == 0x56) heating_ = false;
        if (value == 0x66) charging_ = true;
    }

    bool awake_ = false, ignition_ = false, heating_ = false, charging_ = false, asks_for_sleep_ = false;
    Uptime woke_at_{}, heats_until_{}, keep_until_{}, sleep_at_{}, listens_until_{};
};

// Holds the messages of `cmd` for the car's own client, and rings the doorbell.
class Broker {
public:
    std::vector<std::string> results, states, alerts, batteries;

    std::vector<std::string>& received(Outside::Topic topic) {
        switch (topic) {
            case Outside::Topic::kResult: return results;
            case Outside::Topic::kState: return states;
            case Outside::Topic::kAlert: return alerts;
            case Outside::Topic::kBattery: return batteries;
        }
        std::unreachable();
    }

    void publish_command(std::string message) {
        waiting_.push_back(std::move(message));
        ring_ = true;
    }
    bool rings() const { return ring_; }
    bool take_ring() { return std::exchange(ring_, false); }
    std::deque<std::string>& waiting() { return waiting_; }

    std::vector<std::string> statuses() const {
        std::vector<std::string> found;
        for (const std::string& result : results) {
            const auto start = result.find(R"("status":")") + 10;
            found.push_back(result.substr(start, result.find('"', start) - start));
        }
        return found;
    }

private:
    std::deque<std::string> waiting_;  // QoS 1, persistent session: removed once acknowledged
    bool ring_ = false;
};

// The whole TCU in its world. run() moves the time forward, deep sleep and restarts included.
class World : public Outside {
public:
    const WallTime start = *parse_time("2026-12-29T19:00:00Z");
    Leaf car;
    Broker broker;
    bool cellular = true;     // coverage
    bool wifi = false;        // known network in range
    bool bells_work = true;
    std::optional<int> battery_mv = 12600;
    bool ignition = false;
    bool answer_car = true;
    bool unit_on = false;  // the navigation unit

    bool flash_works = true;
    Uptime modem_starts = 15s;
    Uptime unstable{};  // if not zero, the connection drops this long after each success

    int wake_ups = 0;
    Uptime awake_for{};  // total
    Link last_link = Link::kNone;
    std::optional<SleepPlan> plan;

    World() { boot(true); }

    WallTime time() const { return start + std::chrono::floor<std::chrono::seconds>(now_); }
    Uptime now() const { return now_; }
    bool asleep() const { return !tcu_; }

    std::string command(std::string_view action, std::chrono::seconds valid = 5min) const {
        return R"({"action":")" + std::string(action) + R"(","expires_at":")" + format_time(time() + valid) + R"("})";
    }

    void run(Uptime duration) {
        for (const Uptime end = now_ + duration; now_ < end;) step(end);
    }

    // False if it did not happen in time.
    bool run_until(auto condition, Uptime limit) {
        for (const Uptime end = now_ + limit; now_ < end;) {
            if (condition()) return true;
            step(end);
        }
        return condition();
    }

    void set_ignition(bool on) {
        ignition = on;
        car.switch_on(on, now_);
    }

    void cut_power() { boot(true); }

private:
    static constexpr Uptime kCellularConnects = 6s, kWifiConnects = 3s, kBellDelay = 2s;
    static constexpr Uptime kClockComes = 2s, kOneWay = 300ms, kReconnects = 2s;

    void boot(bool cold) {
        ++wake_ups;
        if (cold) {
            memory_ = {};
            clock_set_ = false;
            modem_since_ = now_;
        } else if (!plan || !plan->modem_on) {
            modem_since_ = now_;
        }
        booted_ = now_;
        disconnect();
        transmit_allowed_ = true;  // the TCU itself must forbid it
        tcu_ = std::make_unique<Tcu>(*this, memory_, flash_);
        links_ = LinkSelector(0ms);
        wifi_since_.reset();
    }

    bool doorbell_ready() const { return cellular && now_ - modem_since_ >= modem_starts; }

    void disconnect() {
        on_their_way_.clear();
        command_acknowledged_at_.reset();
        connected_since_.reset();
    }

    void step(Uptime end) {
        // Everybody sleeps: go faster, but never past the next event.
        const bool quiet = asleep() && !car.awake() && !ignition && !bell_at_ && !broker.rings();
        now_ = quiet ? std::max(now_ + kStep, std::min({now_ + 1min, end, wake_at_})) : now_ + kStep;
        for (const CanFrame& frame : car.run(now_)) {
            if (tcu_) tcu_->on_frame(frame, now_ - booted_);
        }
        if (broker.take_ring() && bells_work) bell_at_ = now_ + kBellDelay;
        const bool bell = bell_at_ && now_ >= *bell_at_;
        if (bell) bell_at_.reset();

        if (asleep()) {
            const bool rung = bell && plan && plan->bell_on && cellular;
            if (rung || car.awake() || ignition || now_ >= wake_at_) {
                boot(false);
                if (rung) tcu_->on_bell(clock_set_ ? std::optional(time()) : std::nullopt);
            }
            return;
        }

        const Uptime up = now_ - booted_;
        const bool cellular_up = cellular && up >= kCellularConnects && now_ - modem_since_ >= modem_starts;
        if (links_.wifi_wanted() && !wifi_since_) wifi_since_ = up;
        const bool wifi_up = wifi && wifi_since_ && up - *wifi_since_ >= kWifiConnects;
        const Link link = links_.poll(up, cellular_up, wifi_up, connected_since_.has_value());
        if (link == Link::kNone || now_ < reconnects_at_) {
            disconnect();
        } else {
            last_link = link;
            if (!connected_since_) connected_since_ = now_;
            if (now_ - *connected_since_ >= kClockComes) clock_set_ = true;
            if (unstable > 0s && now_ - *connected_since_ >= unstable) drop_connection();
        }

        Tcu::Inputs inputs{up, clock_set_ ? std::optional(time()) : std::nullopt, battery_mv, ignition,
                           connected_since_.has_value()};
        inputs.answer_car = answer_car;
        inputs.serves_unit = unit_on;
        if (inputs.connected) exchange_messages(inputs);
        tcu_->poll(inputs);

        awake_for += kStep;
        if (tcu_->may_sleep(inputs)) {
            plan = tcu_->plan_sleep(inputs, doorbell_ready());
            tcu_->on_sleep(inputs);
            wake_at_ = plan->duration ? now_ + *plan->duration : Uptime::max();
            tcu_.reset();
            disconnect();
        }
    }

    void drop_connection() {
        disconnect();
        reconnects_at_ = now_ + kReconnects;
    }

    void exchange_messages(const Tcu::Inputs& inputs) {
        // To the broker, then its acknowledgement.
        for (Message& message : on_their_way_) {
            if (now_ - message.sent_at == kOneWay) broker.received(message.topic).push_back(message.text);
        }
        while (!on_their_way_.empty() && now_ - on_their_way_.front().sent_at >= 2 * kOneWay) {
            tcu_->on_published(on_their_way_.front().number);
            on_their_way_.pop_front();
        }

        // From the broker. It keeps a command until the acknowledgement arrives.
        if (command_acknowledged_at_) {
            if (now_ - *command_acknowledged_at_ < kOneWay) return;
            broker.waiting().pop_front();
            command_acknowledged_at_.reset();
        } else if (!broker.waiting().empty()) {
            if (tcu_->on_command(broker.waiting().front(), inputs.time)) {
                command_acknowledged_at_ = now_;
            } else {
                drop_connection();
            }
        }
    }

    std::optional<int> publish(Topic topic, const std::string& text) override {
        if (!connected_since_) return std::nullopt;
        on_their_way_.push_back({topic, text, ++last_number_, now_});
        return last_number_;
    }
    bool save_queue(std::string_view json) override {
        if (flash_works) flash_ = json;
        return flash_works;
    }
    void allow_transmit(bool allowed) override { transmit_allowed_ = allowed; }
    void transmit(const TxFrame& frame) override {
        if (!transmit_allowed_) car.mistakes.push_back("frame sent with the transceiver in standby");
        car.receive(frame.frame(), now_);
    }

    Uptime now_{};
    Uptime booted_{};
    Uptime modem_since_{};
    Uptime wake_at_{};
    std::optional<Uptime> bell_at_;
    std::optional<Uptime> wifi_since_;
    LinkSelector links_{0ms};
    bool clock_set_ = false;
    std::optional<Uptime> connected_since_;
    Uptime reconnects_at_{};
    std::optional<Uptime> command_acknowledged_at_;
    int last_number_ = 0;
    bool transmit_allowed_ = false;

    std::string flash_;
    Memory memory_;
    struct Message {
        Topic topic;
        std::string text;
        int number;
        Uptime sent_at;
    };
    std::deque<Message> on_their_way_;
    std::unique_ptr<Tcu> tcu_;
};

}  // namespace chlorophyll::sim

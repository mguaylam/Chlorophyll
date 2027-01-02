#pragma once

#include "core/leaf.hpp"
#include "core/leaf_command.hpp"
#include "core/messages.hpp"
#include "core/gateway.hpp"
#include "core/parking.hpp"
#include "core/presence.hpp"
#include "core/queue.hpp"
#include "core/rules.hpp"
#include "core/service.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace chlorophyll {

// What the TCU does to the outside. Written once for the board, once for the simulation.
class Outside {
public:
    enum class Topic { kResult, kState, kAlert, kBattery };

    // Called only while connected. Returns a number to give back to Tcu::on_published() once the broker
    // has the message (QoS 1), or nothing if it cannot be taken now. The Tcu keeps the message until
    // then, and publishes it again after a disconnection: the MQTT client may forget it.
    // Must never wait for the MQTT client: it waits for the Tcu while it hands over a command.
    virtual std::optional<int> publish(Topic topic, const std::string& message) = 0;

    // Writes to flash, and returns once it is there. False if that failed. Up to about 10 kB: in NVS, a
    // blob, not a string.
    virtual bool save_queue(std::string_view json) = 0;

    // False: the CAN controller only listens, and sends nothing at all. False must also drop the frames
    // still in the driver, or an old one would leave with the next command.
    virtual void allow_transmit(bool allowed) = 0;

    // The number of attempts must be limited: nobody acknowledges a frame on a sleeping bus, and the
    // controller would repeat it without end.
    virtual void transmit(const TxFrame& frame) = 0;

protected:
    ~Outside() = default;
};

// Kept in RTC memory during deep sleep, lost when the 12 V is disconnected. Plain data only.
// To be stored in a Kept<Memory> after each poll(), and given back at the next start.
struct Memory {
    struct State {
        CarState car;
        std::optional<int> battery_mv;
        WallTime at;
    };

    struct Warning {
        Alert alert;
        std::optional<int> battery_mv;
        std::optional<WallTime> at;
    };

    struct Notification {
        Notice notice;
        bool quick;
        std::optional<int> soc_permille;
        std::optional<WallTime> at;
    };

    RateLimiter commands;
    RateLimiter bells;
    std::optional<WallTime> last_use{};   // of the car, or of a command
    std::optional<State> unsent_state{};  // the latest one, until the broker has it
    std::optional<Warning> unsent_warning{};
    std::optional<Notification> unsent_notice{};  // the latest one
    int warning_tries = 0;  // sleeps with an empty battery and this warning still unsent
    Battery battery = Battery::kGood;
    DataBudget unit_data{};  // of the navigation unit
    bool first_start = true;
    bool configuring = false;  // set before a restart asked by the configuration page: it opens again
    int sleeps_without_time = 0;
};
static_assert(std::is_trivially_copyable_v<Memory>);

// Ties the parts together: commands in, results and state out, one command at a time on the car.
// All calls must come from the same task, or be protected by the same lock.
class Tcu {
public:
    struct Inputs {
        Uptime now;
        std::optional<WallTime> time;   // empty until the network gave it
        std::optional<int> battery_mv;  // empty if it cannot be read
        bool ignition;
        bool connected;          // to the broker
        bool configured = true;  // the settings of the broker are known
        bool accessory = false;  // ACC: the 12 V battery feeds the car
        bool answer_car = false;  // say that the TCU is there, as the factory one does
        bool serves_unit = false;  // the navigation unit is on, and counts on its modem
        bool updating = false;   // new firmware on its way, or restart asked: no command starts. The driver gives up if it stalls
    };

    Tcu(Outside& outside, Memory& memory, std::string_view saved_queue);

    // A message on `cmd`. True: it is safe, acknowledge it to the broker. False: it could not be stored.
    // Then disconnect without acknowledging it: the broker only sends it again after a reconnection.
    bool on_command(std::string_view message, std::optional<WallTime> time);

    // The broker has the message that publish() gave this number to.
    void on_published(int number);

    // The doorbell woke the TCU up. Without the time, rings cannot be counted: only check-ins until then.
    void on_bell(std::optional<WallTime> time) { bell_allowed_ = time && memory_.bells.try_take(*time); }

    void on_frame(const CanFrame& frame, Uptime now) { car_.on_frame(frame, now); }

    // To be called at least every 10 ms.
    void poll(const Inputs& inputs);

    // Nothing left to do, and the broker had time to hand over what it kept. Or awake for too long.
    bool may_sleep(const Inputs& inputs) const;

    // The owner may change the settings now.
    bool configuration_open(Uptime now) const { return configuration_.is_open(now); }

    // Something is running on the car, or about to.
    bool busy(std::optional<WallTime> time) const { return running() || queue_.has_due(time); }
    bool running() const { return running_.has_value(); }

    // The owner did something in the configuration page: leave time to finish.
    void on_configuration_used(Uptime now) {
        if (configuration_open(now)) configuration_.request(now);
    }

    // Once may_sleep() is true. Changes nothing: the plan is announced before the doorbell is known to be ready.
    SleepPlan plan_sleep(const Inputs& inputs, bool doorbell_ready) const;
    // Last call before deep sleep, after plan_sleep().
    void on_sleep(const Inputs& inputs);

private:
    struct Message {
        std::string text;
        std::optional<int> number{};  // set while the MQTT client has it
    };

    void start_next(const Inputs& inputs);
    void advance(const Inputs& inputs);
    void answer_car(const Inputs& inputs);
    void allow_transmit(bool allowed);
    void finish(Status status, std::optional<Reason> reason, std::optional<WallTime> time);
    void watch_battery(const Inputs& inputs);
    bool battery_unsure(const Inputs& inputs) const;
    void watch_state(const Inputs& inputs);
    void watch_charge(const Inputs& inputs);
    void watch_parking(const Inputs& inputs);
    void notify(Notice notice, bool quick, const Inputs& inputs);
    void publish_waiting(const Inputs& inputs);
    void add_result(std::string_view id, Status status, std::optional<Reason> reason, std::optional<WallTime> time);
    bool save();

    Outside& outside_;
    Memory& memory_;
    CommandQueue queue_;
    bool saved_ = true;
    Car car_;

    std::optional<LeafCommand> running_;  // the queue's started command
    bool sent_reported_ = false;
    Presence presence_;
    bool transmit_allowed_ = false;

    std::vector<Message> results_;  // not known to the broker yet, oldest first
    std::optional<int> state_number_;
    std::optional<int> warning_number_;
    std::optional<int> notice_number_;

    ConfigurationWindow configuration_;
    // The voltage shows another level than the one in memory.
    struct BatteryChange {
        Uptime since;
        Battery level;  // of those seen since, the closest to the one in memory
    };
    std::optional<BatteryChange> battery_change_;
    Uptime battery_read_at_{};
    bool at_rest_ = false;
    bool battery_told_ = false;  // once each time the TCU wakes up
    std::optional<int> battery_number_;

    CarState reported_;
    std::optional<Uptime> reported_at_;
    std::optional<Uptime> battery_known_at_;

    struct Charge {
        bool quick;
        std::optional<Uptime> stopped_at{};
    };
    std::optional<Charge> charge_;       // seen since the car woke up, until its end is understood
    bool driven_ = false;                // switched on, and not parked yet
    std::optional<Uptime> parked_at_{};

    Uptime used_at_{};       // car awake or on, or command running
    Uptime busy_at_{};       // the same, or something from the broker
    Uptime connected_at_{};
    bool connected_ = false;
    bool heard_broker_ = false;
    bool bell_allowed_ = true;
};

}  // namespace chlorophyll

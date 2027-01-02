#include "core/tcu.hpp"

#include <algorithm>
#include <utility>

namespace chlorophyll {
namespace {

constexpr Uptime kClockPatience = 30s;      // to get the time once connected, before refusing commands
constexpr Uptime kFirstState = 1s;          // for the car to send all its values
constexpr Uptime kStatePeriod = 1min;       // for values that move slowly
constexpr Uptime kQuietConnected = 5s;      // for the broker to deliver the next command
constexpr Uptime kQuietDisconnected = 90s;  // to try cellular, then Wi-Fi [TO MEASURE]
constexpr Uptime kLongestAwake = 3min;      // car and configuration unused, whatever the network and the broker do
constexpr Uptime kBatterySteady = 2s;       // a short dip is not an empty battery
constexpr Uptime kChargeSettles = 10s;      // in 2015 and 2017 captures, a pulled cable shows within 5 s
constexpr Uptime kParkingSettles = 30s;     // the car sleeps about 11 s after it is switched off
constexpr int kNearlyFull = 900;            // per mille [TO MEASURE: what the charger says once full]
constexpr int kWarningTries = 3;            // one a day, before the TCU stops without having told anyone
constexpr std::size_t kMaxResults = 24;

}  // namespace

Tcu::Tcu(Outside& outside, Memory& memory, std::string_view saved_queue)
    : outside_(outside),
      memory_(memory),
      queue_(CommandQueue::from_json(saved_queue)),
      configuration_(std::exchange(memory.first_start, false)) {
    outside_.allow_transmit(false);
    if (std::exchange(memory.configuring, false)) configuration_.request({});
    for (const auto& finished : queue_.finished()) {
        if (!finished.result.empty()) results_.push_back({finished.result});
    }
    if (queue_.started()) finish(Status::kFailed, Reason::kInterrupted, {});
}

bool Tcu::on_command(std::string_view message, std::optional<WallTime> time) {
    heard_broker_ = true;
    auto command = parse_command(message);
    if (!command) {
        add_result(command.error().id, Status::kRejected, command.error().reason, time);
        return true;
    }
    const std::string id = command->id;
    const CommandQueue before = queue_;
    switch (queue_.add(*std::move(command))) {
        case CommandQueue::Added::kNew: break;
        case CommandQueue::Added::kKnown: return true;
        case CommandQueue::Added::kFull: add_result(id, Status::kRejected, Reason::kQueueFull, time); return true;
    }
    if (!save()) {
        queue_ = before;
        return false;
    }
    add_result(id, Status::kReceived, {}, time);
    return true;
}

void Tcu::on_published(int number) {
    if (state_number_ == number) {
        state_number_.reset();
        memory_.unsent_state.reset();
        return;
    }
    if (battery_number_ == number) {
        battery_number_.reset();
        battery_told_ = true;
        return;
    }
    if (notice_number_ == number) {
        notice_number_.reset();
        memory_.unsent_notice.reset();
        return;
    }
    if (warning_number_ == number) {
        warning_number_.reset();
        memory_.unsent_warning.reset();
        return;
    }
    const auto found = std::ranges::find(results_, std::optional(number), &Message::number);
    if (found == results_.end()) return;
    const bool last_word = std::ranges::contains(queue_.finished(), found->text, &CommandQueue::Finished::result);
    if (last_word) {
        queue_.delivered(found->text);
        save();
    }
    results_.erase(found);
}

void Tcu::poll(const Inputs& inputs) {
    if (inputs.connected != connected_) {
        connected_ = inputs.connected;
        connected_at_ = busy_at_ = inputs.now;
    }
    if (std::exchange(heard_broker_, false)) busy_at_ = inputs.now;

    watch_battery(inputs);
    if (!running_) start_next(inputs);
    configuration_.poll(inputs.now, inputs.configured, inputs.ignition, inputs.connected);
    if (running_) advance(inputs);
    answer_car(inputs);
    watch_state(inputs);
    watch_charge(inputs);
    watch_parking(inputs);

    const bool in_use = inputs.ignition || car_.awake(inputs.now);
    if (inputs.time && (in_use || !memory_.last_use)) memory_.last_use = inputs.time;
    const bool serves_unit = inputs.serves_unit && memory_.battery < Battery::kVeryLow;
    if (in_use || running_ || serves_unit || configuration_open(inputs.now)) used_at_ = busy_at_ = inputs.now;

    publish_waiting(inputs);
}

void Tcu::start_next(const Inputs& inputs) {
    if (inputs.updating) return;  // writing to the flash stops everything for a moment: later, after the restart

    // Without the time, nothing can be judged. It comes from the network soon after connecting.
    if (!inputs.time && (!inputs.connected || inputs.now - connected_at_ < kClockPatience)) return;

    if (battery_unsure(inputs)) return;

    const auto command = queue_.start_next(inputs.time);
    if (!command) return;

    std::optional<Battery> battery;
    // Under load, a worse level is not kept, but it counts here.
    if (inputs.battery_mv) battery = battery_change_ ? battery_change_->level : memory_.battery;
    const Conditions conditions{inputs.time, battery, inputs.ignition};
    const Verdict verdict = judge(*command, conditions, memory_.commands);
    switch (verdict.ruling) {
        case Ruling::kExpired: return finish(Status::kExpired, {}, inputs.time);
        case Ruling::kRefused: return finish(Status::kRejected, verdict.reason, inputs.time);
        case Ruling::kRun: break;
    }
    // Without a trace in flash, the command would run again at each restart.
    if (!save()) return finish(Status::kRejected, Reason::kStorageFailed, inputs.time);
    memory_.last_use = inputs.time;
    if (command->action == Action::kConfigure) {
        configuration_.request(inputs.now);
        return finish(Status::kConfirmed, {}, inputs.time);
    }
    allow_transmit(true);
    sent_reported_ = false;
    running_.emplace(command->action, inputs.now);
}

void Tcu::advance(const Inputs& inputs) {
    using Progress = LeafCommand::Progress;
    if (inputs.ignition && running_->action() != Action::kRefresh) {
        return finish(Status::kFailed, Reason::kCarOn, inputs.time);
    }
    if (const auto frame = running_->poll(inputs.now, car_)) {
        outside_.transmit(*frame);
        presence_.on_command_frame(inputs.now, frame->frame());
    }

    const Progress progress = running_->progress();
    if (progress == Progress::kConfirming && !std::exchange(sent_reported_, true)) {
        add_result(queue_.started()->id, Status::kSent, {}, inputs.time);
    }
    if (progress == Progress::kConfirmed) finish(Status::kConfirmed, {}, inputs.time);
    if (progress == Progress::kFailed) finish(Status::kFailed, running_->failure(), inputs.time);
}

// A command keeps the line for itself until its last request.
void Tcu::answer_car(const Inputs& inputs) {
    const bool battery_good = memory_.battery < Battery::kVeryLow || inputs.ignition;
    const bool speaks = presence_.speaks(inputs.now, car_, inputs.ignition) && inputs.answer_car && battery_good;
    allow_transmit(speaks || running_);
    if (!speaks || (running_ && running_->progress() != LeafCommand::Progress::kConfirming)) return;
    if (const auto frame = presence_.poll(inputs.now, inputs.ignition)) outside_.transmit(*frame);
}

// Only the changes: the driver drops what it is sending.
void Tcu::allow_transmit(bool allowed) {
    if (std::exchange(transmit_allowed_, allowed) != allowed) outside_.allow_transmit(allowed);
}

// Ends the started command, whether or not it ran.
void Tcu::finish(Status status, std::optional<Reason> reason, std::optional<WallTime> time) {
    allow_transmit(false);  // drops its frames
    if (running_) reported_at_.reset();  // the car changed: publish its state at once
    running_.reset();
    add_result(queue_.started()->id, status, reason, time);
    queue_.finish_started(results_.back().text);
    save();
}

void Tcu::watch_battery(const Inputs& inputs) {
    if (inputs.battery_mv) battery_read_at_ = inputs.now;
    // The limits are for a battery at rest. Under load, the level can only get better.
    const bool at_rest = !running_ && !inputs.ignition && !inputs.accessory && !car_.awake(inputs.now);
    if (std::exchange(at_rest_, at_rest) != at_rest) battery_change_.reset();

    Battery& known = memory_.battery;
    const Battery level = battery_level(inputs.battery_mv, known);
    if (level == known) return battery_change_.reset();

    const bool worse = level > known;
    if (!battery_change_ || (battery_change_->level > known) != worse) battery_change_ = {inputs.now, level};
    Battery& closest = battery_change_->level;
    closest = worse ? std::min(closest, level) : std::max(closest, level);
    if (inputs.now - battery_change_->since < kBatterySteady || (worse && !at_rest)) return;

    known = closest;
    battery_change_.reset();
    if (worse && known >= Battery::kVeryLow) {
        const Alert alert = known == Battery::kEmpty ? Alert::kBatteryEmpty : Alert::kBatteryLow;
        memory_.unsent_warning = {alert, inputs.battery_mv, inputs.time};
        memory_.warning_tries = 0;
        warning_number_.reset();
    }
}

// Too early to judge a command: it would be refused for a short dip.
bool Tcu::battery_unsure(const Inputs& inputs) const {
    const Uptime since = battery_change_ ? battery_change_->since : inputs.now - kBatterySteady;
    return inputs.now - std::max(since, inputs.battery_mv ? since : battery_read_at_) < kBatterySteady;
}

void Tcu::watch_state(const Inputs& inputs) {
    if (!inputs.time || !car_.battery_known()) return;
    const CarState& state = car_.state();
    const auto report = [&](WallTime at) {
        memory_.unsent_state = {state, inputs.battery_mv, at};
        state_number_.reset();
        reported_ = state;
        reported_at_ = inputs.now;
    };

    if (!car_.awake(inputs.now)) {
        // The car just went to sleep: its last values stay true until it wakes up.
        if (std::exchange(battery_known_at_, std::nullopt) && state != reported_) {
            report(memory_.last_use.value_or(*inputs.time));
        }
        return;
    }
    if (!battery_known_at_) battery_known_at_ = inputs.now;
    if (inputs.now - *battery_known_at_ < kFirstState) return;

    const bool switched = state.charging != reported_.charging || state.climate != reported_.climate ||
                          state.plugged != reported_.plugged || state.ready != reported_.ready;
    const bool due = !reported_at_ || (state != reported_ && (switched || inputs.now - *reported_at_ >= kStatePeriod));
    if (due) report(*inputs.time);
}

// The charger says the same thing, "finished", when the cable is pulled out in the middle of a charge. So wait: if the
// cable is gone, the owner knows. A power cut, or the end of the car's own timer, looks like the end of a charge.
void Tcu::watch_charge(const Inputs& inputs) {
    const CarState& car = car_.state();
    const bool awake = car_.awake(inputs.now);
    if (awake && car.charging == true) {
        charge_ = Charge{car.quick_charging == true};
        return;
    }
    if (!charge_) return;
    if (car.charging != false) return charge_.reset();  // the car went silent in the middle of a charge

    if (!charge_->stopped_at) charge_->stopped_at = inputs.now;
    const bool nearly_full = car.soc_permille.value_or(0) >= kNearlyFull;
    if (car.plugged == false && !charge_->quick && !nearly_full) return charge_.reset();
    if (awake && inputs.now - *charge_->stopped_at < kChargeSettles) return;
    notify(Notice::kChargeFinished, charge_->quick, inputs);
    charge_.reset();
}

// Once after each use of the car, when it goes to sleep. Whether it matters there and then is for the client to say.
void Tcu::watch_parking(const Inputs& inputs) {
    if (inputs.ignition) {
        driven_ = true;
        parked_at_.reset();
        return;
    }
    if (!driven_) return;
    if (!parked_at_) parked_at_ = inputs.now;
    if (car_.awake(inputs.now) && inputs.now - *parked_at_ < kParkingSettles) return;
    driven_ = false;
    if (car_.state().plugged == false) notify(Notice::kNotPluggedIn, false, inputs);
}

void Tcu::notify(Notice notice, bool quick, const Inputs& inputs) {
    memory_.unsent_notice = {notice, quick, car_.state().soc_permille, inputs.time};
    notice_number_.reset();
}

void Tcu::add_result(std::string_view id, Status status, std::optional<Reason> reason, std::optional<WallTime> time) {
    if (results_.size() == kMaxResults) results_.erase(results_.begin());
    results_.push_back({result_message(id, status, reason, time)});
}

void Tcu::publish_waiting(const Inputs& inputs) {
    if (!inputs.connected) {
        for (Message& message : results_) message.number.reset();
        state_number_.reset();
        warning_number_.reset();
        notice_number_.reset();
        battery_number_.reset();
        return;
    }
    if (const auto& warning = memory_.unsent_warning; warning && !warning_number_) {
        warning_number_ = outside_.publish(Outside::Topic::kAlert,
                                           alert_message(warning->alert, warning->battery_mv, warning->at));
    }
    if (const auto& kept = memory_.unsent_notice; kept && !notice_number_) {
        notice_number_ = outside_.publish(Outside::Topic::kAlert,
                                          notice_message(kept->notice, kept->quick, kept->soc_permille, kept->at));
    }
    for (Message& message : results_) {
        if (!message.number) message.number = outside_.publish(Outside::Topic::kResult, message.text);
        if (!message.number) return;  // later, to keep the order
    }
    if (const auto& state = memory_.unsent_state; state && !state_number_) {
        state_number_ = outside_.publish(Outside::Topic::kState, state_message(state->car, state->battery_mv, state->at));
    }
    // Not kept if it is lost: the next check-in brings a newer one.
    const bool can_tell = inputs.time && inputs.battery_mv && at_rest_ && !battery_unsure(inputs);
    if (!battery_told_ && !battery_number_ && can_tell) {
        battery_number_ = outside_.publish(Outside::Topic::kBattery, battery_message(*inputs.battery_mv, *inputs.time));
    }
}

bool Tcu::save() { return saved_ = outside_.save_queue(queue_.to_json()); }

bool Tcu::may_sleep(const Inputs& inputs) const {
    if (running_ || inputs.ignition || car_.awake(inputs.now) || configuration_open(inputs.now)) return false;
    if (inputs.updating || (inputs.time && queue_.has_due(inputs.time))) return false;
    const auto planned = queue_.next_planned();
    if (inputs.time && planned && *planned - kEarly <= *inputs.time) return false;  // no time for a nap
    if (inputs.now - used_at_ >= kLongestAwake) return true;

    if (inputs.connected) {
        if (!results_.empty() || memory_.unsent_state || battery_number_) return false;
        if (memory_.unsent_warning || memory_.unsent_notice) return false;
        if (!inputs.time && inputs.now - connected_at_ < kClockPatience) return false;
    }
    return inputs.now - busy_at_ >= (inputs.connected ? kQuietConnected : kQuietDisconnected);
}

SleepPlan Tcu::plan_sleep(const Inputs& inputs, bool doorbell_ready) const {
    Parked parked{
        .battery = memory_.battery,
        .alert_waiting = memory_.unsent_warning && memory_.warning_tries < kWarningTries,
        .doorbell_ready = doorbell_ready,
        .bell_allowed = bell_allowed_,
        .sleeps_without_time = memory_.sleeps_without_time,
    };
    if (inputs.time) {
        parked.unused_for = *inputs.time - memory_.last_use.value_or(*inputs.time);
        if (const auto planned = queue_.next_planned()) parked.planned_in = *planned - *inputs.time;
    }
    return chlorophyll::plan_sleep(parked);
}

void Tcu::on_sleep(const Inputs& inputs) {
    if (!saved_) save();  // a second chance: otherwise the last result is lost
    if (memory_.battery == Battery::kEmpty) ++memory_.warning_tries;
    memory_.sleeps_without_time = inputs.time ? 0 : memory_.sleeps_without_time + 1;
}

}  // namespace chlorophyll

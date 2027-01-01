#pragma once

#include "core/command.hpp"
#include "core/leaf.hpp"

#include <optional>

namespace chlorophyll {

// A frame that may be sent to the car. Only LeafCommand and Presence can make one, and the CAN driver takes
// nothing else: the compiler guarantees that no other code talks to the car.
class TxFrame {
public:
    const CanFrame& frame() const { return frame_; }

private:
    friend class LeafCommand;
    friend class Presence;
    explicit TxFrame(const CanFrame& frame) : frame_(frame) {}

    CanFrame frame_;
};

// Runs one command on the car: wakes it, sends the request, then waits until the car itself shows
// the change. Recipe and sources: docs/evcan-telemetry.md, "Command frames".
class LeafCommand {
public:
    enum class Progress {
        kWaking,
        kSending,
        kConfirming,  // every frame is sent
        kConfirmed,
        kFailed,
    };

    LeafCommand(Action action, Uptime now) : action_(action), start_(now), phase_start_(now) {}

    // To be called at least every 10 ms until done(). Returns the frame to send now, if any.
    std::optional<TxFrame> poll(Uptime now, const Car& car);

    Action action() const { return action_; }
    Progress progress() const { return progress_; }
    bool done() const { return progress_ == Progress::kConfirmed || progress_ == Progress::kFailed; }
    Reason failure() const { return failure_; }  // only if progress() is kFailed

private:
    std::optional<TxFrame> wake(Uptime now, const Car& car);
    std::optional<TxFrame> send(Uptime now, const Car& car);
    std::optional<TxFrame> confirm(Uptime now, const Car& car);
    bool may_send(Uptime now, const Car& car);
    bool shown_by(const Car& car) const;
    void wake_again(Uptime now);
    void enter(Progress progress, Uptime now);
    void fail(Reason reason);

    Action action_;
    Uptime start_;
    Progress progress_ = Progress::kWaking;
    Reason failure_{};
    Uptime phase_start_;
    int step_ = 0;  // frames sent in the current phase
    Uptime last_sent_{};
    bool end_sent_ = false;
    bool retried_ = false;
    bool blind_ = false;  // the car did not answer yet, but may be listening
};

}  // namespace chlorophyll

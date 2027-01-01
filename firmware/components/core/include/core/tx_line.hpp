#pragma once

#include "core/leaf_command.hpp"

#include <deque>
#include <optional>

namespace chlorophyll {

// Frames on their way to the bus. The CAN controller has one at a time, and repeats it until a module of the
// car acknowledges it. On a sleeping bus nobody does: each frame gets its own time, or the first one would
// hold back those that follow.
class TxLine {
public:
    void push(const TxFrame& frame) {
        if (waiting_.size() < kCapacity) waiting_.push_back(frame);
    }

    // Everything is forgotten, for the controller too: it must be restarted.
    void clear() {
        waiting_.clear();
        given_at_.reset();
    }

    // The next frame for the controller, if it is free.
    std::optional<TxFrame> next(Uptime now) {
        if (given_at_ || waiting_.empty()) return std::nullopt;
        given_at_ = now;
        const TxFrame frame = waiting_.front();
        waiting_.pop_front();
        return frame;
    }

    // The controller has no frame any more: sent, or given up.
    void finished() { given_at_.reset(); }

    bool busy() const { return given_at_.has_value(); }

    // The controller must drop its frame.
    bool stuck(Uptime now) const { return given_at_ && now - *given_at_ >= kPatience; }

private:
    static constexpr std::size_t kCapacity = 4;
    // In a 2015 capture, the modules answer 50 ms after the wake-up frame. A request comes every 100 ms: no
    // longer, or they would pile up.
    static constexpr Uptime kPatience = 100ms;

    std::deque<TxFrame> waiting_;
    std::optional<Uptime> given_at_;
};

}  // namespace chlorophyll

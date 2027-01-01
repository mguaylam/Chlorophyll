#pragma once

#include "core/leaf.hpp"
#include "core/leaf_command.hpp"

#include <optional>

namespace chlorophyll {

// What the car expects from its telematics box, or its other modules store fault codes: one byte on 0x56E, every
// 100 ms. Seen from the factory box in the 2015 captures: docs/leaf-2015.md.
//
// Another project drained its 12 V battery in one night this way: it guessed when the bus went to sleep, and kept
// waking it up. Here the car decides, with 0x50B, and a limit holds even if our own frames were to keep it awake.
class Presence {
public:
    // Whether to talk now. To be called every 10 ms. A sleeping bus is never woken up.
    bool speaks(Uptime now, const Car& car, bool ignition);

    // The frame to send now, if any. Only while speaks().
    std::optional<TxFrame> poll(Uptime now, bool ignition);

    // A command just sent its own frame.
    void on_command_frame(Uptime now, const CanFrame& frame);

private:
    Uptime used_at_{};
    std::optional<Uptime> last_sent_;
    std::optional<Uptime> last_request_;
};

}  // namespace chlorophyll

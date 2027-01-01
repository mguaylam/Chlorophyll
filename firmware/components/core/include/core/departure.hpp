#pragma once

#include "core/time.hpp"

namespace chlorophyll {

// Leaving the broker before deep sleep. It must hear "sleeping" first, then a clean goodbye: otherwise it
// would announce the car as lost. A command may still arrive meanwhile: then the TCU stays.
class Departure {
public:
    enum class Step {
        kNone,
        kTell,        // publish "sleeping", then call told() once the broker has it
        kTakeBack,    // publish "online" again: the TCU stays after all
        kDisconnect,  // and accept no command any more
        kSleep,
    };

    // may_sleep: Tcu::may_sleep(). connected: really, to the broker.
    Step poll(Uptime now, bool may_sleep, bool connected);

    void told() { told_ = true; }

    // The Tcu must not take our own goodbye for a lost connection: it would wait for the network again.
    bool disconnecting() const { return phase_ == Phase::kDisconnecting; }

private:
    enum class Phase { kHere, kTelling, kDisconnecting };

    void enter(Phase phase, Uptime now) { phase_ = phase, since_ = now; }

    static constexpr Uptime kTellTime = 3s;
    static constexpr Uptime kDisconnectTime = 1s;

    Phase phase_ = Phase::kHere;
    Uptime since_{};
    bool told_ = false;
};

}  // namespace chlorophyll

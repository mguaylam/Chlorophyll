#pragma once

#include "core/time.hpp"

namespace chlorophyll {

// Leaving the broker before deep sleep. It must hear "sleeping" first, then a clean goodbye: otherwise it
// would announce the car as lost. Then the modem gets ready, which it can only do once the ESP32 is off the
// network. The car may be used again meanwhile: then the TCU stays.
class Departure {
public:
    enum class Step {
        kNone,
        kTell,        // publish "sleeping", then call told() once the broker has it
        kTakeBack,    // publish "online" again: the TCU stays after all
        kDisconnect,  // and accept no command any more
        kPark,        // no new connection to the broker, and the modem gets ready: see `parked`
        kStay,        // connect again: the TCU stays after all
        kSleep,
    };

    // may_sleep: Tcu::may_sleep(). connected: really, to the broker. parked: the modem is ready, as asked by kPark.
    Step poll(Uptime now, bool may_sleep, bool connected, bool parked);

    void told() { told_ = true; }

    // The Tcu must not take our own goodbye for a lost connection: it would wait for the network again.
    bool disconnecting() const { return said_goodbye_; }
    bool parking() const { return phase_ == Phase::kParking; }

private:
    enum class Phase { kHere, kTelling, kDisconnecting, kParking };

    void enter(Phase phase, Uptime now) { phase_ = phase, since_ = now; }
    Step stay(Uptime now);

    static constexpr Uptime kTellTime = 3s;
    static constexpr Uptime kDisconnectTime = 1s;
    static constexpr Uptime kParkTime = 90s;  // longer than all the modem usually needs [TO MEASURE]

    Phase phase_ = Phase::kHere;
    Uptime since_{};
    bool told_ = false;
    bool said_goodbye_ = false;
};

}  // namespace chlorophyll

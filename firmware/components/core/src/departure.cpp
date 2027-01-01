#include "core/departure.hpp"

namespace chlorophyll {

Departure::Step Departure::poll(Uptime now, bool may_sleep, bool connected) {
    const Uptime waited = now - since_;
    switch (phase_) {
        case Phase::kHere:
            if (!may_sleep) return Step::kNone;
            if (!connected) return Step::kSleep;
            told_ = false;
            enter(Phase::kTelling, now);
            return Step::kTell;
        case Phase::kTelling:
            if (!may_sleep || !connected) {
                enter(Phase::kHere, now);
                return connected ? Step::kTakeBack : Step::kNone;
            }
            if (!told_ && waited < kTellTime) return Step::kNone;
            enter(Phase::kDisconnecting, now);
            return Step::kDisconnect;
        case Phase::kDisconnecting:
            if (!may_sleep) {
                enter(Phase::kHere, now);  // the next connection says "online"
                return Step::kNone;
            }
            return !connected || waited >= kDisconnectTime ? Step::kSleep : Step::kNone;
    }
    return Step::kNone;
}

}  // namespace chlorophyll

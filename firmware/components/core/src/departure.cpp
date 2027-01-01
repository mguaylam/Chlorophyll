#include "core/departure.hpp"

namespace chlorophyll {

Departure::Step Departure::poll(Uptime now, bool may_sleep, bool connected, bool parked) {
    const Uptime waited = now - since_;
    switch (phase_) {
        case Phase::kHere:
            if (!may_sleep) return Step::kNone;
            if (!connected) {
                enter(Phase::kParking, now);
                return Step::kPark;
            }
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
            said_goodbye_ = true;
            return Step::kDisconnect;
        case Phase::kDisconnecting:
            if (!may_sleep) return stay(now);
            if (connected && waited < kDisconnectTime) return Step::kNone;
            enter(Phase::kParking, now);
            return Step::kPark;
        case Phase::kParking:
            if (!may_sleep) return stay(now);
            return parked || waited >= kParkTime ? Step::kSleep : Step::kNone;
    }
    return Step::kNone;
}

Departure::Step Departure::stay(Uptime now) {
    enter(Phase::kHere, now);
    said_goodbye_ = false;
    return Step::kStay;
}

}  // namespace chlorophyll

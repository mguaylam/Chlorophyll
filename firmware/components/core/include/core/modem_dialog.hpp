#pragma once

#include "core/settings.hpp"
#include "core/time.hpp"

#include <cstddef>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace chlorophyll {

// What we say to the Quectel EG916Q-GL over its serial port: getting online, the doorbell, power off. Commands from
// its manuals: EG800Q&EG91xQ AT Commands V1.1, MQTT V1.3, SSL V1.3, PPP V1.0. It only decides: modem.cpp acts.
class ModemDialog {
public:
    enum class Goal {
        kOnline,    // PPP: the ESP32 is on the Internet
        kDoorbell,  // the modem alone stays connected to the broker, and rings at each command. If it cannot: kOff
        kOff,       // ready to lose its supply
    };
    enum class Request { kNone, kHangUp, kReset };

    // kept_on: it stayed on while the ESP32 slept, and is already set up. `settings` must outlive this object.
    ModemDialog(const Settings& settings, bool kept_on, Uptime now);

    void aim(Goal goal) { goal_ = goal; }

    // What the modem says, until online(). Gives back how many bytes it took: the rest belongs to PPP.
    std::size_t read(std::string_view bytes, Uptime now);

    // To be called often. What to send.
    std::string poll(Uptime now);

    // To be done by the driver, once: end the PPP connection, or pull PERST#.
    Request take_request() { return std::exchange(request_, Request::kNone); }

    // What it says while online() belongs to PPP, except its last words: true once they have gone by. PPP alone would
    // take half a minute to notice.
    bool says_goodbye(std::string_view bytes);

    // From the driver: PPP has an address, PPP is over.
    void on_address() { had_address_ = true; }
    void on_hung_up(Uptime now);

    bool online() const { return state_ == State::kOnline; }  // the serial port belongs to PPP
    bool armed() const { return state_ == State::kArmed; }
    bool rung() const { return armed() && rung_; }
    bool off() const { return state_ == State::kOff; }

    std::optional<std::string> take_note() { return std::exchange(note_, std::nullopt); }  // for the log

private:
    enum class State { kSyncing, kSettingUp, kSim, kSearching, kReady, kOnline, kArming, kArmed, kWaiting, kLeaving, kOff };
    enum class Escape { kNotTried, kSilence, kSent };  // out of a PPP connection that we know nothing about

    struct Answer {
        bool good;         // OK, and the awaited line
        std::string text;  // what follows the awaited prefix
    };
    struct Command {
        std::string text;
        Uptime patience = std::chrono::seconds(5);
        std::string awaited{};    // the line with the result, which often comes after OK
        bool may_be_missing = false;  // that line
        std::string payload{};    // to send after CONNECT
        std::function<void(const Answer&, Uptime)> then{};  // empty: the result does not matter
    };

    void enter(State state, Uptime now);
    void sync(Uptime now);
    std::string poll_sync(Uptime now);
    void decide(Uptime now);
    void set_up(Uptime now);
    void ask_sim();
    void ask_network();
    void dial();
    void arm(Uptime now);
    void connect_doorbell();
    void cannot_arm(bool certificate_too, Uptime now);
    void leave(Uptime now);
    void trouble(const char* what, Uptime now);
    void on_line(const std::string& line, Uptime now);
    void finish(bool good, Uptime now);
    void add(Command command) { commands_.push_back(std::move(command)); }

    const Settings& settings_;
    Goal goal_ = Goal::kOnline;
    State state_ = State::kSyncing;
    Uptime since_{};  // in this state
    bool is_set_up_;  // since its last start

    std::deque<Command> commands_;
    bool sent_ = false;  // the first one
    Uptime sent_at_{};
    bool ok_ = false;
    std::optional<std::string> result_;
    std::string line_;

    Uptime next_try_{};
    Escape escape_ = Escape::kNotTried;
    int failed_calls_ = 0;  // in a row
    bool had_address_ = false;
    bool hanging_up_ = false;
    std::size_t goodbye_heard_ = 0;  // bytes of it, so far
    bool rung_ = false;
    int resets_ = 0;
    Uptime reset_allowed_{};
    Request request_ = Request::kNone;
    std::optional<std::string> note_;
};

}  // namespace chlorophyll

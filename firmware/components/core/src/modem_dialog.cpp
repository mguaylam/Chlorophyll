#include "core/modem_dialog.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>

namespace chlorophyll {
namespace {

constexpr Uptime kSyncEvery = 500ms;
constexpr Uptime kToStart = 30s;    // from the supply to the first OK [TO MEASURE]
constexpr Uptime kToAnswer = 5s;    // when it was already on
constexpr Uptime kSilence = 1200ms;  // around +++, one second at least
constexpr Uptime kSimEvery = 1s;
constexpr Uptime kSimPatience = 20s;
constexpr Uptime kSearchEvery = 2s;
constexpr Uptime kSearchPatience = 5min;
constexpr Uptime kBetweenCalls = 5s;
constexpr int kMostFailedCalls = 3;
constexpr Uptime kToPowerDown = 65s;
constexpr std::size_t kLongestLine = 512;

// Quectel: a reset at once, then after 10 min, 30 min, and every hour.
constexpr std::array kBetweenResets{Uptime(10min), Uptime(30min), Uptime(60min)};

// The name follows the content, so that a file with this name is the right one.
std::string file_of(std::string_view certificate) {
    std::uint32_t hash = 2166136261u;
    for (const char c : certificate) hash = (hash ^ static_cast<std::uint8_t>(c)) * 16777619u;
    return std::format("UFS:ca_{:08x}.pem", hash);
}

}  // namespace

ModemDialog::ModemDialog(const Settings& settings, bool kept_on, Uptime now) : settings_(settings), is_set_up_(kept_on) {
    sync(now);
}

void ModemDialog::enter(State state, Uptime now) {
    state_ = state;
    since_ = next_try_ = now;
    commands_.clear();
    sent_ = false;
}

void ModemDialog::sync(Uptime now) {
    enter(State::kSyncing, now);
    escape_ = Escape::kNotTried;
}

std::string ModemDialog::poll(Uptime now) {
    if (state_ == State::kSyncing) return poll_sync(now);
    if (state_ == State::kOnline) {
        if (goal_ != Goal::kOnline && !std::exchange(hanging_up_, true)) request_ = Request::kHangUp;
        return "";
    }
    if (commands_.empty()) decide(now);
    if (commands_.empty()) return "";

    Command& command = commands_.front();
    if (!sent_) {
        sent_ = true;
        sent_at_ = now;
        ok_ = false;
        result_.reset();
        return command.text + "\r";
    }
    if (ok_ && !command.payload.empty()) {
        ok_ = false;
        return std::exchange(command.payload, "");
    }
    if (now - sent_at_ >= command.patience) finish(false, now);
    return "";
}

std::string ModemDialog::poll_sync(Uptime now) {
    if (now < next_try_) return "";
    if (escape_ == Escape::kSilence) {
        escape_ = Escape::kSent;
        since_ = next_try_ = now + kSilence;
        return "+++";
    }
    if (now - since_ < (is_set_up_ ? kToAnswer : kToStart)) {
        next_try_ = now + kSyncEvery;
        return "AT\r";
    }
    if (is_set_up_ && escape_ == Escape::kNotTried) {
        escape_ = Escape::kSilence;
        next_try_ = now + kSilence;
    } else {
        trouble("no answer", now);
    }
    return "";
}

// Nothing is under way: what next?
void ModemDialog::decide(Uptime now) {
    if (state_ == State::kArmed && goal_ == Goal::kDoorbell) return;
    if (goal_ == Goal::kOff && state_ != State::kOff) return leave(now);
    switch (state_) {
        case State::kSim:
            if (now - since_ >= kSimPatience) return trouble("no SIM card", now);
            if (now >= next_try_) ask_sim();
            break;
        case State::kSearching:
            if (now - since_ >= kSearchPatience) return trouble("no network", now);
            if (now >= next_try_) ask_network();
            break;
        case State::kReady:
            if (goal_ == Goal::kDoorbell) arm(now);
            if (goal_ == Goal::kOnline) dial();
            break;
        case State::kArmed: enter(State::kReady, now); break;
        case State::kWaiting:
            if (goal_ == Goal::kDoorbell) return leave(now);
            if (now >= reset_allowed_) trouble("another try", now);
            break;
        default: break;
    }
}

std::size_t ModemDialog::read(std::string_view bytes, Uptime now) {
    std::size_t taken = 0;
    while (taken < bytes.size() && state_ != State::kOnline) {
        const char c = bytes[taken++];
        if (c == '\r' || c == '\n') {
            on_line(std::exchange(line_, ""), now);
        } else if (line_.size() < kLongestLine) {
            line_ += c;
        }
    }
    return taken;
}

void ModemDialog::on_line(const std::string& line, Uptime now) {
    if (line.empty()) return;
    if (line == "POWERED DOWN") return enter(State::kOff, now);
    if (line.starts_with("+QMTRECV: 0,")) rung_ = true;
    if (line.starts_with("+QMTSTAT: 0,") && state_ == State::kArmed) {
        note_ = line;
        return leave(now);
    }
    if (state_ == State::kSyncing) {
        if (line != "OK" || now < since_) return;  // the second: +++ was heard, its silence is not over
        if (is_set_up_) return enter(State::kSearching, now);
        return set_up(now);
    }
    if (commands_.empty() || !sent_) return;

    const Command& command = commands_.front();
    if (!command.awaited.empty() && line.starts_with(command.awaited)) result_ = line.substr(command.awaited.size());
    if (line == "OK" || line.starts_with("CONNECT")) ok_ = true;
    if (line == "ERROR" || line == "NO CARRIER" || line.starts_with("+CME ERROR")) return finish(false, now);
    if (ok_ && command.payload.empty() && (command.awaited.empty() || command.may_be_missing || result_)) finish(true, now);
}

void ModemDialog::finish(bool good, Uptime now) {
    const Command command = std::move(commands_.front());
    commands_.pop_front();
    sent_ = false;
    // Only the name of the command: passwords may follow.
    if (!good) note_ = command.text.substr(0, command.text.find('=')) + (ok_ ? ": no result" : ": not accepted");
    if (command.then) command.then({good, result_.value_or("")}, now);
}

void ModemDialog::set_up(Uptime now) {
    enter(State::kSettingUp, now);
    const auto must = [this](const char* text) {
        add({.text = text, .then = [this](const Answer& answer, Uptime at) {
                 if (!answer.good) trouble("cannot be set up", at);
             }});
    };
    add({.text = "ATE0"});
    add({.text = "AT+CGMR", .awaited = "EG", .then = [this](const Answer& answer, Uptime) {
             if (answer.good) note_ = "firmware EG" + answer.text;
         }});
    // At first its messages go to its USB port, and the doorbell with them.
    must(R"(AT+QURCCFG="urcport","uart1")");
    must(R"(AT+QCFG="risignaltype","physical")");
    must(R"(AT+QCFG="urc/ri/other","pulse",120,1)");
    must("AT&D0");        // DTR only wakes it up, and must never end a call
    must("AT+QSCLK=0");   // it stays awake: one owner could not wake this model up (docs/cellular-wake.md)
    add({.text = std::format(R"(AT+CGDCONT=1,"IP","{}")", settings_.apn), .then = [this](const Answer&, Uptime at) {
             enter(State::kSim, at);
         }});
}

void ModemDialog::ask_sim() {
    add({.text = "AT+CPIN?", .awaited = "+CPIN: ", .then = [this](const Answer& answer, Uptime at) {
             if (answer.text == "READY") {
                 is_set_up_ = true;
                 enter(State::kSearching, at);
             } else if (answer.good) {
                 trouble("the SIM card asks for a code", at);
             } else {
                 next_try_ = at + kSimEvery;
             }
         }});
}

void ModemDialog::ask_network() {
    next_try_ = sent_at_ + kSearchEvery;
    add({.text = "AT+CEREG?", .awaited = "+CEREG: ", .then = [this](const Answer& answer, Uptime at) {
             next_try_ = at + kSearchEvery;
             const auto comma = answer.text.find(',');
             if (!answer.good || comma == answer.text.npos) return;
             const std::string status = answer.text.substr(comma + 1, answer.text.find(',', comma + 1) - comma - 1);
             if (status == "1" || status == "5") enter(State::kReady, at);  // at home, or roaming
         }});
}

void ModemDialog::dial() {
    // Both may not fit in one data connection [TO MEASURE]. The doorbell is armed again before the next sleep.
    if (failed_calls_ > 0) add({.text = "AT+QMTCLOSE=0", .patience = 10s, .awaited = "+QMTCLOSE: 0,"});
    add({.text = "AT+IFC=2,2"});
    add({.text = "ATD*99#", .patience = 30s, .awaited = "CONNECT", .then = [this](const Answer& answer, Uptime at) {
             if (answer.good) {
                 enter(State::kOnline, at);
                 had_address_ = hanging_up_ = false;
             } else if (++failed_calls_ >= kMostFailedCalls) {
                 trouble("no connection", at);
             } else {
                 enter(State::kSearching, at);
                 next_try_ = at + kBetweenCalls;
             }
         }});
}

bool ModemDialog::says_goodbye(std::string_view bytes) {
    constexpr std::string_view kGoodbye = "\r\nNO CARRIER\r\n";
    bool heard = false;
    for (const char c : bytes) {
        goodbye_heard_ = c == kGoodbye[goodbye_heard_] ? goodbye_heard_ + 1 : c == '\r' ? 1 : 0;
        if (goodbye_heard_ == kGoodbye.size()) heard = true, goodbye_heard_ = 0;
    }
    return heard;
}

void ModemDialog::on_hung_up(Uptime now) {
    if (state_ != State::kOnline) return;
    line_.clear();
    if (had_address_) {
        failed_calls_ = 0;
    } else if (!hanging_up_ && ++failed_calls_ >= kMostFailedCalls) {
        return trouble("no address", now);
    }
    sync(now);
    next_try_ = now + kSyncEvery;  // it still has NO CARRIER to say
}

void ModemDialog::arm(Uptime now) {
    if (settings_.doorbell_user.empty()) return leave(now);
    enter(State::kArming, now);
    rung_ = false;
    add({.text = "AT+QMTCONN?", .awaited = "+QMTCONN: 0,", .may_be_missing = true, .then = [this](const Answer& answer, Uptime) {
             if (answer.text != "3") connect_doorbell();  // otherwise still connected since the last time
             // Without flow control: our pin for it cannot be held during deep sleep, and it would keep its messages.
             add({.text = "AT+IFC=0,0", .then = [this](const Answer& done, Uptime when) {
                      done.good ? enter(State::kArmed, when) : leave(when);
                  }});
         }});
}

void ModemDialog::connect_doorbell() {
    const std::string file = file_of(settings_.broker_ca);
    const auto must = [this](std::string text, bool certificate_too = false) {
        add({.text = std::move(text), .then = [this, certificate_too](const Answer& answer, Uptime at) {
                 if (!answer.good) cannot_arm(certificate_too, at);
             }});
    };
    const auto expect = [this](std::string text, std::string awaited, Uptime patience, std::string expected, bool certificate_too) {
        add({.text = std::move(text), .patience = patience, .awaited = std::move(awaited),
             .then = [this, expected, certificate_too](const Answer& answer, Uptime at) {
                 if (answer.text.starts_with(expected)) return;
                 if (answer.good) note_ = "doorbell refused: " + answer.text;
                 cannot_arm(certificate_too, at);
             }});
    };
    add({.text = "AT+QMTCLOSE=0", .patience = 10s, .awaited = "+QMTCLOSE: 0,"});
    // Refused if it is already there, which is fine.
    add({.text = std::format(R"(AT+QFUPL="{}",{},20)", file, settings_.broker_ca.size()), .patience = 20s, .awaited = "+QFUPL: ",
         .payload = settings_.broker_ca});
    must(R"(AT+QSSLCFG="sslversion",0,3)");  // TLS 1.2
    must(R"(AT+QSSLCFG="ciphersuite",0,0xFFFF)");
    must(std::format(R"(AT+QSSLCFG="cacert",0,"{}")", file), true);
    must(R"(AT+QSSLCFG="seclevel",0,1)");         // the broker must prove who it is
    must(R"(AT+QSSLCFG="ignorecertitem",0,0)");   // its name included
    must(R"(AT+QSSLCFG="ignorelocaltime",0,1)");  // like the ESP32, which does not know the time yet
    must(R"(AT+QSSLCFG="sni",0,1)");
    must(R"(AT+QMTCFG="version",0,4)");
    must(R"(AT+QMTCFG="ssl",0,1,0)");
    must(R"(AT+QMTCFG="keepalive",0,600)");  // [TO MEASURE: carrier]
    must(R"(AT+QMTCFG="session",0,1)");      // clean: the commands wait for the ESP32's own client
    expect(std::format(R"(AT+QMTOPEN=0,"{}",{})", settings_.broker_host, settings_.broker_port), "+QMTOPEN: 0,", 40s, "0", true);
    expect(std::format(R"(AT+QMTCONN=0,"chlorophyll-{}-bell","{}","{}")", settings_.car_id, settings_.doorbell_user,
                       settings_.doorbell_password), "+QMTCONN: 0,", 20s, "0,0", false);
    add({.text = std::format(R"(AT+QMTSUB=0,1,"chlorophyll/{}/cmd",1)", settings_.car_id), .patience = 20s,
         .awaited = "+QMTSUB: 0,1,", .then = [this](const Answer& answer, Uptime at) {
             // The last number is the quality granted, 128 if the broker refuses.
             if (answer.text.starts_with("0,") && answer.text != "0,128") return;
             if (answer.good) note_ = "doorbell refused: " + answer.text;
             cannot_arm(false, at);
         }});
}

// certificate_too: its file may be damaged. It is sent again next time.
void ModemDialog::cannot_arm(bool certificate_too, Uptime now) {
    leave(now);
    if (certificate_too) commands_.push_front({.text = std::format(R"(AT+QFDEL="{}")", file_of(settings_.broker_ca))});
}

void ModemDialog::leave(Uptime now) {
    enter(State::kLeaving, now);
    add({.text = "AT", .patience = 2s, .then = [this](const Answer& answer, Uptime at) {
             if (!answer.good) enter(State::kOff, at);  // it does not hear us
         }});
    add({.text = "AT+QPOWD=1", .patience = kToPowerDown, .awaited = "POWERED DOWN", .then = [this](const Answer&, Uptime at) {
             enter(State::kOff, at);
         }});
}

void ModemDialog::trouble(const char* what, Uptime now) {
    note_ = what;
    failed_calls_ = 0;
    if (goal_ != Goal::kOnline || now < reset_allowed_) return enter(State::kWaiting, now);
    reset_allowed_ = now + kBetweenResets[std::min<std::size_t>(resets_++, kBetweenResets.size() - 1)];
    request_ = Request::kReset;
    is_set_up_ = false;
    sync(now);
}

}  // namespace chlorophyll

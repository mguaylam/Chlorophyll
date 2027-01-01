#include "core/modem_dialog.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <functional>
#include <map>
#include <string>
#include <vector>

using namespace chlorophyll;
using Goal = ModemDialog::Goal;
using Request = ModemDialog::Request;

namespace {

Settings with_doorbell() {
    Settings settings;
    settings.car_id = "leaf";
    settings.cellular = true;
    settings.apn = "internet";
    settings.broker_host = "broker.example";
    settings.doorbell_user = "bell";
    settings.doorbell_password = "secret";
    settings.broker_ca = "-----BEGIN CERTIFICATE-----\nOK\nERROR\n-----END CERTIFICATE-----\n";
    return settings;
}

// An EG916Q-GL as its manuals describe it, as far as we use it. Not a recording: there is no modem yet.
struct FakeModem {
    std::map<std::string, std::string> answers;  // instead of the usual ones, by beginning of the command
    std::vector<std::string> heard;
    std::map<std::string, std::string> files;
    bool on = true;
    bool online = false;
    bool connected = false;  // the doorbell
    int registered_after = 2;  // questions

    std::string receive(const std::string& text) {
        if (!on || text.empty()) return "";
        if (online) {
            if (text == "+++") return online = false, "\r\nOK\r\n";
            return "";
        }
        if (awaits_file_ > 0) {
            CHECK(text.size() == awaits_file_);
            files[file_] = text;
            return "\r\n+QFUPL: " + std::to_string(std::exchange(awaits_file_, 0)) + ",1a2b\r\n\r\nOK\r\n";
        }
        if (text.back() != '\r') return "";
        const std::string command = text.substr(0, text.size() - 1);
        heard.push_back(command);
        for (const auto& [start, answer] : answers) {
            if (command.starts_with(start)) return answer;
        }
        const auto starts = [&](const char* start) { return command.starts_with(start); };
        if (command == "AT+CGMR") return "\r\nEG916QGLAAR01A01M08\r\n\r\nOK\r\n";
        if (command == "AT+CPIN?") return "\r\n+CPIN: READY\r\n\r\nOK\r\n";
        if (command == "AT+CEREG?") return registered_after-- > 0 ? "\r\n+CEREG: 0,2\r\n\r\nOK\r\n" : "\r\n+CEREG: 0,5\r\n\r\nOK\r\n";
        if (command == "ATD*99#") return online = true, "\r\nCONNECT 150000000\r\n~PPP";
        if (command == "AT+QMTCONN?") return connected ? "\r\n+QMTCONN: 0,3\r\n\r\nOK\r\n" : "\r\nOK\r\n";
        if (starts("AT+QMTCLOSE")) return connected = false, "\r\nERROR\r\n";
        if (starts("AT+QFUPL=")) {
            file_ = command.substr(10, command.find('"', 10) - 10);
            if (files.contains(file_)) return "\r\n+CME ERROR: 407\r\n";
            awaits_file_ = std::stoul(command.substr(command.find(',') + 1));
            return "\r\nCONNECT\r\n";
        }
        if (starts("AT+QFDEL=")) return files.erase(command.substr(10, command.size() - 11)), "\r\nOK\r\n";
        if (starts("AT+QMTOPEN=")) return "\r\nOK\r\n\r\n+QMTOPEN: 0,0\r\n";
        if (starts("AT+QMTCONN=")) return "\r\nOK\r\n\r\n+QMTCONN: 0,0,0\r\n";
        if (starts("AT+QMTSUB=")) return connected = true, "\r\nOK\r\n\r\n+QMTSUB: 0,1,0,1\r\n";
        if (starts("AT+QPOWD")) return on = connected = false, "\r\nOK\r\n\r\nPOWERED DOWN\r\n";
        return "\r\nOK\r\n";
    }

    int times(std::string_view start) const {
        return static_cast<int>(std::ranges::count_if(heard, [&](const std::string& one) { return one.starts_with(start); }));
    }

private:
    std::size_t awaits_file_ = 0;
    std::string file_;
};

struct Bench {
    Settings settings = with_doorbell();
    FakeModem modem;
    Uptime now{};
    ModemDialog dialog;
    std::vector<Request> requests;
    std::vector<Uptime> resets;
    std::string for_ppp;
    std::vector<std::string> notes;

    explicit Bench(bool kept_on = false) : dialog(settings, kept_on, 0ms) {}

    void hear(const std::string& bytes) { for_ppp += bytes.substr(dialog.read(bytes, now)); }

    bool run_until(const std::function<bool()>& condition, Uptime limit = 2min) {
        for (const Uptime end = now + limit; now < end; now += 10ms) {
            if (condition()) return true;
            hear(modem.receive(dialog.poll(now)));
            if (auto note = dialog.take_note()) notes.push_back(*note);
            const Request request = dialog.take_request();
            if (request != Request::kNone) requests.push_back(request);
            if (request == Request::kReset) resets.push_back(now);
            if (request == Request::kHangUp) {
                modem.online = false;
                dialog.on_hung_up(now);
                hear("\r\nNO CARRIER\r\n");
            }
        }
        return condition();
    }
    bool gets_online() {
        const bool done = run_until([&] { return dialog.online(); });
        if (done) dialog.on_address();
        return done;
    }
    bool arms() {
        dialog.aim(Goal::kDoorbell);
        return run_until([&] { return dialog.armed(); });
    }
};

}  // namespace

TEST_CASE("the modem is set up, finds its network and connects") {
    Bench bench;
    REQUIRE(bench.gets_online());
    CHECK(bench.for_ppp == "\n~PPP");  // nothing of it may be lost
    CHECK(bench.modem.times(R"(AT+QURCCFG="urcport","uart1")") == 1);
    CHECK(bench.modem.times(R"(AT+CGDCONT=1,"IP","internet")") == 1);
    CHECK(bench.modem.times("AT+CEREG?") == 3);
    CHECK(bench.notes == std::vector<std::string>{"firmware EG916QGLAAR01A01M08"});
    CHECK(bench.requests.empty());
    CHECK(bench.dialog.poll(bench.now) == "");  // the port now belongs to PPP
}

TEST_CASE("before sleep, the modem keeps the doorbell") {
    Bench bench;
    REQUIRE(bench.gets_online());
    REQUIRE(bench.arms());
    CHECK(bench.requests == std::vector{Request::kHangUp});
    REQUIRE(bench.modem.files.size() == 1);
    CHECK(bench.modem.files.begin()->second == bench.settings.broker_ca);  // although it contains OK and ERROR
    CHECK(bench.modem.times(R"(AT+QSSLCFG="seclevel",0,1)") == 1);
    CHECK(bench.modem.times(R"(AT+QMTCFG="ssl",0,1,0)") == 1);
    CHECK(bench.modem.times(R"(AT+QMTOPEN=0,"broker.example",8883)") == 1);
    CHECK(bench.modem.times(R"(AT+QMTCONN=0,"chlorophyll-leaf-bell","bell","secret")") == 1);
    CHECK(bench.modem.times(R"(AT+QMTSUB=0,1,"chlorophyll/leaf/cmd",1)") == 1);

    SUBCASE("a command rings") {
        CHECK_FALSE(bench.dialog.rung());
        bench.hear("\r\n+QMTRECV: 0,1,\"chlorophyll/leaf/cmd\",2,\"{}\"\r\n");
        CHECK(bench.dialog.rung());
    }
    SUBCASE("the car is used after all") {
        bench.dialog.aim(Goal::kOnline);
        CHECK(bench.gets_online());
    }
    SUBCASE("the connection is lost before the ESP32 sleeps") {
        bench.hear("\r\n+QMTSTAT: 0,1\r\n");
        CHECK_FALSE(bench.dialog.armed());
        CHECK(bench.run_until([&] { return bench.dialog.off(); }));
    }
    SUBCASE("the certificate is sent only once") {
        bench.dialog.aim(Goal::kOnline);
        REQUIRE(bench.gets_online());
        bench.modem.connected = false;
        REQUIRE(bench.arms());
        CHECK(bench.modem.times("AT+QMTOPEN") == 2);
        CHECK(bench.modem.files.size() == 1);
    }
}

TEST_CASE("after sleep, the modem is not set up again, and its doorbell is kept") {
    Bench bench(true);
    bench.modem.connected = true;
    bench.hear("ain\",2,\"{}\"\r\n");  // the end of the message that woke the ESP32 up
    REQUIRE(bench.gets_online());
    CHECK(bench.now < 10s);
    CHECK(bench.modem.times("AT+QCFG") == 0);
    REQUIRE(bench.arms());
    CHECK(bench.modem.times("AT+QMTOPEN") == 0);
}

TEST_CASE("a modem left in a PPP connection comes back") {
    Bench bench(true);
    bench.modem.online = true;
    CHECK(bench.gets_online());
    CHECK(bench.modem.times("AT+CEREG?") == 3);
    CHECK(bench.requests.empty());
}

TEST_CASE("a doorbell that cannot be armed: the modem is turned off") {
    Bench bench;
    REQUIRE(bench.gets_online());
    bool sends_again = false;
    SUBCASE("the broker refuses the account") { bench.modem.answers["AT+QMTCONN="] = "\r\nOK\r\n\r\n+QMTCONN: 0,0,5\r\n"; }
    SUBCASE("the account may not read the commands") { bench.modem.answers["AT+QMTSUB"] = "\r\nOK\r\n\r\n+QMTSUB: 0,1,0,128\r\n"; }
    SUBCASE("no answer from the broker") {
        bench.modem.answers["AT+QMTOPEN"] = "\r\nOK\r\n";
        sends_again = true;
    }
    SUBCASE("the certificate is not the right one") {
        bench.modem.answers["AT+QMTOPEN"] = "\r\nOK\r\n\r\n+QMTOPEN: 0,5\r\n";
        sends_again = true;
    }
    SUBCASE("no account") { bench.settings.doorbell_user.clear(); }
    bench.dialog.aim(Goal::kDoorbell);
    CHECK(bench.run_until([&] { return bench.dialog.off(); }, 80s));
    CHECK_FALSE(bench.modem.on);
    CHECK(bench.modem.files.empty() == (sends_again || bench.settings.doorbell_user.empty()));
    for (const std::string& note : bench.notes) CHECK_FALSE(note.contains("secret"));
}

TEST_CASE("the modem is turned off properly, whatever it was doing") {
    Bench bench;
    SUBCASE("starting") {}
    SUBCASE("searching for a network") {
        bench.modem.registered_after = 1000;
        bench.run_until([] { return false; }, 20s);
    }
    SUBCASE("online") { REQUIRE(bench.gets_online()); }
    SUBCASE("armed") {
        REQUIRE(bench.gets_online());
        REQUIRE(bench.arms());
    }
    bench.dialog.aim(Goal::kOff);
    CHECK(bench.run_until([&] { return bench.dialog.off(); }, 30s));
    CHECK_FALSE(bench.modem.on);
}

TEST_CASE("a modem that does not answer is reset, less and less often") {
    Bench bench;
    bench.modem.on = false;
    bench.run_until([] { return false; }, 4h);
    REQUIRE(bench.resets.size() == 6);
    CHECK(bench.resets[0] <= 31s);
    CHECK(bench.resets[1] - bench.resets[0] >= 10min);
    CHECK(bench.resets[2] - bench.resets[1] >= 30min);
    CHECK(bench.resets[3] - bench.resets[2] >= 1h);

    bench.dialog.aim(Goal::kOff);
    CHECK(bench.run_until([&] { return bench.dialog.off(); }, 40s));  // and does not keep the ESP32 awake
}

TEST_CASE("without a SIM card, a network or a connection, a reset is tried") {
    Bench bench;
    Uptime limit = 1min;
    std::string note;
    SUBCASE("no card") { bench.modem.answers["AT+CPIN?"] = "\r\n+CME ERROR: 10\r\n", note = "no SIM card"; }
    SUBCASE("a card with a code") {
        bench.modem.answers["AT+CPIN?"] = "\r\n+CPIN: SIM PIN\r\n\r\nOK\r\n", note = "the SIM card asks for a code";
    }
    SUBCASE("no network") { bench.modem.registered_after = 1000, limit = 6min, note = "no network"; }
    SUBCASE("refused by the network") { bench.modem.answers["AT+CEREG?"] = "\r\n+CEREG: 0,3\r\n\r\nOK\r\n", limit = 6min, note = "no network"; }
    SUBCASE("calls refused") { bench.modem.answers["ATD"] = "\r\nNO CARRIER\r\n", note = "no connection"; }
    CHECK(bench.run_until([&] { return !bench.resets.empty(); }, limit));
    CHECK(std::ranges::contains(bench.notes, note));
    CHECK_FALSE(bench.dialog.online());
}

TEST_CASE("the last words of the modem are heard among the bytes of PPP") {
    Bench bench;
    CHECK_FALSE(bench.dialog.says_goodbye("~\x7d\r\nNO CARRIER\r\r\nNO CAR"));
    CHECK_FALSE(bench.dialog.says_goodbye("RIER\r"));
    CHECK(bench.dialog.says_goodbye("\n~"));
    CHECK_FALSE(bench.dialog.says_goodbye("\r\nNO CARRIER"));
}

TEST_CASE("a lost connection is dialled again, without a reset") {
    Bench bench;
    for (int i = 0; i < 5; ++i) {
        REQUIRE(bench.gets_online());
        bench.modem.online = false;
        bench.dialog.on_hung_up(bench.now);
        bench.hear("\r\nNO CARRIER\r\n");
    }
    CHECK(bench.requests.empty());
    SUBCASE("but one that never gives an address ends with a reset") {
        for (int i = 0; i < 3; ++i) {
            REQUIRE(bench.run_until([&] { return bench.dialog.online(); }));
            bench.modem.online = false;
            bench.dialog.on_hung_up(bench.now);
        }
        CHECK(bench.run_until([&] { return !bench.resets.empty(); }, 1s));
    }
}

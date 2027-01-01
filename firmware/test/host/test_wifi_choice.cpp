#include "core/wifi_choice.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;

namespace {

const std::vector<WifiNetwork> kOurs{{"home", "12345678"}, {"work", "12345678"}, {"club", ""}};
using Seen = std::vector<SeenNetwork>;

struct Chooser {
    WifiChooser chooser{kOurs, true};
    Uptime now = 1s;

    std::string choose(const Seen& seen) {
        const auto network = chooser.choose(seen, now);
        return network ? network->ssid : "";
    }
    // How long it stays on a network in this state.
    Uptime stays(bool has_address, bool broker, Uptime limit = 1h) {
        const Uptime start = now;
        while (now - start < limit && !chooser.give_up(now, has_address, broker)) now += 1s;
        return now - start;
    }
};

}  // namespace

TEST_CASE_FIXTURE(Chooser, "ours first, the strongest one, then the open ones") {
    CHECK(choose({{"cafe", -30, true}, {"home", -80, false}, {"work", -60, false}}) == "work");
    CHECK(choose({{"cafe", -70, true}, {"hotel", -50, true}, {"neighbour", -20, false}}) == "hotel");
    CHECK(choose({{"far", -90, true}}) == "");
    CHECK(choose({{"home", -89, false}}) == "home");
    CHECK(choose({}) == "");
}

TEST_CASE("open networks only if the owner accepts them") {
    WifiChooser chooser(kOurs, false);
    const Seen seen{{"cafe", -30, true}};
    CHECK_FALSE(chooser.choose(seen, 1s));
    const Seen club{{"cafe", -30, true}, {"club", -80, true}};
    CHECK(chooser.choose(club, 1s)->ssid == "club");  // open, but one of ours
}

TEST_CASE_FIXTURE(Chooser, "a network that only has the name of ours is not ours") {
    CHECK(choose({{"home", -30, true}}) == "");
    CHECK(choose({{"club", -30, false}}) == "");
    CHECK(choose({{"home", -30, true}, {"home", -80, false}}) == "home");
    CHECK(chooser.choose(Seen{{"home", -30, true}, {"home", -80, false}}, now)->password == "12345678");
}

TEST_CASE_FIXTURE(Chooser, "a network without the broker is left, and another one tried") {
    const Seen seen{{"hotel", -40, true}, {"cafe", -50, true}, {"station", -60, true}};
    CHECK(choose(seen) == "hotel");
    CHECK(stays(true, false) == 20s);
    CHECK(choose(seen) == "cafe");
    CHECK(stays(false, false) == 20s);
    CHECK(choose(seen) == "station");
    CHECK(stays(true, true, 2h) == 2h);  // works: stays
    chooser.on_lost(now);
    now += 1s;
    CHECK(choose({{"station", -60, true}}) == "station");  // it worked before
    chooser.on_lost(now);                                // not this time
    CHECK(choose({{"station", -60, true}}) == "");
    now += 6min;
    CHECK(choose({{"station", -60, true}}) == "station");
}

TEST_CASE_FIXTURE(Chooser, "when nothing works, ours are tried again in turn") {
    const Seen seen{{"home", -40, false}, {"work", -50, false}};
    CHECK(choose(seen) == "home");
    CHECK(stays(true, false) == 30s);
    CHECK(choose(seen) == "work");
    CHECK(stays(true, false) == 30s);
    CHECK(choose(seen) == "home");
    CHECK(stays(true, false) == 30s);
    CHECK(choose(seen) == "work");
}

TEST_CASE_FIXTURE(Chooser, "a hidden network may be one of ours") {
    CHECK(choose({{"", -40, false}, {"cafe", -30, true}}) == "home");
    chooser.on_lost(now);
    CHECK(choose({{"", -40, false}, {"cafe", -30, true}}) == "work");
}

TEST_CASE_FIXTURE(Chooser, "driving past a thousand networks") {
    for (int i = 0; i < 1000; ++i) {
        choose({{"open " + std::to_string(i), -50, true}});
        chooser.on_lost(now);
        now += 1s;
    }
    CHECK(choose({{"open 999", -50, true}}) == "");
}

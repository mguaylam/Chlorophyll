#include "core/settings.hpp"

#include <doctest/doctest.h>

#include <string>

using namespace chlorophyll;

namespace {

Settings good() {
    Settings settings;
    settings.car_id = "k7_Qx-2";
    settings.access_password = "correct horse";
    settings.wifi = {{"Maison été", "12345678"}, {"Café", ""}};
    settings.broker_host = "broker.example";
    settings.broker_user = "car";
    settings.broker_password = "a \"quoted\" one";
    settings.broker_ca = "-----BEGIN CERTIFICATE-----\nabc\n-----END CERTIFICATE-----\n";
    return settings;
}

// The field refused once `change` is made.
template <typename Change>
std::string_view refused(Change change) {
    Settings settings = good();
    change(settings);
    const auto parsed = parse_settings(to_json(settings));
    return parsed ? "" : parsed.error();
}

}  // namespace

TEST_CASE("settings survive a round trip") {
    Settings settings = good();
    CHECK(parse_settings(to_json(settings)) == settings);
    settings.wifi.clear();
    settings.open_wifi = true;
    settings.broker_port = 1234;
    settings.contacts_swapped = true;
    settings.time_server = "10.0.0.1";
    CHECK(parse_settings(to_json(settings)) == settings);
}

TEST_CASE("the optional settings have a default value") {
    const auto settings = parse_settings(
        R"({"car_id":"a","access_password":"12345678","wifi":[{"ssid":"b"}],"broker_host":"c",
            "broker_ca":"-----BEGIN CERTIFICATE----------END CERTIFICATE-----"})");
    REQUIRE(settings);
    CHECK(settings->broker_port == 8883);
    CHECK(settings->time_server == "pool.ntp.org");
    CHECK_FALSE(settings->contacts_swapped);
}

TEST_CASE("settings that cannot work are refused, by name") {
    CHECK(refused([](Settings&) {}) == "");
    CHECK(refused([](Settings& s) { s.car_id = ""; }) == "car_id");
    CHECK(refused([](Settings& s) { s.car_id = "a/#"; }) == "car_id");
    CHECK(refused([](Settings& s) { s.car_id = std::string(33, 'a'); }) == "car_id");
    CHECK(refused([](Settings& s) { s.access_password = ""; }) == "access_password");
    CHECK(refused([](Settings& s) { s.access_password = "1234567"; }) == "access_password");
    CHECK(refused([](Settings& s) { s.wifi.clear(); }) == "wifi");
    CHECK(refused([](Settings& s) { s.wifi[0].ssid = ""; }) == "wifi");
    CHECK(refused([](Settings& s) { s.wifi[0].ssid = std::string(33, 'a'); }) == "wifi");
    CHECK(refused([](Settings& s) { s.wifi[1].ssid = s.wifi[0].ssid; }) == "wifi");
    CHECK(refused([](Settings& s) { s.wifi[0].password = "1234567"; }) == "wifi");
    CHECK(refused([](Settings& s) { s.wifi[0].password = std::string(64, 'a'); }) == "wifi");
    const auto with_networks = [](int count) {
        return refused([&](Settings& s) {
            s.wifi.clear();
            for (int i = 0; i < count; ++i) s.wifi.push_back({std::to_string(i), ""});
        });
    };
    CHECK(with_networks(20) == "");
    CHECK(with_networks(21) == "wifi");
    CHECK(refused([](Settings& s) { s.broker_host = ""; }) == "broker_host");
    CHECK(refused([](Settings& s) { s.broker_host = "mqtt://a"; }) == "broker_host");
    CHECK(refused([](Settings& s) { s.broker_port = 0; }) == "broker_port");
    CHECK(refused([](Settings& s) { s.broker_user = "a\nb"; }) == "broker_user");
    CHECK(refused([](Settings& s) { s.broker_password = std::string(129, 'a'); }) == "broker_password");
    CHECK(refused([](Settings& s) { s.broker_ca = ""; }) == "broker_ca");  // never without TLS
    CHECK(refused([](Settings& s) { s.broker_ca.resize(40); }) == "broker_ca");
    CHECK(refused([](Settings& s) { s.time_server = ""; }) == "time_server");
}

TEST_CASE("settings of another shape are refused") {
    CHECK(parse_settings("").error() == "json");
    CHECK(parse_settings("[]").error() == "json");
    CHECK(parse_settings(R"({"car_id":12})").error() == "car_id");
    CHECK(parse_settings(R"({"wifi":"home"})").error() == "wifi");
    CHECK(parse_settings(R"({"wifi":["home"]})").error() == "wifi");
    CHECK(parse_settings(R"({"wifi":[{"ssid":"home","password":1}]})").error() == "wifi");
    CHECK(parse_settings(R"({"broker_port":70000})").error() == "broker_port");
    CHECK(parse_settings(R"({"contacts_swapped":"yes"})").error() == "contacts_swapped");
}

TEST_CASE("the page never receives a password") {
    Settings settings = good();
    const std::string json = public_json(settings);
    CHECK_FALSE(json.contains("12345678"));
    CHECK_FALSE(json.contains("quoted"));
    CHECK_FALSE(json.contains("horse"));
    CHECK(json.contains(R"("access_password_set":true)"));
    CHECK(json.contains(R"("wifi":[{"ssid":"Maison été","password_set":true},{"ssid":"Café","password_set":false}])"));
    CHECK(json.contains(R"("broker_password_set":true)"));
}

TEST_CASE("the page changes only what it sends") {
    const Settings before = good();
    CHECK(change_settings(before, "{}") == before);
    CHECK(change_settings(before, public_json(before)) == before);

    Settings after = before;
    after.time_server = "10.0.0.1";
    CHECK(change_settings(before, R"({"time_server":"10.0.0.1"})") == after);
    CHECK(change_settings(before, R"({"broker_port":0})").error() == "broker_port");
}

TEST_CASE("a password is never sent to another network or broker") {
    const auto changed = [](std::string_view json) { return change_settings(good(), json).value(); };
    using Networks = std::vector<WifiNetwork>;
    CHECK(changed(R"({"wifi":[{"ssid":"other"},{"ssid":"Maison été"}]})").wifi ==
          Networks{{"other", ""}, {"Maison été", "12345678"}});
    CHECK(changed(R"({"wifi":[{"ssid":"other"}]})").broker_password == good().broker_password);
    CHECK(changed(R"({"wifi":[{"ssid":"Maison été","password":"abcdefgh"}]})").wifi == Networks{{"Maison été", "abcdefgh"}});
    CHECK(changed(R"({"wifi":[{"ssid":"Maison été","password":""}]})").wifi == Networks{{"Maison été", ""}});
    CHECK(changed(R"({"wifi":[],"open_wifi":true})").wifi.empty());
    for (const char* json : {R"({"broker_host":"evil.example"})", R"({"broker_port":1})", R"({"broker_user":"x"})",
                             R"({"broker_ca":"-----BEGIN CERTIFICATE-----x-----END CERTIFICATE-----"})"}) {
        CHECK(changed(json).broker_password == "");
        CHECK(changed(json).wifi == good().wifi);
    }
}

TEST_CASE("settings of the modem") {
    Settings settings = good();
    settings.wifi.clear();
    settings.cellular = true;  // a car that never sees a Wi-Fi network
    settings.apn = "internet.example";
    settings.doorbell_user = "bell";
    settings.doorbell_password = "ding dong";
    CHECK(parse_settings(to_json(settings)) == settings);
    CHECK_FALSE(public_json(settings).contains("ding"));
    CHECK(public_json(settings).contains(R"("doorbell_password_set":true)"));
    CHECK(change_settings(settings, R"({"broker_user":"x"})")->doorbell_password == "ding dong");
    CHECK(change_settings(settings, R"({"broker_host":"evil.example"})")->doorbell_password.empty());
    CHECK(change_settings(settings, R"({"doorbell_user":"x"})")->doorbell_password.empty());

    // They go between quotes into a command.
    CHECK(refused([](Settings& s) { s.apn = "a\",\"b"; }) == "apn");
    CHECK(refused([](Settings& s) { s.doorbell_user = "a\r\nAT"; }) == "doorbell_user");
    CHECK(refused([](Settings& s) { s.doorbell_password = "a\""; }) == "doorbell_password");
    CHECK(refused([](Settings& s) { s.doorbell_user = s.broker_user; }) == "doorbell_user");
}

TEST_CASE("settings of the navigation unit") {
    const std::string broker = R"("car_id":"a","access_password":"12345678","wifi":[{"ssid":"b"}],"broker_host":"c","broker_ca":)"
                               R"("-----BEGIN CERTIFICATE-----x-----END CERTIFICATE-----")";
    const auto with = [&](const std::string& more) { return parse_settings("{" + broker + more + "}"); };
    CHECK_FALSE(with("")->navigation);
    const auto settings = with(R"(,"navigation":true,"vin":"SJNFAAZE0U0000000","carwings_host":"d","carwings_key":"k")");
    REQUIRE(settings);
    CHECK(parse_settings(to_json(*settings)) == settings);
    CHECK_FALSE(public_json(*settings).contains(R"("k")"));
    CHECK(public_json(*settings).contains(R"("carwings_key_set":true)"));
    CHECK(change_settings(*settings, R"({"other_sites":true})")->carwings_key == "k");
    CHECK(change_settings(*settings, R"({"carwings_host":"e"})")->carwings_key.empty());

    CHECK(with(R"(,"vin":"too short")").error() == "vin");
    CHECK(with(R"(,"dcm_id":"1234567890\r\n")").error() == "dcm_id");
    CHECK(with(R"(,"carwings_key":"a\r\nb")").error() == "carwings_key");
    CHECK(with(R"(,"megabytes_per_day":0)").error() == "megabytes_per_day");
}

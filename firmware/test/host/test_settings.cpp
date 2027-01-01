#include "core/settings.hpp"

#include <doctest/doctest.h>

#include <string>

using namespace chlorophyll;

namespace {

Settings good() {
    Settings settings;
    settings.car_id = "k7_Qx-2";
    settings.wifi_ssid = "Maison été";
    settings.wifi_password = "12345678";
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
    settings.wifi_password.clear();
    settings.broker_port = 1234;
    settings.contacts_swapped = true;
    settings.time_server = "10.0.0.1";
    CHECK(parse_settings(to_json(settings)) == settings);
}

TEST_CASE("the optional settings have a default value") {
    const auto settings = parse_settings(
        R"({"car_id":"a","wifi_ssid":"b","broker_host":"c",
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
    CHECK(refused([](Settings& s) { s.wifi_ssid = ""; }) == "wifi_ssid");
    CHECK(refused([](Settings& s) { s.wifi_ssid = std::string(33, 'a'); }) == "wifi_ssid");
    CHECK(refused([](Settings& s) { s.wifi_password = "1234567"; }) == "wifi_password");
    CHECK(refused([](Settings& s) { s.wifi_password = std::string(64, 'a'); }) == "wifi_password");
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
    CHECK(parse_settings(R"({"broker_port":70000})").error() == "broker_port");
    CHECK(parse_settings(R"({"contacts_swapped":"yes"})").error() == "contacts_swapped");
}

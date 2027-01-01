#include "core/settings.hpp"

#include "command_json.hpp"

#include <algorithm>
#include <set>

namespace chlorophyll {
namespace {

bool printable(std::string_view text) {
    return std::ranges::all_of(text, [](unsigned char c) { return c >= 0x20 && c != 0x7F; });
}

// Also part of the topics, where + # and / have a meaning.
bool valid_car_id(std::string_view id) {
    const auto allowed = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    };
    return !id.empty() && id.size() <= 32 && std::ranges::all_of(id, allowed);
}

bool valid_host(std::string_view host) {
    return !host.empty() && host.size() <= 253 && printable(host) && host.find_first_of(" /:@") == host.npos;
}

// The limits of WPA. Empty: open network.
bool valid_wifi_password(std::string_view password) {
    return password.empty() || (password.size() >= 8 && password.size() <= 63 && printable(password));
}

bool valid_networks(const std::vector<WifiNetwork>& networks) {
    std::set<std::string_view> names;
    return networks.size() <= 20 && std::ranges::all_of(networks, [&](const WifiNetwork& network) {
               return !network.ssid.empty() && network.ssid.size() <= 32 && valid_wifi_password(network.password) &&
                      names.insert(network.ssid).second;
           });
}

bool looks_like_pem(std::string_view text, std::size_t longest) {
    return text.size() <= longest && text.starts_with("-----BEGIN CERTIFICATE-----") &&
           text.contains("-----END CERTIFICATE-----");
}

// Also part of an answer to the navigation unit.
bool valid_identity(std::string_view text, std::size_t size) {
    const auto allowed = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); };
    return text.empty() || (text.size() == size && std::ranges::all_of(text, allowed));
}

// Between quotes in a command of the modem, which has no way to write one inside.
bool valid_for_modem(std::string_view text, std::size_t longest) {
    return text.size() <= longest && printable(text) && text.find_first_of("\"\\") == text.npos;
}

// Part of a header: a space would be a second value.
bool valid_key(std::string_view key) { return key.size() <= 128 && printable(key) && !key.contains(' '); }

}  // namespace

std::expected<Settings, std::string_view> parse_settings(std::string_view json) { return change_settings({}, json); }

std::expected<Settings, std::string_view> change_settings(const Settings& current, std::string_view text) {
    JsonDocument json;
    if (deserializeJson(json, text.data(), text.size()) || !json.is<JsonObjectConst>()) return std::unexpected("json");

    Settings settings = current;
    // A missing field keeps its value. One of another type is an error.
    std::string_view wrong;
    const auto read = [&]<typename T>(const char* name, T& field) {
        const JsonVariantConst value = json[name];
        if (value.isNull()) return;
        if (value.is<T>()) {
            field = value.as<T>();
        } else if (wrong.empty()) {
            wrong = name;
        }
    };
    read("car_id", settings.car_id);
    read("access_password", settings.access_password);
    read("open_wifi", settings.open_wifi);
    read("cellular", settings.cellular);
    read("apn", settings.apn);
    read("broker_host", settings.broker_host);
    read("broker_port", settings.broker_port);
    read("broker_user", settings.broker_user);
    read("broker_password", settings.broker_password);
    read("doorbell_user", settings.doorbell_user);
    read("doorbell_password", settings.doorbell_password);
    read("broker_ca", settings.broker_ca);
    read("time_server", settings.time_server);
    read("answer_car", settings.answer_car);
    read("contacts_swapped", settings.contacts_swapped);
    read("navigation", settings.navigation);
    read("vin", settings.vin);
    read("dcm_id", settings.dcm_id);
    read("carwings_host", settings.carwings_host);
    read("carwings_port", settings.carwings_port);
    read("carwings_key", settings.carwings_key);
    read("carwings_ca", settings.carwings_ca);
    read("other_sites", settings.other_sites);
    read("megabytes_per_day", settings.megabytes_per_day);
    if (!wrong.empty()) return std::unexpected(wrong);

    if (const JsonVariantConst networks = json["wifi"]; !networks.isNull()) {
        if (!networks.is<JsonArrayConst>()) return std::unexpected("wifi");
        settings.wifi.clear();
        for (const JsonVariantConst item : networks.as<JsonArrayConst>()) {
            const JsonVariantConst password = item["password"];
            if (!item["ssid"].is<std::string>() || !(password.isNull() || password.is<std::string>())) return std::unexpected("wifi");
            WifiNetwork network{item["ssid"].as<std::string>(), password.isNull() ? "" : password.as<std::string>()};
            const auto before = std::ranges::find(current.wifi, network.ssid, &WifiNetwork::ssid);
            if (password.isNull() && before != current.wifi.end()) network.password = before->password;
            settings.wifi.push_back(std::move(network));
        }
    }
    const bool same_broker = settings.broker_host == current.broker_host && settings.broker_port == current.broker_port &&
                             settings.broker_ca == current.broker_ca;
    if (!(same_broker && settings.broker_user == current.broker_user) && json["broker_password"].isNull()) {
        settings.broker_password.clear();
    }
    if (!(same_broker && settings.doorbell_user == current.doorbell_user) && json["doorbell_password"].isNull()) {
        settings.doorbell_password.clear();
    }
    const bool same_carwings = settings.carwings_host == current.carwings_host &&
                               settings.carwings_port == current.carwings_port && settings.carwings_ca == current.carwings_ca;
    if (!same_carwings && json["carwings_key"].isNull()) settings.carwings_key.clear();

    if (!valid_car_id(settings.car_id)) return std::unexpected("car_id");
    if (settings.access_password.empty() || !valid_wifi_password(settings.access_password)) {
        return std::unexpected("access_password");  // never open once there is something to protect
    }
    if (!valid_networks(settings.wifi) || (settings.wifi.empty() && !settings.open_wifi && !settings.cellular)) {
        return std::unexpected("wifi");
    }
    if (!valid_for_modem(settings.apn, 99)) return std::unexpected("apn");
    if (!valid_host(settings.broker_host)) return std::unexpected("broker_host");
    if (settings.broker_port == 0) return std::unexpected("broker_port");
    if (settings.broker_user.size() > 128 || !printable(settings.broker_user)) return std::unexpected("broker_user");
    if (settings.broker_password.size() > 128 || !printable(settings.broker_password)) {
        return std::unexpected("broker_password");
    }
    if (!valid_for_modem(settings.doorbell_user, 128)) return std::unexpected("doorbell_user");
    if (!valid_for_modem(settings.doorbell_password, 128)) return std::unexpected("doorbell_password");
    // The modem must not hold the account that reports for the car.
    if (!settings.doorbell_user.empty() && settings.doorbell_user == settings.broker_user) return std::unexpected("doorbell_user");
    if (!looks_like_pem(settings.broker_ca, 8192)) return std::unexpected("broker_ca");
    if (!valid_host(settings.time_server)) return std::unexpected("time_server");
    if (!valid_identity(settings.vin, 17)) return std::unexpected("vin");
    if (!valid_identity(settings.dcm_id, 12)) return std::unexpected("dcm_id");
    if (!settings.carwings_host.empty() && !valid_host(settings.carwings_host)) return std::unexpected("carwings_host");
    if (settings.carwings_port == 0) return std::unexpected("carwings_port");
    if (!valid_key(settings.carwings_key)) return std::unexpected("carwings_key");
    if (!settings.carwings_ca.empty() && !looks_like_pem(settings.carwings_ca, 4096)) return std::unexpected("carwings_ca");
    if (settings.megabytes_per_day < 1 || settings.megabytes_per_day > 1000) return std::unexpected("megabytes_per_day");
    return settings;
}

namespace {

JsonDocument without_passwords(const Settings& settings) {
    JsonDocument json;
    json["car_id"] = settings.car_id;
    for (std::size_t i = 0; i < settings.wifi.size(); ++i) json["wifi"][i]["ssid"] = settings.wifi[i].ssid;
    json["open_wifi"] = settings.open_wifi;
    json["cellular"] = settings.cellular;
    json["apn"] = settings.apn;
    json["broker_host"] = settings.broker_host;
    json["broker_port"] = settings.broker_port;
    json["broker_user"] = settings.broker_user;
    json["doorbell_user"] = settings.doorbell_user;
    json["broker_ca"] = settings.broker_ca;
    json["time_server"] = settings.time_server;
    json["answer_car"] = settings.answer_car;
    json["contacts_swapped"] = settings.contacts_swapped;
    json["navigation"] = settings.navigation;
    json["vin"] = settings.vin;
    json["dcm_id"] = settings.dcm_id;
    json["carwings_host"] = settings.carwings_host;
    json["carwings_port"] = settings.carwings_port;
    json["carwings_ca"] = settings.carwings_ca;
    json["other_sites"] = settings.other_sites;
    json["megabytes_per_day"] = settings.megabytes_per_day;
    return json;
}

std::string text_of(const JsonDocument& json) {
    std::string text;
    serializeJson(json, text);
    return text;
}

}  // namespace

std::string to_json(const Settings& settings) {
    JsonDocument json = without_passwords(settings);
    for (std::size_t i = 0; i < settings.wifi.size(); ++i) json["wifi"][i]["password"] = settings.wifi[i].password;
    json["access_password"] = settings.access_password;
    json["broker_password"] = settings.broker_password;
    json["doorbell_password"] = settings.doorbell_password;
    json["carwings_key"] = settings.carwings_key;
    return text_of(json);
}

std::string public_json(const Settings& settings) {
    JsonDocument json = without_passwords(settings);
    for (std::size_t i = 0; i < settings.wifi.size(); ++i) {
        json["wifi"][i]["password_set"] = !settings.wifi[i].password.empty();
    }
    json["access_password_set"] = !settings.access_password.empty();
    json["broker_password_set"] = !settings.broker_password.empty();
    json["doorbell_password_set"] = !settings.doorbell_password.empty();
    json["carwings_key_set"] = !settings.carwings_key.empty();
    return text_of(json);
}

}  // namespace chlorophyll

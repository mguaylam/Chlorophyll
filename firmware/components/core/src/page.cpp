#include "core/page.hpp"

#include "command_json.hpp"

#include <algorithm>

namespace chlorophyll {

std::string to_json(const PageStatus& status) {
    JsonDocument json;
    json["version"] = status.version;
    json["on_trial"] = status.on_trial;
    json["configured"] = status.configured;
    json["network"] = status.network;
    json["connected"] = status.connected;
    json["ignition"] = status.ignition;
    if (status.battery_mv) json["battery_mv"] = *status.battery_mv;
    json["update_refusal"] = status.update_refusal;
    json["release"]["step"] = name_of(status.release.step);
    json["release"]["tag"] = status.release.tag;
    json["release"]["percent"] = status.release.percent;
    json["release"]["error"] = status.release.error;
    std::string text;
    serializeJson(json, text);
    return text;
}

std::string error_json(std::string_view error) {
    JsonDocument json;
    json["error"] = error;
    std::string text;
    serializeJson(json, text);
    return text;
}

bool asked_by_number(std::string_view host) {
    return !host.empty() && std::ranges::all_of(host, [](char c) { return (c >= '0' && c <= '9') || c == '.' || c == ':'; });
}

}  // namespace chlorophyll

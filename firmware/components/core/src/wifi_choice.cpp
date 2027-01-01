#include "core/wifi_choice.hpp"

#include <algorithm>

namespace chlorophyll {
namespace {

constexpr Uptime kToConnect = 20s;    // address included
constexpr Uptime kToAnswer = 20s;     // the broker, through an open network
constexpr Uptime kToAnswerKnown = 30s;
constexpr Uptime kAside = 5min;
constexpr int kTooWeak = -85;  // dBm: an open network that far only wastes time
constexpr std::size_t kMostAside = 32;  // a car drives past many networks

}  // namespace

bool WifiChooser::aside(const std::string& ssid, Uptime now) const {
    const auto found = aside_.find(ssid);
    return found != aside_.end() && now < found->second;
}

bool WifiChooser::is_known(const std::string& ssid) const { return std::ranges::contains(known_, ssid, &WifiNetwork::ssid); }

std::optional<WifiNetwork> WifiChooser::choose(std::span<const SeenNetwork> seen, Uptime now) {
    std::vector<SeenNetwork> sorted(seen.begin(), seen.end());
    std::ranges::stable_sort(sorted, std::ranges::greater{}, &SeenNetwork::strength);

    std::vector<WifiNetwork> ours, others;
    for (const SeenNetwork& network : sorted) {
        // A network with the name of ours but without its password is somebody else's.
        const auto known = std::ranges::find_if(known_, [&](const WifiNetwork& k) {
            return k.ssid == network.ssid && k.password.empty() == network.open;
        });
        if (known != known_.end()) {
            ours.push_back(*known);
        } else if (open_ones_ && network.open && !network.ssid.empty() && !is_known(network.ssid) && network.strength >= kTooWeak) {
            others.push_back({network.ssid, ""});
        }
    }
    if (std::ranges::any_of(sorted, [](const SeenNetwork& network) { return network.ssid.empty(); })) {
        for (const WifiNetwork& network : known_) {  // one of ours may be hidden
            if (!std::ranges::contains(ours, network.ssid, &WifiNetwork::ssid)) ours.push_back(network);
        }
    }

    const auto fresh = [&](const WifiNetwork& network) { return !aside(network.ssid, now); };
    current_.reset();
    if (const auto found = std::ranges::find_if(ours, fresh); found != ours.end()) current_ = *found;
    else if (const auto open = std::ranges::find_if(others, fresh); open != others.end()) current_ = *open;
    else if (!ours.empty()) {  // better than nothing: the one put aside first
        current_ = *std::ranges::min_element(ours, {}, [&](const WifiNetwork& network) { return aside_[network.ssid]; });
    }
    waiting_since_ = now;
    had_address_ = worked_ = false;
    return current_;
}

bool WifiChooser::give_up(Uptime now, bool has_address, bool broker_answers) {
    if (!current_) return false;
    if (broker_answers) worked_ = true;
    if (broker_answers || has_address != had_address_) waiting_since_ = now;
    had_address_ = has_address;
    const Uptime patience = !has_address ? kToConnect : is_known(current_->ssid) ? kToAnswerKnown : kToAnswer;
    if (now - waiting_since_ < patience) return false;
    put_aside(now);
    return true;
}

void WifiChooser::on_lost(Uptime now) {
    if (!current_) return;
    if (worked_) current_.reset();  // out of range for a moment: it may come back
    else put_aside(now);
}

void WifiChooser::put_aside(Uptime now) {
    std::erase_if(aside_, [&](const auto& entry) { return entry.second <= now; });
    if (aside_.size() >= kMostAside) aside_.erase(std::ranges::min_element(aside_, {}, [](const auto& e) { return e.second; }));
    aside_[current_->ssid] = now + kAside;
    current_.reset();
}

}  // namespace chlorophyll

#pragma once

#include "core/settings.hpp"
#include "core/time.hpp"

#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace chlorophyll {

struct SeenNetwork {
    std::string ssid;  // empty: hidden
    int strength = 0;  // dBm
    bool open = false;
};

// Which Wi-Fi network to try next. A network is only good if the broker answers through it: an open one often leads to
// a page that asks for a password or a click. Ours first, then the open ones if the owner accepts them.
class WifiChooser {
public:
    WifiChooser(std::vector<WifiNetwork> known, bool open_ones) : known_(std::move(known)), open_ones_(open_ones) {}

    // After a scan. Nothing: scan again later.
    std::optional<WifiNetwork> choose(std::span<const SeenNetwork> seen, Uptime now);

    // To be called often while on the chosen network. True: leave it, and scan again.
    bool give_up(Uptime now, bool has_address, bool broker_answers);

    // The connection failed or was lost.
    void on_lost(Uptime now);

private:
    bool aside(const std::string& ssid, Uptime now) const;
    bool is_known(const std::string& ssid) const;
    void put_aside(Uptime now);

    std::vector<WifiNetwork> known_;
    bool open_ones_;
    std::optional<WifiNetwork> current_;
    Uptime waiting_since_{};
    bool had_address_ = false;
    bool worked_ = false;
    std::map<std::string, Uptime> aside_;  // until when
};

}  // namespace chlorophyll

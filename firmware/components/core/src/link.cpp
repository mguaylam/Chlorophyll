#include "core/link.hpp"

namespace chlorophyll {
namespace {

constexpr Uptime kPatience = 45s;  // a modem takes some 10 to 30 s to find its network [TO MEASURE]
constexpr Uptime kUseless = 60s;    // connected, and still no broker
constexpr Uptime kDistrust = 30min;
constexpr Uptime kSteady = 2min;    // cellular that comes and goes does not count as working

}  // namespace

Link LinkSelector::poll(Uptime now, bool cellular_up, bool wifi_up, bool broker_answers) {
    if (link_ != Link::kCellular || !cellular_up || broker_answers) last_answer_ = now;
    if (now - last_answer_ >= kUseless) distrusted_until_ = now + kDistrust;
    const bool distrusted = now < distrusted_until_;
    if (distrusted && wifi_up) cellular_up = false;  // without Wi-Fi, it is still the only way

    if (cellular_up != cellular_up_) {
        cellular_up_ = cellular_up;
        cellular_changed_ = now;
    }
    const bool steady = cellular_up && now - cellular_changed_ >= kSteady;
    if (steady) last_steady_ = now, wifi_wanted_ = false;
    if (distrusted || (!cellular_up && now - last_steady_ >= kPatience)) wifi_wanted_ = true;

    const bool stay_on_wifi = link_ == Link::kWifi && wifi_up && !steady;
    if (cellular_up && !stay_on_wifi) {
        link_ = Link::kCellular;
    } else if (wifi_wanted_ && wifi_up) {
        link_ = Link::kWifi;
    } else {
        link_ = Link::kNone;
    }
    return link_;
}

}  // namespace chlorophyll

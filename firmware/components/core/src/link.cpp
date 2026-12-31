#include "core/link.hpp"

namespace chlorophyll {
namespace {

constexpr Uptime kPatience = 45s;  // a modem takes some 10 to 30 s to find its network [TO MEASURE]
constexpr Uptime kSteady = 2min;    // cellular that comes and goes does not count as working

}  // namespace

Link LinkSelector::poll(Uptime now, bool cellular_up, bool wifi_up) {
    if (cellular_up != cellular_up_) {
        cellular_up_ = cellular_up;
        cellular_changed_ = now;
    }
    const bool steady = cellular_up && now - cellular_changed_ >= kSteady;
    if (steady) last_steady_ = now, wifi_wanted_ = false;
    if (!cellular_up && now - last_steady_ >= kPatience) wifi_wanted_ = true;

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

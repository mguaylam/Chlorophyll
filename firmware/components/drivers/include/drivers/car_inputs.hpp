#pragma once

#include "core/wake.hpp"

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"

#include <optional>

namespace chlorophyll {

// 12 V battery, accessory and ignition contacts.
class CarInputs {
public:
    // swapped: ACC and IGN are the other way round on this car. They come from the manual, and were not
    // measured yet (docs/pinout.md).
    explicit CarInputs(bool swapped);

    esp_err_t start();
    void poll(Uptime now);

    bool ignition() const { return ignition_on_; }
    bool accessory() const { return accessory_on_; }
    bool changing() const { return ignition_.changing() || accessory_.changing(); }  // not believed yet
    std::optional<int> battery_mv() const { return battery_mv_; }  // empty if it cannot be read

private:
    std::optional<int> read_battery() const;

    int accessory_pin_;
    int ignition_pin_;
    Steady accessory_;
    Steady ignition_;
    bool accessory_on_ = false;
    bool ignition_on_ = false;

    adc_oneshot_unit_handle_t adc_ = nullptr;
    adc_cali_handle_t calibration_ = nullptr;
    std::optional<int> battery_mv_;
};

}  // namespace chlorophyll

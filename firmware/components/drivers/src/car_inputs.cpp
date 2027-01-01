#include "drivers/car_inputs.hpp"

#include "board/pins.hpp"

#include "driver/gpio.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_check.h"
#include "sdkconfig.h"

namespace chlorophyll {
namespace {

constexpr char kTag[] = "inputs";

constexpr adc_channel_t kChannel = ADC_CHANNEL_0;  // GPIO1
static_assert(board::kVbatSense == 1);
constexpr adc_atten_t kRange = ADC_ATTEN_DB_6;  // 16 V gives 1.45 V
constexpr int kDivider = 11;                    // 1 Mohm over 100 kohm
constexpr int kSamples = 16;
constexpr int kImplausibleMv = 5000;  // the board would not run: a broken wire, not a battery

bool is_low([[maybe_unused]] int gpio) {
#if CONFIG_CHLOROPHYLL_EMULATOR
    return false;  // its pins all read 0: the ignition would be on for ever
#else
    return gpio_get_level(static_cast<gpio_num_t>(gpio)) == 0;
#endif
}

}  // namespace

CarInputs::CarInputs(bool swapped)
    : accessory_pin_(swapped ? board::kIgnN : board::kAccN),
      ignition_pin_(swapped ? board::kAccN : board::kIgnN),
      accessory_(is_low(accessory_pin_)),
      ignition_(is_low(ignition_pin_)) {}

esp_err_t CarInputs::start() {
#if CONFIG_CHLOROPHYLL_EMULATOR
    return ESP_OK;
#else
    adc_oneshot_unit_init_cfg_t unit = {};
    unit.unit_id = ADC_UNIT_1;
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&unit, &adc_), kTag, "ADC");
    const adc_oneshot_chan_cfg_t channel = {.atten = kRange, .bitwidth = ADC_BITWIDTH_12};
    ESP_RETURN_ON_ERROR(adc_oneshot_config_channel(adc_, kChannel, &channel), kTag, "ADC channel");
    // Uses the values that Espressif measured on this very chip.
    const adc_cali_curve_fitting_config_t curve = {
        .unit_id = ADC_UNIT_1, .chan = kChannel, .atten = kRange, .bitwidth = ADC_BITWIDTH_12};
    return adc_cali_create_scheme_curve_fitting(&curve, &calibration_);
#endif
}

void CarInputs::poll(Uptime now) {
    accessory_on_ = accessory_.poll(now, is_low(accessory_pin_));
    ignition_on_ = ignition_.poll(now, is_low(ignition_pin_));
    battery_mv_ = read_battery();
}

std::optional<int> CarInputs::read_battery() const {
#if CONFIG_CHLOROPHYLL_EMULATOR
    return 12600;  // it has no ADC
#else
    if (!calibration_) return std::nullopt;
    int sum = 0;
    for (int i = 0; i < kSamples; ++i) {
        int mv = 0;
        if (adc_oneshot_get_calibrated_result(adc_, calibration_, kChannel, &mv) != ESP_OK) return std::nullopt;
        sum += mv;
    }
    const int battery = sum * kDivider / kSamples;
    return battery >= kImplausibleMv ? std::optional(battery) : std::nullopt;
#endif
}

}  // namespace chlorophyll

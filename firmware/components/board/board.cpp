#include "board/board.hpp"

#include "board/pins.hpp"

#include "driver/gpio.h"
#include "esp_check.h"

namespace chlorophyll::board {
namespace {

constexpr char kTag[] = "board";

esp_err_t apply(const Pin& pin) {
    const auto gpio = static_cast<gpio_num_t>(pin.gpio);
    gpio_config_t config = {};
    config.pin_bit_mask = 1ULL << pin.gpio;
    config.mode = GPIO_MODE_DISABLE;

    switch (pin.safe) {
        case Safe::kLeave:
            return ESP_OK;
        case Safe::kFloating:
            break;
        case Safe::kInput:
            config.mode = GPIO_MODE_INPUT;
            break;
        case Safe::kPullDown:
            config.pull_down_en = GPIO_PULLDOWN_ENABLE;
            break;
        case Safe::kLow:
        case Safe::kHigh:
            // The level goes in first, so that the pin never shows the wrong one.
            ESP_RETURN_ON_ERROR(gpio_set_level(gpio, pin.safe == Safe::kHigh), kTag, "level of GPIO%d", pin.gpio);
            config.mode = GPIO_MODE_OUTPUT;
            break;
    }
    return gpio_config(&config);
}

}  // namespace

esp_err_t enter_safe_state() {
    for (const Pin& pin : kPins) {
        ESP_RETURN_ON_ERROR(apply(pin), kTag, "GPIO%d", pin.gpio);
    }
    return ESP_OK;
}

}  // namespace chlorophyll::board

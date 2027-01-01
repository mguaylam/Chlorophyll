#include "board/board.hpp"

#include "board/pins.hpp"

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"

#include <utility>

namespace chlorophyll::board {
namespace {

constexpr char kTag[] = "board";
constexpr auto kModemSupply = static_cast<gpio_num_t>(kModemPowerOn);
constexpr auto kModemSerial = static_cast<gpio_num_t>(kModemTx);

// Any reset other than a wake-up from deep sleep clears it: the modem then starts again from zero.
RTC_DATA_ATTR bool modem_held_on = false;
bool modem_kept_on = false;

esp_err_t apply(const Pin& pin) {
    const auto gpio = static_cast<gpio_num_t>(pin.gpio);
    gpio_config_t config = {};
    config.pin_bit_mask = 1ULL << pin.gpio;
    config.mode = GPIO_MODE_DISABLE;
    bool high = false;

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
            high = pin.safe == Safe::kHigh || (pin.gpio == kModemPowerOn && modem_kept_on);
            ESP_RETURN_ON_ERROR(gpio_set_level(gpio, high), kTag, "level of GPIO%d", pin.gpio);
            config.mode = GPIO_MODE_OUTPUT;
            break;
    }
    return gpio_config(&config);
}

}  // namespace

esp_err_t enter_safe_state() {
    modem_kept_on = std::exchange(modem_held_on, false);
    for (const Pin& pin : kPins) {
        ESP_RETURN_ON_ERROR(apply(pin), kTag, "GPIO%d", pin.gpio);
    }
    ESP_RETURN_ON_ERROR(gpio_hold_dis(kModemSerial), kTag, "modem serial port");
    // Only now that the pin has its level: released earlier, it would cut the modem at each message.
    return gpio_hold_dis(kModemSupply);
}

esp_err_t set_modem_supply(bool on) { return gpio_set_level(kModemSupply, on); }

esp_err_t hold_modem_supply(bool on) {
    ESP_RETURN_ON_ERROR(set_modem_supply(on), kTag, "modem supply");
    // As the serial port left it, high: the modem must not take noise for commands.
    if (on) ESP_RETURN_ON_ERROR(gpio_hold_en(kModemSerial), kTag, "modem serial port");
    ESP_RETURN_ON_ERROR(gpio_hold_en(kModemSupply), kTag, "modem supply hold");
    modem_held_on = on;
    return ESP_OK;
}

bool modem_was_kept_on() { return modem_kept_on; }

}  // namespace chlorophyll::board

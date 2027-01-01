#include "drivers/deep_sleep.hpp"

#include "board/board.hpp"
#include "board/pins.hpp"
#include "core/wake.hpp"

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_timer.h"

#include <ctime>

namespace chlorophyll::deep_sleep {
namespace {

constexpr char kTag[] = "sleep";

constexpr std::uint32_t bit(int gpio) { return 1u << gpio; }
constexpr WakePins kPins{
    .car = bit(board::kAccN) | bit(board::kIgnN),
    .can = bit(board::kCanWakeN),
    .bell = bit(board::kModemRi) | bit(board::kModemWakeN) | bit(board::kModemRx),
};
constexpr std::uint32_t kAll = kPins.car | kPins.can | kPins.bell;

constexpr bool covers_the_pin_table() {
    std::uint32_t table = 0;
    for (const int gpio : board::kWakePins) table |= bit(gpio);
    return table == kAll;
}
static_assert(covers_the_pin_table());

// An awake bus is never quiet for more than about 50 ms in the 2015 captures.
constexpr std::int64_t kBusQuietUs = 100'000;
constexpr std::int64_t kPatienceUs = 500'000;

// The modem could ring during the sleep that just ended.
RTC_DATA_ATTR bool bell_armed = false;

std::uint32_t pins_high() {
    std::uint32_t high = 0;
    for (const int gpio : board::kWakePins) {
        if (gpio_get_level(static_cast<gpio_num_t>(gpio))) high |= bit(gpio);
    }
    return high;
}

}  // namespace

bool rung() {
    if (!bell_armed || !(esp_sleep_get_wakeup_causes() & BIT(ESP_SLEEP_WAKEUP_EXT1))) return false;
    // A pulse of the modem's TXD can be too short for the chip to record its pin. Not counted, it could
    // wake the TCU without limit.
    const std::uint64_t pins = esp_sleep_get_ext1_wakeup_status();
    return pins == 0 || (pins & kPins.bell);
}

std::optional<WallTime> clock() {
    constexpr std::time_t kFirmwareYear = 1'767'225'600;  // 2026-01-01: earlier means never set
    const std::time_t now = std::time(nullptr);
    if (now < kFirmwareYear) return std::nullopt;
    return WallTime(std::chrono::seconds(now));
}

void enter(const SleepPlan& plan) {
    ESP_ERROR_CHECK(board::hold_modem_supply(plan.modem_on));
    gpio_input_enable(static_cast<gpio_num_t>(board::kModemRx));  // the last owner may have left it off

    const std::uint32_t before = pins_high();
    std::uint32_t high = before;
    const std::int64_t start = esp_timer_get_time();
    std::int64_t quiet_since = start;
    for (std::int64_t now = start; now - quiet_since < kBusQuietUs; now = esp_timer_get_time()) {
        high = pins_high();
        if (!(high & kPins.can)) quiet_since = now;
        if (now - start >= kPatienceUs) {
            high &= ~kPins.can;  // busy, even if it is quiet right now
            break;
        }
    }

    const WakeUp wake_up = plan_wake_up(plan, kPins, before, high);
    bell_armed = wake_up.pins & kPins.bell;
    if (wake_up.pins) ESP_ERROR_CHECK(esp_sleep_enable_ext1_wakeup_io(wake_up.pins, ESP_EXT1_WAKEUP_ANY_LOW));
    if (wake_up.after) {
        ESP_ERROR_CHECK(esp_sleep_enable_timer_wakeup(std::chrono::microseconds(*wake_up.after).count()));
    }
    ESP_LOGI(kTag, "modem %s, pins %08lx, %lld s", plan.modem_on ? "on" : "off",
             static_cast<unsigned long>(wake_up.pins), wake_up.after ? static_cast<long long>(wake_up.after->count()) : -1LL);
    esp_deep_sleep_start();
}

}  // namespace chlorophyll::deep_sleep

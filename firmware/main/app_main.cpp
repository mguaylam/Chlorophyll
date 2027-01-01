// Entry point: starts the drivers, then gives the Tcu what they see, every 10 ms.
// Still missing: the network. Until then, no command can arrive.

#include "board/board.hpp"
#include "core/sealed.hpp"
#include "core/tcu.hpp"
#include "drivers/can_bus.hpp"
#include "drivers/car_inputs.hpp"
#include "drivers/deep_sleep.hpp"
#include "drivers/storage.hpp"

#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <new>

namespace chlorophyll {
namespace {

constexpr char kTag[] = "main";
constexpr TickType_t kPeriod = pdMS_TO_TICKS(10);
static_assert(kPeriod > 0);

// Bytes, so that no constructor clears them at start.
RTC_NOINIT_ATTR alignas(Sealed<Memory>) std::byte kept[sizeof(Sealed<Memory>)];

Uptime uptime() { return std::chrono::floor<Uptime>(std::chrono::microseconds(esp_timer_get_time())); }

class App final : public Outside {
public:
    esp_err_t start() { return can_.start(); }

    void allow_transmit(bool allowed) override { can_.allow_transmit(allowed); }
    void transmit(const TxFrame& frame) override { can_.transmit(frame); }
    bool save_queue(std::string_view json) override { return storage::save_queue(json); }
    std::optional<int> publish(Topic, const std::string&) override { return std::nullopt; }

    CanBus& can() { return can_; }

private:
    CanBus can_;
};

void log_memory() {
    ESP_LOGI(kTag, "free memory: %u bytes internal, %u of %u bytes PSRAM",
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
             static_cast<unsigned>(esp_psram_get_size()));
}

[[noreturn]] void run() {
    auto& memory = *std::launder(reinterpret_cast<Sealed<Memory>*>(kept));
    if (!memory.open()) ESP_LOGW(kTag, "memory empty: 12 V connected, or crash");

    static App app;
    static CarInputs inputs(false);
    ESP_ERROR_CHECK(app.start());
    // Without it, the voltage counts as unreadable: the TCU works, and refuses commands.
    if (const esp_err_t error = inputs.start(); error != ESP_OK) {
        ESP_LOGE(kTag, "12 V measurement: %s", esp_err_to_name(error));
    }

    static Tcu tcu(app, memory.value(), storage::load_queue());
    if (deep_sleep::rung()) tcu.on_bell(deep_sleep::clock());

    ESP_ERROR_CHECK(esp_task_wdt_add(nullptr));
    log_memory();

    TickType_t woke_at = xTaskGetTickCount();
    while (true) {
        vTaskDelayUntil(&woke_at, kPeriod);
        const Uptime now = uptime();
        app.can().poll();
        while (const auto frame = app.can().receive()) tcu.on_frame(*frame, now);
        inputs.poll(now);

        const Tcu::Inputs seen{
            .now = now,
            .time = deep_sleep::clock(),
            .battery_mv = inputs.battery_mv(),
            .ignition = inputs.ignition(),
            .connected = false,
            .accessory = inputs.accessory(),
        };
        tcu.poll(seen);
        if (tcu.may_sleep(seen)) {
            const SleepPlan plan = tcu.plan_sleep(seen, false);
            memory.seal();
            app.can().stop();
            deep_sleep::enter(plan);
        }
        memory.seal();
        ESP_ERROR_CHECK(esp_task_wdt_reset());
    }
}

}  // namespace
}  // namespace chlorophyll

extern "C" void app_main() {
    ESP_ERROR_CHECK(chlorophyll::board::enter_safe_state());
    ESP_LOGI("main", "board safe %lld us after start, reset reason %d", esp_timer_get_time(),
             static_cast<int>(esp_reset_reason()));
    ESP_ERROR_CHECK(chlorophyll::storage::start());
    chlorophyll::run();
}

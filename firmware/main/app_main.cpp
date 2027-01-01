// Entry point: starts the drivers, then gives the Tcu what they see, every 10 ms.
// Still missing: the modem, the configuration page and updates.

#include "board/board.hpp"
#include "core/departure.hpp"
#include "core/kept.hpp"
#include "core/settings.hpp"
#include "core/tcu.hpp"
#include "drivers/can_bus.hpp"
#include "drivers/car_inputs.hpp"
#include "drivers/deep_sleep.hpp"
#include "drivers/mqtt.hpp"
#include "drivers/network.hpp"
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
template <typename T>
struct Raw {
    alignas(Kept<T>) std::byte bytes[sizeof(Kept<T>)];

    Kept<T>& get() { return *std::launder(reinterpret_cast<Kept<T>*>(bytes)); }
};
RTC_NOINIT_ATTR Raw<Memory> kept_memory;
RTC_NOINIT_ATTR Raw<int> kept_crashes;  // in a row

constexpr Uptime kStable = 1min;  // after that, the next crash is the first one again

Uptime uptime() { return std::chrono::floor<Uptime>(std::chrono::microseconds(esp_timer_get_time())); }

class App final : public Outside {
public:
    void allow_transmit(bool allowed) override { can_.allow_transmit(allowed); }
    void transmit(const TxFrame& frame) override { can_.transmit(frame); }
    bool save_queue(std::string_view json) override { return storage::save_queue(json); }
    std::optional<int> publish(Topic topic, const std::string& message) override {
        return mqtt_.publish(topic, message);
    }

    CanBus& can() { return can_; }
    Mqtt& mqtt() { return mqtt_; }

private:
    CanBus can_;
    Mqtt mqtt_;
};

void log_memory() {
    ESP_LOGI(kTag, "free memory: %u bytes internal, %u of %u bytes PSRAM",
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
             static_cast<unsigned>(esp_psram_get_size()));
}

void report(const char* what, esp_err_t error) {
    if (error != ESP_OK) ESP_LOGE(kTag, "%s: %s", what, esp_err_to_name(error));
}

bool crashed() {
    switch (esp_reset_reason()) {
        case ESP_RST_PANIC:
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT:
        case ESP_RST_BROWNOUT:
        case ESP_RST_PWR_GLITCH:
        case ESP_RST_CPU_LOCKUP:
            return true;
        default:
            return false;
    }
}

// Empty settings: not configured.
Settings load_settings() {
    const std::string json = storage::load_settings();
    auto settings = parse_settings(json);
    if (!settings && !json.empty()) ESP_LOGE(kTag, "settings: wrong %s", settings.error().data());
    return settings.value_or(Settings{});
}

[[noreturn]] void run() {
    const int crashes = crashed() ? kept_crashes.get().load().value_or(0) + 1 : 0;
    if (const auto rest = rest_after_crashes(crashes)) {
        ESP_LOGE(kTag, "%d crashes in a row", crashes);
        kept_crashes.get().store(0);
        deep_sleep::enter(*rest);
    }
    kept_crashes.get().store(crashes);

    const auto kept = kept_memory.get().load();
    if (!kept) ESP_LOGW(kTag, "memory empty: the 12 V was disconnected");
    static Memory memory = kept.value_or(Memory{});

    static App app;
    // None of them is worth a restart: it would not help, and would empty the battery.
    report("flash", storage::start());
    static const Settings settings = load_settings();
    static CarInputs inputs(settings.contacts_swapped);
    report("CAN", app.can().start());
    report("12 V measurement", inputs.start());  // unreadable: commands are refused

    static Tcu tcu(app, memory, storage::load_queue());
    if (deep_sleep::rung()) tcu.on_bell(deep_sleep::clock());

    // Without settings, there is nobody to talk to. They will come from the configuration page, still to be written.
    const bool configured = !settings.car_id.empty();
    if (configured) {
        report("network", network::start(settings));
    } else {
        ESP_LOGW(kTag, "not configured");
    }
    bool mqtt_started = false;
    bool connected = false;
    Departure departure;
    std::optional<int> goodbye;  // number of the message
    SleepPlan plan{};

    ESP_ERROR_CHECK(esp_task_wdt_add(nullptr));
    log_memory();

    TickType_t woke_at = xTaskGetTickCount();
    while (true) {
        vTaskDelayUntil(&woke_at, kPeriod);
        const Uptime now = uptime();
        while (const auto frame = app.can().receive()) tcu.on_frame(*frame, now);
        inputs.poll(now);

        if (configured) network::poll(now);
        if (!mqtt_started && network::up()) {
            mqtt_started = true;
            report("MQTT", app.mqtt().start(settings));
        }
        while (const auto event = app.mqtt().next_event()) {
            using Kind = Mqtt::Event::Kind;
            if (event->kind == Kind::kConnected) connected = true;
            if (event->kind == Kind::kCommand) {
                app.mqtt().answer(event->number, tcu.on_command(*event->text, deep_sleep::clock()));
            }
            if (event->kind == Kind::kPublished) {
                if (goodbye == event->number) departure.told();
                tcu.on_published(event->number);
            }
            if (event->kind == Kind::kDisconnected) {
                connected = false;
                break;  // the Tcu must see it before the next connection
            }
        }

        const Tcu::Inputs seen{
            .now = now,
            .time = deep_sleep::clock(),
            .battery_mv = inputs.battery_mv(),
            .ignition = inputs.ignition(),
            .connected = connected || departure.disconnecting(),
            .configured = configured,
            .accessory = inputs.accessory(),
        };
        tcu.poll(seen);
        app.can().poll(now);  // after it: a frame leaves at once, and is gone before the next decision

        switch (departure.poll(now, tcu.may_sleep(seen) && !inputs.changing(), connected)) {
            case Departure::Step::kNone: break;
            case Departure::Step::kTell: {
                // TODO with the modem: whether the doorbell is ready.
                plan = tcu.plan_sleep(seen, false);
                std::optional<WallTime> next;
                if (seen.time && plan.duration) next = *seen.time + *plan.duration;
                goodbye = app.mqtt().publish_link(sleeping_message(next));
                break;
            }
            case Departure::Step::kTakeBack: app.mqtt().publish_link(online_message()); break;
            case Departure::Step::kDisconnect: app.mqtt().disconnect(); break;
            case Departure::Step::kSleep:
                if (!departure.disconnecting()) plan = tcu.plan_sleep(seen, false);
                kept_memory.get().store(memory);
                kept_crashes.get().store(0);
                app.can().stop();
                network::stop();
                deep_sleep::enter(plan);
        }
        kept_memory.get().store(memory);
        if (now >= kStable) kept_crashes.get().store(0);
        ESP_ERROR_CHECK(esp_task_wdt_reset());
    }
}

}  // namespace
}  // namespace chlorophyll

extern "C" void app_main() {
    ESP_ERROR_CHECK(chlorophyll::board::enter_safe_state());
    ESP_LOGI("main", "board safe %lld us after start, reset reason %d", esp_timer_get_time(),
             static_cast<int>(esp_reset_reason()));
    chlorophyll::run();
}

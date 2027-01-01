// Entry point: starts the drivers, then gives the Tcu what they see, every 10 ms.

#include "board/board.hpp"
#include "core/departure.hpp"
#include "core/kept.hpp"
#include "core/link.hpp"
#include "core/settings.hpp"
#include "core/tcu.hpp"
#include "drivers/can_bus.hpp"
#include "drivers/car_inputs.hpp"
#include "drivers/clock_sync.hpp"
#include "drivers/configuration_page.hpp"
#include "drivers/deep_sleep.hpp"
#include "drivers/firmware_update.hpp"
#include "drivers/modem.hpp"
#include "drivers/mqtt.hpp"
#include "drivers/navigation.hpp"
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
#include "sdkconfig.h"

#include <algorithm>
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

constexpr Uptime kGoodbye = 1s;  // for the last answer of the page to reach the phone
constexpr Uptime kModemGoodbye = 10s;  // before a restart, which cuts its supply
constexpr std::chrono::seconds kBackSoon = 5s;
constexpr Uptime kStable = 1min;  // after that, the next crash is the first one again

#if CONFIG_CHLOROPHYLL_EMULATOR
constexpr bool kUnitAlwaysOn = true;  // the contacts are off there, and the TCU would fall asleep during a call
#else
constexpr bool kUnitAlwaysOn = false;
#endif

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

// What carries the connections from now on. Those that are open stay where they are, until they are lost.
void use(Link link, const Modem& modem) {
    ESP_LOGI(kTag, "through %s", link == Link::kCellular ? "cellular" : "Wi-Fi");
    report("way out", esp_netif_set_default_netif(link == Link::kCellular ? modem.interface() : network::interface()));
}

// Opens and closes the access point with its page.
void offer(ConfigurationPage& page, bool open, const std::string& password) {
    static bool offered = false;  // tried once each time: a failure would come back every 10 ms
    if (open && !offered) {
        offered = true;
        report("access point", network::open_access_point(password));
        report("page", page.start());
    }
    if (!open && offered && !page.busy()) {
        offered = false;
        page.stop();
        network::close_access_point();
    }
}

[[noreturn]] void run() {
    // Another firmware may see the kept memory in another way.
    const std::uint32_t build = firmware_update::build_number();
    const int crashes = crashed() ? kept_crashes.get().load(build).value_or(0) + 1 : 0;
    if (const auto rest = rest_after_crashes(crashes)) {
        ESP_LOGE(kTag, "%d crashes in a row", crashes);
        kept_crashes.get().store(0, build);
        deep_sleep::enter(*rest);
    }
    kept_crashes.get().store(crashes, build);

    const auto kept = kept_memory.get().load(build);
    if (!kept) ESP_LOGW(kTag, "memory empty: the 12 V was disconnected, or the firmware is new");
    static Memory memory = kept.value_or(Memory{});
    bool on_trial = firmware_update::on_trial();
    if (on_trial) memory.configuring = true;  // the owner comes back to see the result

    static App app;
    // None of them is worth a restart: it would not help, and would empty the battery.
    report("flash", storage::start());
    static const Settings settings = load_settings();
    static CarInputs inputs(settings.contacts_swapped);
    report("CAN", app.can().start());
    report("12 V measurement", inputs.start());  // unreadable: commands are refused

    static Tcu tcu(app, memory, storage::load_queue());
    if (deep_sleep::rung()) tcu.on_bell(deep_sleep::clock());

    report("network", network::start());
    const bool configured = !settings.car_id.empty();
    if (!configured) ESP_LOGW(kTag, "not configured");
    static Modem modem;
    if (settings.cellular) report("modem", modem.start(settings, uptime()));
    LinkSelector links(uptime());
    Link link = Link::kNone;
    bool joined = false;  // the Wi-Fi
    static Navigation navigation;
    if (settings.navigation) report("navigation unit", navigation.start(settings, storage::load_navi_id()));
    static ConfigurationPage page(settings);
    bool reached = false;  // by the owner, since the start
    std::optional<Uptime> restart_at;
    bool been_online = false;
    bool connected = false;
    Departure departure;
    std::optional<int> goodbye;         // number of the message
    std::optional<WallTime> announced;  // the next check-in
    bool wants_doorbell = false;

    ESP_ERROR_CHECK(esp_task_wdt_add(nullptr));
    log_memory();

    TickType_t woke_at = xTaskGetTickCount();
    while (true) {
        vTaskDelayUntil(&woke_at, kPeriod);
        const Uptime now = uptime();
        while (const auto frame = app.can().receive()) tcu.on_frame(*frame, now);
        inputs.poll(now);

        const bool restarting = restart_at && now >= *restart_at && !tcu.running();
        modem.aim(restarting || (departure.parking() && !wants_doorbell) ? Modem::Goal::kOff
                  : departure.parking()                                 ? Modem::Goal::kDoorbell
                                                                        : Modem::Goal::kOnline);
        modem.poll(now);
        // The Wi-Fi replaces a modem that does not work, and brings the updates.
        if (!joined && configured && (!settings.cellular || links.wifi_wanted() || tcu.configuration_open(now))) {
            joined = true;
            report("join", network::join(settings));
        }
        network::poll(now, connected || page.updating());  // never leaves the network during a download
        const Link chosen = links.poll(now, modem.up(), network::up(), connected);
        if (settings.cellular && chosen != link && chosen != Link::kNone) use(chosen, modem);
        link = chosen;
        const bool online = modem.up() || network::up();
        if (!been_online && online) {
            been_online = true;
            report("clock", start_clock_sync(settings));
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
            .answer_car = settings.answer_car,
            .serves_unit = settings.navigation && (inputs.accessory() || kUnitAlwaysOn),
            .updating = page.updating() || page.restart_asked(),
        };
        tcu.poll(seen);
        app.can().poll(now);  // after it: a frame leaves at once, and is gone before the next decision

        memory.unit_data.add(navigation.take_bytes(), seen.time);
        navigation.show(online, memory.unit_data.left(settings.megabytes_per_day, seen.time));
        if (const auto id = navigation.take_navi_id()) storage::save_navi_id(*id);

        page.show({
            .version = firmware_update::version(),
            .on_trial = on_trial,
            .configured = configured,
            .network = online,
            .connected = connected,
            .ignition = seen.ignition,
            .battery_mv = seen.battery_mv,
            .update_refusal = update_refusal({seen.ignition, tcu.busy(seen.time), seen.battery_mv}),
        });
        if (page.take_used()) tcu.on_configuration_used(now);
        offer(page, tcu.configuration_open(now), settings.access_password);

        reached = page.take_reached() || connected || reached;
        if (on_trial) {
            const Trial trial = judge_new_firmware(now, reached, tcu.configuration_open(now));
            if (trial == Trial::kKeep) {
                firmware_update::keep();
                on_trial = false;
            }
            if (trial == Trial::kGoBack && !tcu.running()) {
                app.can().stop();
                firmware_update::go_back();
            }
        }
        if (page.restart_asked() && !restart_at) restart_at = now + kGoodbye;
        if (restarting && (modem.settled() || now >= *restart_at + kModemGoodbye)) {
            // Without a goodbye to the broker: it announces the TCU as lost, which is true until it comes back.
            memory.configuring = true;
            kept_memory.get().store(memory, build);
            app.can().stop();
            network::stop();
            esp_restart();
        }

        switch (departure.poll(now, tcu.may_sleep(seen) && !inputs.changing(), connected, modem.settled())) {
            case Departure::Step::kNone: break;
            case Departure::Step::kTell: {
                const SleepPlan plan = tcu.plan_sleep(seen, modem.up() && !settings.doorbell_user.empty());
                announced.reset();
                if (seen.time && plan.duration) announced = *seen.time + *plan.duration;
                goodbye = app.mqtt().publish_link(sleeping_message(announced));
                break;
            }
            case Departure::Step::kTakeBack: app.mqtt().publish_link(online_message()); break;
            case Departure::Step::kDisconnect: app.mqtt().disconnect(); break;
            case Departure::Step::kPark:
                app.mqtt().hold();
                wants_doorbell = modem.up() && !settings.doorbell_user.empty() && tcu.plan_sleep(seen, true).modem_on;
                break;
            case Departure::Step::kStay:
                app.mqtt().resume();
                announced.reset();
                break;
            case Departure::Step::kSleep: {
                if (modem.rung()) tcu.on_bell(seen.time);
                SleepPlan plan = tcu.plan_sleep(seen, modem.armed());
                if (modem.rung() && plan.bell_on) {
                    plan.duration = kBackSoon;  // a command came in just now
                } else if (announced && seen.time && plan.duration) {
                    plan.duration = std::min(*plan.duration, std::max(*announced - *seen.time, kBackSoon));
                }
                tcu.on_sleep(seen);
                kept_memory.get().store(memory, build);
                kept_crashes.get().store(0, build);
                app.can().stop();
                network::stop();
                deep_sleep::enter(plan);
            }
        }
        kept_memory.get().store(memory, build);
        if (now >= kStable) kept_crashes.get().store(0, build);
        ESP_ERROR_CHECK(esp_task_wdt_reset());
    }
}

}  // namespace
}  // namespace chlorophyll

extern "C" void app_main() {
    ESP_ERROR_CHECK(chlorophyll::board::enter_safe_state());
    ESP_LOGI("main", "board safe %lld us after start, reset reason %d", esp_timer_get_time(),
             static_cast<int>(esp_reset_reason()));
#if CONFIG_CHLOROPHYLL_ONLY_POWER_MODEM
    ESP_ERROR_CHECK(chlorophyll::board::set_modem_supply(true));
    ESP_LOGW("main", "modem on, nothing else runs: measure its TXD at R34");
    vTaskDelete(nullptr);
#endif
    chlorophyll::run();
}

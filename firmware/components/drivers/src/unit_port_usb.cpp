#include "sdkconfig.h"
#if !CONFIG_CHLOROPHYLL_EMULATOR

#include "drivers/unit_port.hpp"

#include "board/pins.hpp"

#include "esp_check.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "tinyusb.h"
#include "tinyusb_cdc_acm.h"
#include "tinyusb_default_config.h"

#include <array>
#include <atomic>

namespace chlorophyll::unit_port {
namespace {

constexpr char kTag[] = "usb";
constexpr TickType_t kWait = pdMS_TO_TICKS(100);
constexpr std::int64_t kStuck = 500'000;  // us

SemaphoreHandle_t something = nullptr;
std::array<std::atomic<bool>, kPorts> open{};
std::array<std::atomic<bool>, kPorts> dropped{};

void on_bytes(int, cdcacm_event_t*) { xSemaphoreGive(something); }

void on_line(int port, cdcacm_event_t* event) {
    const bool now = event->line_state_changed_data.dtr;
    if (open[port].exchange(now) && !now) dropped[port] = true;
}

void on_usb(tinyusb_event_t* event, void*) {
    if (event->id != TINYUSB_EVENT_DETACHED) return;
    for (int port = 0; port < kPorts; ++port) {
        if (open[port].exchange(false)) dropped[port] = true;
    }
}

}  // namespace

// Identity and strings: sdkconfig.defaults. The factory TCU also has a mass storage function, left out here.
esp_err_t start() {
    something = xSemaphoreCreateBinary();
    ESP_RETURN_ON_FALSE(something, ESP_ERR_NO_MEM, kTag, "semaphore");
    tinyusb_config_t config = TINYUSB_DEFAULT_CONFIG(on_usb);
    config.phy.self_powered = true;
    config.phy.vbus_monitor_io = board::kVbusSense;
    ESP_RETURN_ON_ERROR(tinyusb_driver_install(&config), kTag, "driver");
    for (int port = 0; port < kPorts; ++port) {
        tinyusb_config_cdcacm_t serial = {};
        serial.cdc_port = static_cast<tinyusb_cdcacm_itf_t>(port);
        serial.callback_rx = on_bytes;
        serial.callback_line_state_changed = on_line;
        ESP_RETURN_ON_ERROR(tinyusb_cdcacm_init(&serial), kTag, "port %d", port);
    }
    return ESP_OK;
}

Received read(std::span<std::uint8_t> buffer) {
    static int next = 0;  // each port in turn
    for (int tries = 0; tries < 2; ++tries) {
        for (int i = 0; i < kPorts; ++i) {
            const int port = next;
            next = (next + 1) % kPorts;
            std::size_t size = 0;
            if (tinyusb_cdcacm_read(static_cast<tinyusb_cdcacm_itf_t>(port), buffer.data(), buffer.size(), &size) == ESP_OK &&
                size > 0) {
                return {port, size};
            }
        }
        if (tries == 0 && xSemaphoreTake(something, kWait) != pdTRUE) break;
    }
    return {};
}

bool write(int port, std::string_view bytes) {
    const auto itf = static_cast<tinyusb_cdcacm_itf_t>(port);
    std::int64_t progress = esp_timer_get_time();
    while (!bytes.empty()) {
        const std::size_t taken =
            tinyusb_cdcacm_write_queue(itf, reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size());
        bytes.remove_prefix(taken);
        tinyusb_cdcacm_write_flush(itf, 0);
        if (taken > 0) {
            progress = esp_timer_get_time();
        } else if (esp_timer_get_time() - progress > kStuck) {
            return false;
        } else {
            vTaskDelay(1);
        }
    }
    return true;
}

bool take_dropped(int port) { return dropped[port].exchange(false); }

}  // namespace chlorophyll::unit_port

#endif

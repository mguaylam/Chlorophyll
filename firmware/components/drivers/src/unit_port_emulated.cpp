#include "sdkconfig.h"
#if CONFIG_CHLOROPHYLL_EMULATOR

#include "drivers/unit_port.hpp"

#include "driver/uart.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"

#include <algorithm>

namespace chlorophyll::unit_port {
namespace {

constexpr char kTag[] = "usb";
constexpr uart_port_t kUart = UART_NUM_1;

}  // namespace

esp_err_t start() {
    uart_config_t config = {};
    config.baud_rate = 921600;
    config.data_bits = UART_DATA_8_BITS;
    config.stop_bits = UART_STOP_BITS_1;
    config.source_clk = UART_SCLK_DEFAULT;
    ESP_RETURN_ON_ERROR(uart_driver_install(kUart, 8192, 0, 0, nullptr, 0), kTag, "driver");
    return uart_param_config(kUart, &config);
}

Received read(std::span<std::uint8_t> buffer) {
    std::size_t ready = 0;
    uart_get_buffered_data_len(kUart, &ready);
    const std::size_t wanted = ready == 0 ? 1 : std::min(ready, buffer.size());
    const int size = uart_read_bytes(kUart, buffer.data(), wanted, pdMS_TO_TICKS(100));
    return {0, size > 0 ? static_cast<std::size_t>(size) : 0};
}

bool write(int port, std::string_view bytes) {
    return port == 0 && uart_write_bytes(kUart, bytes.data(), bytes.size()) == static_cast<int>(bytes.size());
}

bool take_dropped(int) { return false; }

}  // namespace chlorophyll::unit_port

#endif

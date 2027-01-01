#include "drivers/modem_port.hpp"

#include "board/pins.hpp"

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_check.h"
#include "sdkconfig.h"

namespace chlorophyll::modem_port {
namespace {

constexpr char kTag[] = "modem";
constexpr int kReceived = 4096;
constexpr int kToSend = 16 * 1024;  // two TCP windows, or a certificate

// In the emulator, also the navigation unit, which has no USB there: its third port stays silent. One of them at a time.
constexpr uart_port_t kUart = UART_NUM_1;

}  // namespace

esp_err_t open() {
    uart_config_t config = {};
    config.baud_rate = 115200;  // its usual speed. Faster, its messages could not wake the ESP32 up: board/pins.hpp
    config.data_bits = UART_DATA_8_BITS;
    config.stop_bits = UART_STOP_BITS_1;
    config.source_clk = UART_SCLK_DEFAULT;
    ESP_RETURN_ON_ERROR(uart_driver_install(kUart, kReceived, kToSend, 0, nullptr, 0), kTag, "driver");
    ESP_RETURN_ON_ERROR(uart_param_config(kUart, &config), kTag, "port");
#if CONFIG_CHLOROPHYLL_EMULATOR
    return ESP_OK;
#else
    ESP_RETURN_ON_ERROR(uart_set_pin(kUart, board::kModemTx, board::kModemRx, board::kModemRts, board::kModemCts), kTag, "pins");
    flow_control(false);
    return ESP_OK;
#endif
}

void flow_control([[maybe_unused]] bool on) {
#if !CONFIG_CHLOROPHYLL_EMULATOR
    constexpr std::uint8_t kAlmostFull = 100;  // of 128 bytes
    uart_set_hw_flow_ctrl(kUart, on ? UART_HW_FLOWCTRL_CTS_RTS : UART_HW_FLOWCTRL_DISABLE, kAlmostFull);
    if (!on) uart_set_rts(kUart, 1);  // low: it may speak
#endif
}

void close() {
    uart_driver_delete(kUart);
    for (const int gpio : {board::kModemTx, board::kModemRx, board::kModemRts, board::kModemCts}) {
        gpio_config_t config = {};
        config.pin_bit_mask = 1ULL << gpio;
        config.mode = GPIO_MODE_DISABLE;
        gpio_config(&config);
    }
}

std::size_t read(std::span<char> buffer) {
    const int size = uart_read_bytes(kUart, buffer.data(), buffer.size(), 0);
    return size > 0 ? static_cast<std::size_t>(size) : 0;
}

bool write(const void* bytes, std::size_t size) {
    std::size_t free = 0;
    if (uart_get_tx_buffer_free_size(kUart, &free) != ESP_OK || free < size) return false;
    return uart_write_bytes(kUart, bytes, size) == static_cast<int>(size);
}

void reset(bool active) { gpio_set_level(static_cast<gpio_num_t>(board::kModemReset), active); }

}  // namespace chlorophyll::modem_port

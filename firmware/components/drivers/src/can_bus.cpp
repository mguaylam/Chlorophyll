#include "drivers/can_bus.hpp"

#include "board/pins.hpp"

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_twai.h"
#include "esp_twai_onchip.h"

#include <algorithm>

namespace chlorophyll {
namespace {

constexpr char kTag[] = "can";
constexpr auto kTx = static_cast<gpio_num_t>(board::kCanTxd);
constexpr auto kRx = static_cast<gpio_num_t>(board::kCanRxd);
constexpr auto kStandby = static_cast<gpio_num_t>(board::kCanRs);

constexpr std::uint32_t kBitrate = 500'000;
constexpr std::size_t kReceiveQueue = 128;  // about 30 ms of a full bus

}  // namespace

esp_err_t CanBus::start() {
    received_ = xQueueCreate(kReceiveQueue, sizeof(CanFrame));
    ESP_RETURN_ON_FALSE(received_, ESP_ERR_NO_MEM, kTag, "receive queue");
    if (const esp_err_t error = open(true); error != ESP_OK) {
        close();
        return error;
    }
    // In standby, the TCAN3414 only shows that there is traffic: frames need it awake.
    return gpio_set_level(kStandby, 0);
}

void CanBus::stop() {
    gpio_set_level(kStandby, 1);
    close();
}

esp_err_t CanBus::open(bool listen_only) {
    twai_onchip_node_config_t config = {};
    config.io_cfg = {kTx, kRx, GPIO_NUM_NC, GPIO_NUM_NC};
    config.bit_timing.bitrate = kBitrate;
    config.tx_queue_depth = 1;
    // On this chip, any other value means a single attempt (twai_hal_v1.c, ESP-IDF 6.1.1). The first
    // frame has to be repeated until a module of the car is awake enough to acknowledge it.
    config.fail_retry_cnt = -1;
    config.flags.enable_listen_only = listen_only;
    ESP_RETURN_ON_ERROR(twai_new_node_onchip(&config, &node_), kTag, "new node");

    const twai_event_callbacks_t callbacks = {
        .on_tx_done = on_sent, .on_rx_done = on_receive, .on_state_change = nullptr, .on_error = nullptr};
    ESP_RETURN_ON_ERROR(twai_node_register_event_callbacks(node_, &callbacks, this), kTag, "callbacks");
    ESP_RETURN_ON_ERROR(twai_node_enable(node_), kTag, "enable");
    transmitting_ = !listen_only;
    return ESP_OK;
}

void CanBus::close() {
    if (!node_) return;
    // Deleted, not only disabled: a node that is enabled again sends the frame it was working on.
    twai_node_disable(node_);  // fails after a bus-off, where it is not needed
    ESP_ERROR_CHECK(twai_node_delete(node_));
    node_ = nullptr;
    transmitting_ = false;
    sent_ = false;
}

// If it fails, the TCU is deaf: it finds the car asleep, goes to sleep, and tries again at its next start.
void CanBus::reopen(bool listen_only) {
    close();
    if (const esp_err_t error = open(listen_only); error != ESP_OK) {
        ESP_LOGE(kTag, "restart: %s", esp_err_to_name(error));
        close();
    }
}

void CanBus::allow_transmit(bool allowed) {
    // A frame cut in the middle would be an error on the car's bus. The longest one takes 0.3 ms.
    for (int i = 0; line_.busy() && !sent_ && i < 10; ++i) esp_rom_delay_us(100);
    line_.clear();
    if (node_ && allowed != transmitting_) reopen(!allowed);
}

std::optional<CanFrame> CanBus::receive() {
    CanFrame frame;
    if (!received_ || xQueueReceive(received_, &frame, 0) != pdTRUE) return std::nullopt;
    return frame;
}

void CanBus::poll(Uptime now) {
    if (!node_) return;
    if (sent_.exchange(false)) line_.finished();

    twai_node_status_t status = {};
    twai_node_get_info(node_, &status, nullptr);
    if (status.state == TWAI_ERROR_BUS_OFF || line_.stuck(now)) {
        ESP_LOGW(kTag, "frame given up, state %d", static_cast<int>(status.state));
        reopen(!transmitting_);
        line_.finished();
        if (!node_) return;
    }
    if (!transmitting_) return;

    const auto next = line_.next(now);
    if (!next) return;
    const CanFrame& frame = next->frame();
    data_ = frame.data;
    frame_ = {};
    frame_.header.id = frame.id;
    frame_.header.dlc = frame.size;
    frame_.buffer = data_.data();
    frame_.buffer_len = frame.size;
    if (twai_node_transmit(node_, &frame_, 0) != ESP_OK) line_.finished();
}

bool CanBus::on_receive(twai_node_handle_t node, const twai_rx_done_event_data_t*, void* self) {
    CanFrame frame{};
    twai_frame_t received = {};
    received.buffer = frame.data.data();
    received.buffer_len = frame.data.size();
    if (twai_node_receive_from_isr(node, &received) != ESP_OK) return false;
    if (received.header.ide || received.header.rtr) return false;
    frame.id = static_cast<std::uint16_t>(received.header.id);
    frame.size = static_cast<std::uint8_t>(std::min<int>(received.header.dlc, 8));

    BaseType_t woken = pdFALSE;
    xQueueSendFromISR(static_cast<CanBus*>(self)->received_, &frame, &woken);
    return woken == pdTRUE;
}

bool CanBus::on_sent(twai_node_handle_t, const twai_tx_done_event_data_t*, void* self) {
    static_cast<CanBus*>(self)->sent_ = true;
    return false;
}

}  // namespace chlorophyll

#include "drivers/can_bus.hpp"

#include "board/pins.hpp"

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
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
constexpr std::size_t kReceiveQueue = 128;             // 60 ms of a full bus
constexpr std::int64_t kGiveUpAfterUs = 200'000;       // nobody acknowledges on a sleeping bus

}  // namespace

esp_err_t CanBus::start() {
    received_ = xQueueCreate(kReceiveQueue, sizeof(CanFrame));
    ESP_RETURN_ON_FALSE(received_, ESP_ERR_NO_MEM, kTag, "receive queue");
    ESP_RETURN_ON_ERROR(open(true), kTag, "start");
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
    config.tx_queue_depth = kWaiting;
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
    waiting_ = 0;
}

void CanBus::allow_transmit(bool allowed) {
    if (!node_ || allowed == transmitting_) return;
    close();
    ESP_ERROR_CHECK(open(!allowed));
}

void CanBus::transmit(const TxFrame& tx) {
    if (!transmitting_ || waiting_ > static_cast<int>(kWaiting)) return;
    Slot& slot = slots_[next_slot_];
    next_slot_ = (next_slot_ + 1) % slots_.size();

    const CanFrame& frame = tx.frame();
    slot.data = frame.data;
    slot.frame = {};
    slot.frame.header.id = frame.id;
    slot.frame.header.dlc = frame.size;
    slot.frame.buffer = slot.data.data();
    slot.frame.buffer_len = frame.size;

    if (waiting_++ == 0) progress_at_ = esp_timer_get_time();
    if (twai_node_transmit(node_, &slot.frame, 0) != ESP_OK) --waiting_;
}

std::optional<CanFrame> CanBus::receive() {
    CanFrame frame;
    if (xQueueReceive(received_, &frame, 0) != pdTRUE) return std::nullopt;
    return frame;
}

void CanBus::poll() {
    if (!node_) return;
    twai_node_status_t status;
    if (twai_node_get_info(node_, &status, nullptr) != ESP_OK) return;
    const bool stuck = waiting_ > 0 && esp_timer_get_time() - progress_at_ >= kGiveUpAfterUs;
    if (status.state != TWAI_ERROR_BUS_OFF && !stuck) return;

    ESP_LOGW(kTag, "%s: %d frames dropped", stuck ? "no acknowledgement" : "bus-off", waiting_.load());
    const bool was_transmitting = transmitting_;
    close();
    ESP_ERROR_CHECK(open(!was_transmitting));
}

bool IRAM_ATTR CanBus::on_receive(twai_node_handle_t node, const twai_rx_done_event_data_t*, void* self) {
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

bool IRAM_ATTR CanBus::on_sent(twai_node_handle_t, const twai_tx_done_event_data_t*, void* self) {
    auto& bus = *static_cast<CanBus*>(self);
    --bus.waiting_;
    bus.progress_at_ = esp_timer_get_time();
    return false;
}

}  // namespace chlorophyll

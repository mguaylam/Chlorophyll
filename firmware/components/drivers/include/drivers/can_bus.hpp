#pragma once

#include "core/leaf_command.hpp"

#include "esp_err.h"
#include "esp_twai_types.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#include <array>
#include <atomic>
#include <optional>

namespace chlorophyll {

// EV-CAN. Listens from start(), and then sends nothing at all, not even the acknowledgement of a frame,
// until allow_transmit(true).
class CanBus {
public:
    esp_err_t start();
    void stop();  // before deep sleep: the transceiver goes to standby

    // False forgets the frames that wait.
    void allow_transmit(bool allowed);
    void transmit(const TxFrame& frame);

    std::optional<CanFrame> receive();

    // To be called every 10 ms: gives up frames that nobody acknowledges, and comes back from bus-off.
    void poll();

private:
    struct Slot {
        twai_frame_t frame;
        std::array<std::uint8_t, 8> data;
    };
    static constexpr std::size_t kWaiting = 4;

    esp_err_t open(bool listen_only);
    void close();
    static bool on_receive(twai_node_handle_t node, const twai_rx_done_event_data_t*, void* self);
    static bool on_sent(twai_node_handle_t, const twai_tx_done_event_data_t*, void* self);

    twai_node_handle_t node_ = nullptr;
    QueueHandle_t received_ = nullptr;
    bool transmitting_ = false;

    std::array<Slot, kWaiting + 2> slots_{};  // the driver reads them until they are sent
    std::size_t next_slot_ = 0;
    std::atomic<int> waiting_ = 0;
    std::atomic<std::int64_t> progress_at_ = 0;  // microseconds
};

}  // namespace chlorophyll

#pragma once

#include "core/gateway.hpp"

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#include <atomic>
#include <cstdint>
#include <string>

namespace chlorophyll {

// Answers the navigation unit on the PPP link, and nobody else: every name has our address, and each HTTP request
// leaves again over HTTPS. The decisions are in core/gateway.hpp. Never writes what goes through in the log.
class GatewayServer {
public:
    // Network byte order. Lives as long as the program.
    esp_err_t start(const GatewayRules& rules, const std::string& carwings_ca, std::uint32_t own, std::uint32_t unit);

    void allow(bool allowed) { allowed_ = allowed; }
    std::uint32_t take_bytes() { return bytes_.exchange(0); }

private:
    void accept_requests();
    void answer_names();
    void work();
    void serve(int unit);
    void refuse(int unit, int status);

    GatewayRules rules_;
    std::string carwings_ca_;
    std::uint32_t own_ = 0, unit_ = 0;
    int listening_ = -1, names_ = -1;
    QueueHandle_t waiting_ = nullptr;
    std::atomic<bool> allowed_ = false;
    std::atomic<std::uint32_t> bytes_ = 0;
};

}  // namespace chlorophyll

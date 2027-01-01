#pragma once

#include "core/settings.hpp"

#include "esp_err.h"
#include "esp_netif_sntp.h"

namespace chlorophyll {

// `settings` must outlive the network: the server name is not copied.
inline esp_err_t start_clock_sync(const Settings& settings) {
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG(settings.time_server.c_str());
    config.wait_for_sync = false;
    return esp_netif_sntp_init(&config);
}

}  // namespace chlorophyll

#include "sdkconfig.h"
#if CONFIG_CHLOROPHYLL_EMULATOR

#include "drivers/network.hpp"

#include "clock_sync.hpp"

#include "esp_check.h"
#include "esp_eth.h"
#include "esp_eth_mac_openeth.h"
#include "esp_event.h"
#include "esp_netif.h"

#include <atomic>

namespace chlorophyll::network {
namespace {

constexpr char kTag[] = "network";

std::atomic<bool> has_address = false;
esp_eth_handle_t card = nullptr;

}  // namespace

esp_err_t start(const Settings& settings) {
    ESP_RETURN_ON_ERROR(esp_netif_init(), kTag, "netif");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), kTag, "events");
    const esp_netif_config_t netif_config = ESP_NETIF_DEFAULT_ETH();
    esp_netif_t* netif = esp_netif_new(&netif_config);

    const eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
    phy_config.autonego_timeout_ms = 100;
    const esp_eth_config_t config =
        ETH_DEFAULT_CONFIG(esp_eth_mac_new_openeth(&mac_config), esp_eth_phy_new_generic(&phy_config));
    ESP_RETURN_ON_ERROR(esp_eth_driver_install(&config, &card), kTag, "card");
    ESP_RETURN_ON_ERROR(esp_netif_attach(netif, esp_eth_new_netif_glue(card)), kTag, "attach");
    const auto on_ip = [](void*, esp_event_base_t, std::int32_t, void*) { has_address = true; };
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, on_ip, nullptr), kTag, "event");
    ESP_RETURN_ON_ERROR(start_clock_sync(settings), kTag, "clock");
    return esp_eth_start(card);
}

void poll(Uptime) {}

bool up() { return has_address; }

void stop() {
    if (card) esp_eth_stop(card);
}

}  // namespace chlorophyll::network

#endif

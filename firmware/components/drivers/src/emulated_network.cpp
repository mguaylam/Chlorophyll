#include "sdkconfig.h"
#if CONFIG_CHLOROPHYLL_EMULATOR

#include "drivers/network.hpp"

#include "esp_check.h"
#include "esp_eth.h"
#include "esp_eth_mac_openeth.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"

#include <atomic>
#include <cstdlib>

namespace chlorophyll::network {
namespace {

constexpr char kTag[] = "network";

std::atomic<bool> has_address = false;
esp_eth_handle_t card = nullptr;
esp_netif_t* netif = nullptr;
bool joined = false;

}  // namespace

esp_err_t start() {
    ESP_RETURN_ON_ERROR(esp_netif_init(), kTag, "netif");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), kTag, "events");
    const esp_netif_config_t netif_config = ESP_NETIF_DEFAULT_ETH();
    netif = esp_netif_new(&netif_config);

    const eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
    phy_config.autonego_timeout_ms = 100;
    const esp_eth_config_t config =
        ETH_DEFAULT_CONFIG(esp_eth_mac_new_openeth(&mac_config), esp_eth_phy_new_generic(&phy_config));
    ESP_RETURN_ON_ERROR(esp_eth_driver_install(&config, &card), kTag, "card");
    ESP_RETURN_ON_ERROR(esp_netif_attach(netif, esp_eth_new_netif_glue(card)), kTag, "attach");
    const auto on_ip = [](void*, esp_event_base_t, std::int32_t, void*) { has_address = true; };
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, on_ip, nullptr), kTag, "event");
    // The interface only exists a moment after the card starts. With PPP in the build, a packet in between crashes ESP-IDF
    // 6.1.1, in ethernetif_input(). Not with the Wi-Fi: a station gives its packets to the network once it is connected.
    const auto receive = [](esp_eth_handle_t, std::uint8_t* packet, std::uint32_t size, void* owner) -> esp_err_t {
        auto* const netif = static_cast<esp_netif_t*>(owner);
        if (esp_netif_is_netif_up(netif)) return esp_netif_receive(netif, packet, size, nullptr);
        free(packet);
        return ESP_OK;
    };
    ESP_RETURN_ON_ERROR(esp_eth_update_input_path(card, receive, netif), kTag, "input");
    return esp_eth_start(card);
}

esp_err_t join(const Settings&) {
    joined = true;
    return ESP_OK;
}

esp_err_t open_access_point(const std::string& password) {
    ESP_LOGI(kTag, "access point open, %s password", password.empty() ? "without" : "with");
    return ESP_OK;
}
void close_access_point() { ESP_LOGI(kTag, "access point closed"); }
bool from_access_point(int) { return true; }

void poll(Uptime, bool) {}

bool up() { return joined && has_address; }
esp_netif_t* interface() { return netif; }

void stop() {
    if (card) esp_eth_stop(card);
}

}  // namespace chlorophyll::network

#endif

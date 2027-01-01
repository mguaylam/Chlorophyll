#include "sdkconfig.h"
#if !CONFIG_CHLOROPHYLL_EMULATOR

#include "drivers/network.hpp"

#include "clock_sync.hpp"

#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"

#include <algorithm>
#include <atomic>

namespace chlorophyll::network {
namespace {

constexpr char kTag[] = "wifi";
constexpr Uptime kRetry = 5s;

std::atomic<bool> has_address = false;
std::atomic<bool> to_connect = false;  // no attempt under way
std::optional<Uptime> tried_at;
bool started = false;

void on_wifi(void*, esp_event_base_t, std::int32_t event, void* data) {
    if (event == WIFI_EVENT_STA_START) to_connect = true;
    if (event != WIFI_EVENT_STA_DISCONNECTED) return;
    ESP_LOGW(kTag, "not connected, reason %d", static_cast<wifi_event_sta_disconnected_t*>(data)->reason);
    has_address = false;
    to_connect = true;
}

void on_ip(void*, esp_event_base_t, std::int32_t event, void*) { has_address = event == IP_EVENT_STA_GOT_IP; }

}  // namespace

esp_err_t start(const Settings& settings) {
    ESP_RETURN_ON_ERROR(esp_netif_init(), kTag, "netif");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), kTag, "events");
    ESP_RETURN_ON_FALSE(esp_netif_create_default_wifi_sta(), ESP_ERR_NO_MEM, kTag, "station");
    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&init), kTag, "init");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), kTag, "storage");  // ours are in storage.cpp
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, nullptr), kTag, "event");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_ip, nullptr), kTag, "event");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP, on_ip, nullptr), kTag, "event");

    wifi_config_t config = {};
    // Both may fill their field completely, without a zero at the end.
    std::ranges::copy(settings.wifi_ssid, config.sta.ssid);
    std::ranges::copy(settings.wifi_password, config.sta.password);
    config.sta.threshold.authmode = settings.wifi_password.empty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
    config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;  // the strongest access point, not the first one
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), kTag, "mode");
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_STA, &config), kTag, "config");
    ESP_RETURN_ON_ERROR(start_clock_sync(settings), kTag, "clock");
    ESP_RETURN_ON_ERROR(esp_wifi_start(), kTag, "start");
    started = true;
    return ESP_OK;
}

void poll(Uptime now) {
    if (!to_connect || (tried_at && now - *tried_at < kRetry)) return;
    tried_at = now;
    to_connect = false;
    if (esp_wifi_connect() != ESP_OK) to_connect = true;
}

bool up() { return has_address; }

void stop() {
    if (started) esp_wifi_stop();
}

}  // namespace chlorophyll::network

#endif

#include "sdkconfig.h"
#if !CONFIG_CHLOROPHYLL_EMULATOR

#include "drivers/network.hpp"

#include "core/wifi_choice.hpp"

#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "lwip/sockets.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <span>
#include <vector>

namespace chlorophyll::network {
namespace {

constexpr char kTag[] = "wifi";
constexpr Uptime kRetry = 5s;            // between two scans, of some 2 s each
constexpr Uptime kRetryWithPhone = 30s;  // looking for the network takes the radio away from the phone

constexpr Uptime kLongestScan = 15s;
constexpr std::uint16_t kMostSeen = 24;

esp_netif_t* station = nullptr;
esp_netif_t* access_point = nullptr;
std::atomic<bool> has_address = false;
std::atomic<bool> lost = false;     // the connection, or the attempt
std::atomic<bool> scanned = false;
std::atomic<int> phones = 0;           // on our access point

// Of the main task.
enum class Step { kIdle, kScanning, kOnNetwork };
Step step = Step::kIdle;
std::optional<WifiChooser> chooser;
std::optional<Uptime> scanned_at;
bool joined = false;
bool open = false;
bool radio_on = false;

void on_wifi(void*, esp_event_base_t, std::int32_t event, void* data) {
    switch (event) {
        case WIFI_EVENT_SCAN_DONE: scanned = true; break;
        case WIFI_EVENT_STA_DISCONNECTED:
            ESP_LOGW(kTag, "not connected, reason %d", static_cast<wifi_event_sta_disconnected_t*>(data)->reason);
            has_address = false;
            lost = true;
            break;
        case WIFI_EVENT_AP_START: phones = 0; break;
        case WIFI_EVENT_AP_STACONNECTED: ++phones; break;
        case WIFI_EVENT_AP_STADISCONNECTED: --phones; break;
        default: break;
    }
}

void on_ip(void*, esp_event_base_t, std::int32_t event, void*) { has_address = event == IP_EVENT_STA_GOT_IP; }

esp_err_t apply_mode() {
    if (!joined && !open) {
        radio_on = false;
        return esp_wifi_stop();
    }
    const wifi_mode_t mode = joined && open ? WIFI_MODE_APSTA : open ? WIFI_MODE_AP : WIFI_MODE_STA;
    return esp_wifi_set_mode(mode);
}

esp_err_t turn_on() {
    if (radio_on) return ESP_OK;
    const esp_err_t result = esp_wifi_start();
    radio_on = result == ESP_OK;
    return result;
}

std::vector<SeenNetwork> seen_networks() {
    std::uint16_t count = kMostSeen;
    std::vector<wifi_ap_record_t> records(count);
    if (esp_wifi_scan_get_ap_records(&count, records.data()) != ESP_OK) count = 0;  // the strongest ones
    std::vector<SeenNetwork> seen;
    for (const wifi_ap_record_t& record : std::span(records).first(count)) {
        seen.push_back({reinterpret_cast<const char*>(record.ssid), record.rssi, record.authmode == WIFI_AUTH_OPEN});
    }
    return seen;
}

esp_err_t connect(const WifiNetwork& network) {
    wifi_config_t config = {};
    // Both may fill their field completely, without a zero at the end.
    std::ranges::copy(network.ssid, config.sta.ssid);
    std::ranges::copy(network.password, config.sta.password);
    config.sta.threshold.authmode = network.password.empty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
    config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;  // the strongest access point, not the first one
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_STA, &config), kTag, "config");
    return esp_wifi_connect();
}

// The IPv4 address of one end of a connection, 0 if it has none. The server listens in IPv6, which shows IPv4
// addresses in its own way.
std::uint32_t ipv4_of(int socket, int (*end)(int, sockaddr*, socklen_t*)) {
    sockaddr_storage address = {};
    socklen_t size = sizeof(address);
    if (end(socket, reinterpret_cast<sockaddr*>(&address), &size) != 0) return 0;
    if (address.ss_family == AF_INET) return reinterpret_cast<const sockaddr_in&>(address).sin_addr.s_addr;
    const in6_addr& ipv6 = reinterpret_cast<const sockaddr_in6&>(address).sin6_addr;
    return IN6_IS_ADDR_V4MAPPED(&ipv6) ? ipv6.un.u32_addr[3] : 0;
}

}  // namespace

esp_err_t start() {
    ESP_RETURN_ON_ERROR(esp_netif_init(), kTag, "netif");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), kTag, "events");
    station = esp_netif_create_default_wifi_sta();
    ESP_RETURN_ON_FALSE(station, ESP_ERR_NO_MEM, kTag, "station");
    access_point = esp_netif_create_default_wifi_ap();
    ESP_RETURN_ON_FALSE(access_point, ESP_ERR_NO_MEM, kTag, "access point");
    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&init), kTag, "init");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), kTag, "storage");  // ours are in storage.cpp
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, nullptr), kTag, "event");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_ip, nullptr), kTag, "event");
    return esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP, on_ip, nullptr);
}

esp_err_t join(const Settings& settings) {
    chooser.emplace(settings.wifi, settings.open_wifi);
    joined = true;
    ESP_RETURN_ON_ERROR(apply_mode(), kTag, "mode");
    return turn_on();
}

esp_err_t open_access_point(const std::string& password) {
    std::uint8_t mac[6] = {};
    ESP_RETURN_ON_ERROR(esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP), kTag, "address");
    wifi_config_t config = {};
    auto& name = reinterpret_cast<char(&)[32]>(config.ap.ssid);
    config.ap.ssid_len = std::snprintf(name, sizeof(name), "Chlorophyll-%02X%02X", mac[4], mac[5]);
    if (password.empty()) {
        config.ap.authmode = WIFI_AUTH_OPEN;
    } else {
        if (password.size() < 8 || password.size() > 63) return ESP_ERR_INVALID_ARG;
        std::ranges::copy(password, config.ap.password);
        config.ap.authmode = WIFI_AUTH_WPA2_PSK;  // any phone knows it
        config.ap.pairwise_cipher = WIFI_CIPHER_TYPE_CCMP;
        config.ap.pmf_cfg.capable = true;
    }
    config.ap.channel = 1;  // or the one of the other network, once connected to it
    config.ap.max_connection = 2;
    config.ap.beacon_interval = 100;

    open = true;
    esp_err_t result = apply_mode();
    if (result == ESP_OK) result = esp_wifi_set_config(WIFI_IF_AP, &config);
    if (result == ESP_OK) result = turn_on();
    if (result != ESP_OK) {
        close_access_point();
        return result;
    }
    // For an owner who forgot it. On the serial port of the board, inside the box: whoever reads it could also read the flash.
    ESP_LOGW(kTag, "access point %s, password \"%s\", page http://192.168.4.1", name, password.c_str());
    return ESP_OK;
}

void close_access_point() {
    open = false;
    phones = 0;
    if (const esp_err_t error = apply_mode(); error != ESP_OK) ESP_LOGE(kTag, "close: %s", esp_err_to_name(error));
}

// Both ends are checked: the chip also accepts, from the other network, packets for the address of its access point.
bool from_access_point(int socket) {
    esp_netif_ip_info_t own = {};
    if (!access_point || esp_netif_get_ip_info(access_point, &own) != ESP_OK || own.ip.addr == 0) return false;
    return ipv4_of(socket, lwip_getsockname) == own.ip.addr &&
           (ipv4_of(socket, lwip_getpeername) & own.netmask.addr) == (own.ip.addr & own.netmask.addr);
}

void poll(Uptime now, bool broker_answers) {
    if (!joined) return;
    switch (step) {
        case Step::kIdle: {
            if (scanned_at && now - *scanned_at < (phones > 0 ? kRetryWithPhone : kRetry)) return;
            scanned_at = now;
            scanned = false;
            wifi_scan_config_t every_network = {};
            every_network.show_hidden = true;
            if (esp_wifi_scan_start(&every_network, false) == ESP_OK) step = Step::kScanning;
            return;
        }
        case Step::kScanning: {
            if (!scanned) {
                if (now - *scanned_at > kLongestScan) step = Step::kIdle;
                return;
            }
            const auto network = chooser->choose(seen_networks(), now);
            lost = false;
            step = network && connect(*network) == ESP_OK ? Step::kOnNetwork : Step::kIdle;
            return;
        }
        case Step::kOnNetwork:
            if (lost) {
                chooser->on_lost(now);
            } else if (chooser->give_up(now, has_address, broker_answers)) {
                ESP_LOGW(kTag, "the broker does not answer here");
                esp_wifi_disconnect();
                has_address = false;
            } else {
                return;
            }
            step = Step::kIdle;
            return;
    }
}

bool up() { return has_address; }
esp_netif_t* interface() { return station; }

void stop() {
    if (radio_on) esp_wifi_stop();
    radio_on = false;
}

}  // namespace chlorophyll::network

#endif

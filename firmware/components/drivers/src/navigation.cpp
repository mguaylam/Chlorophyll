#include "drivers/navigation.hpp"

#include "drivers/unit_port.hpp"
#include "gateway_server.hpp"

#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/ip4_addr.h"
#include "netif/ppp/pppapi.h"
#include "netif/ppp/pppos.h"

#include <array>
#include <atomic>
#include <mutex>
#include <vector>

namespace chlorophyll {
namespace {

constexpr char kTag[] = "navigation";

// Only between the unit and us.
const ip4_addr_t kOwn = {.addr = PP_HTONL(LWIP_MAKEU32(10, 64, 64, 64))};
const ip4_addr_t kUnit = {.addr = PP_HTONL(LWIP_MAKEU32(10, 64, 64, 65))};

}  // namespace

struct Navigation::Parts {
    std::vector<UnitModem> modems;  // one for each port, only used by the task
    GatewayServer gateway;
    netif link = {};
    ppp_pcb* ppp = nullptr;
    std::atomic<int> calling = -1;  // port of the PPP connection
    std::atomic<bool> over = false;
    std::atomic<bool> online = false;
    std::mutex mutex;
    std::optional<std::string> navi_id;  // behind the mutex

    void run();
    void on_bytes(int port, std::span<const std::uint8_t> bytes);
};

Navigation::Navigation() : parts_(std::make_unique<Parts>()) {}
Navigation::~Navigation() = default;

esp_err_t Navigation::start(const Settings& settings, std::string navi_id) {
    Parts& parts = *parts_;
    parts.modems.assign(unit_port::kPorts, UnitModem({settings.vin, settings.dcm_id, std::move(navi_id)}));

    const auto send = [](ppp_pcb*, const void* data, u32_t size, void* self) -> u32_t {
        const int port = static_cast<Parts*>(self)->calling;
        return port >= 0 && unit_port::write(port, {static_cast<const char*>(data), size}) ? size : 0;
    };
    const auto on_status = [](ppp_pcb*, int error, void* self) {
        if (error == PPPERR_NONE) {
            ESP_LOGI(kTag, "connected");
        } else {
            static_cast<Parts*>(self)->over = true;
        }
    };
    parts.ppp = pppapi_pppos_create(&parts.link, send, on_status, &parts);
    ESP_RETURN_ON_FALSE(parts.ppp, ESP_ERR_NO_MEM, kTag, "PPP");
    ppp_set_ipcp_ouraddr(parts.ppp, &kOwn);
    ppp_set_ipcp_hisaddr(parts.ppp, &kUnit);
    ppp_set_ipcp_dnsaddr(parts.ppp, 0, &kOwn);
    ppp_set_ipcp_dnsaddr(parts.ppp, 1, &kOwn);
    ppp_set_silent(parts.ppp, 1);  // the unit speaks first

    const GatewayRules rules{settings.carwings_host, settings.carwings_port, settings.carwings_key, settings.other_sites};
    ESP_RETURN_ON_ERROR(parts.gateway.start(rules, settings.carwings_ca, kOwn.addr, kUnit.addr), kTag, "gateway");
    ESP_RETURN_ON_ERROR(unit_port::start(), kTag, "port");
    const auto run = [](void* self) { static_cast<Parts*>(self)->run(); };
    return xTaskCreate(run, "navigation", 6144, &parts, 5, nullptr) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

void Navigation::show(bool online, bool data_left) {
    parts_->online = online;
    parts_->gateway.allow(online && data_left);
}

std::uint32_t Navigation::take_bytes() { return parts_->gateway.take_bytes(); }

std::optional<std::string> Navigation::take_navi_id() {
    const std::lock_guard lock(parts_->mutex);
    return std::exchange(parts_->navi_id, std::nullopt);
}

void Navigation::Parts::run() {
    std::array<std::uint8_t, 512> buffer;
    while (true) {
        const auto received = unit_port::read(buffer);
        for (int port = 0; port < unit_port::kPorts; ++port) {
            if (unit_port::take_dropped(port) && calling == port) pppapi_close(ppp, 1);
        }
        if (over.exchange(false)) {
            const int port = calling.exchange(-1);
            ESP_LOGI(kTag, "connection over");
            if (port >= 0) unit_port::write(port, modems[port].on_hang_up());
        }
        if (received.size > 0) on_bytes(received.port, {buffer.data(), received.size});
    }
}

void Navigation::Parts::on_bytes(int port, std::span<const std::uint8_t> bytes) {
    UnitModem& modem = modems[port];
    const std::string id_before = modem.identity().navi_id;
    std::string answer;
    while (!bytes.empty() && !modem.dialled()) {
        answer += modem.on_byte(static_cast<char>(bytes.front()), online && calling < 0);
        bytes = bytes.subspan(1);
        if (const auto refused = modem.take_refused()) ESP_LOGW(kTag, "refused command: %.40s", refused->c_str());
        if (!modem.dialled()) continue;
        ESP_LOGI(kTag, "call on port %d", port);
        unit_port::write(port, std::exchange(answer, {}));  // CONNECT, before the first byte of PPP
        calling = port;
        if (pppapi_listen(ppp) != ERR_OK) over = true;
    }
    if (!answer.empty()) unit_port::write(port, answer);
    if (modem.identity().navi_id != id_before) {
        const std::lock_guard lock(mutex);
        navi_id = modem.identity().navi_id;
    }
    if (bytes.empty() || calling != port) return;
    // Lost only if the chip has no memory left. Like noise on a line: the unit sends it again.
    pppos_input_tcpip(ppp, bytes.data(), static_cast<int>(bytes.size()));
}

}  // namespace chlorophyll

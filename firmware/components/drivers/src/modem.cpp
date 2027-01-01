#include "drivers/modem.hpp"

#include "board/board.hpp"
#include "drivers/modem_port.hpp"

#include "esp_attr.h"
#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif_defaults.h"
#include "esp_netif_ppp.h"
#include "esp_rtc_time.h"
#include "esp_system.h"
#include "netif/ppp/ppp.h"
#include "sdkconfig.h"

#include <algorithm>
#include <array>

namespace chlorophyll {
namespace {

constexpr char kTag[] = "modem";
constexpr Uptime kSupplyRises = 100ms;  // before its pins are driven
constexpr Uptime kReset = 300ms;        // of PERST#: 150 to 460 ms
constexpr Uptime kAfterPowerDown = 1s;  // Quectel, before the supply is cut
constexpr Uptime kAddressPatience = 90s;
#if CONFIG_CHLOROPHYLL_EMULATOR
constexpr Uptime kOffTime = 0s;
#else
constexpr Uptime kOffTime = 12s;  // for its supply to really go down: docs/esp32-pins.md, problem 2
#endif

// Microseconds of the clock that goes on during deep sleep.
RTC_DATA_ATTR std::uint64_t cut_at = 0;

Uptime still_off_for() {
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON: return 0s;
        case ESP_RST_DEEPSLEEP: {
            const auto off_for = std::chrono::floor<Uptime>(std::chrono::microseconds(esp_rtc_get_time_us() - cut_at));
            return std::max<Uptime>(kOffTime - off_for, 0s);
        }
        default: return kOffTime;  // it was cut just now, without notice
    }
}

esp_err_t transmit(void*, void* bytes, std::size_t size) { return modem_port::write(bytes, size) ? ESP_OK : ESP_FAIL; }

struct Glue {
    esp_netif_driver_base_t base;  // first: ESP-IDF sees only this part
};

esp_err_t attach(esp_netif_t* netif, void* glue) {
    static_cast<Glue*>(glue)->base.netif = netif;
    esp_netif_driver_ifconfig_t driver = {};
    driver.handle = glue;
    driver.transmit = transmit;
    return esp_netif_set_driver_config(netif, &driver);
}

}  // namespace

esp_err_t Modem::start(const Settings& settings, Uptime now) {
    const esp_netif_config_t config = ESP_NETIF_DEFAULT_PPP();
    netif_ = esp_netif_new(&config);
    ESP_RETURN_ON_FALSE(netif_, ESP_ERR_NO_MEM, kTag, "PPP");
    static Glue glue = {};
    glue.base.post_attach = attach;
    ESP_RETURN_ON_ERROR(esp_netif_attach(netif_, &glue), kTag, "attach");
    esp_netif_ppp_config_t ppp = {};
    ppp.ppp_error_event_enabled = true;
    ESP_RETURN_ON_ERROR(esp_netif_ppp_set_params(netif_, &ppp), kTag, "PPP");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_PPP_GOT_IP, on_event, this), kTag, "event");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_PPP_LOST_IP, on_event, this), kTag, "event");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(NETIF_PPP_STATUS, ESP_EVENT_ANY_ID, on_event, this), kTag, "event");

    settings_ = &settings;
    if (board::modem_was_kept_on()) {
        ESP_RETURN_ON_ERROR(modem_port::open(), kTag, "port");
        dialog_.emplace(settings, true, now);
        enter(Supply::kOn, now);
    } else {
        allowed_at_ = now + still_off_for();
    }
    return ESP_OK;
}

// In the task of the events.
void Modem::on_event(void* self, esp_event_base_t base, std::int32_t event, void*) {
    Modem& modem = *static_cast<Modem*>(self);
    if (base == IP_EVENT && event == IP_EVENT_PPP_GOT_IP) {
        modem.has_address_ = true;
    } else if (base == IP_EVENT || event != PPPERR_NONE) {
        modem.has_address_ = false;
        modem.over_ = true;
    }
}

void Modem::poll(Uptime now) {
    if (!settings_) return;
    const Uptime waited = now - since_;
    switch (supply_) {
        case Supply::kOff:
            if (goal_ != Goal::kOnline || now < allowed_at_) return;
            if (board::set_modem_supply(true) != ESP_OK) return;
            ESP_LOGI(kTag, "on");
            return enter(Supply::kStarting, now);
        case Supply::kStarting:
            if (waited < kSupplyRises) return;
            if (const esp_err_t error = modem_port::open(); error != ESP_OK) {
                ESP_LOGE(kTag, "port: %s", esp_err_to_name(error));
                return cut(now);
            }
            dialog_.emplace(*settings_, false, now);
            return enter(Supply::kOn, now);
        case Supply::kResetting:
            if (waited < kReset) return;
            modem_port::reset(false);
            enter(Supply::kOn, now);
            break;
        case Supply::kEnding:
            if (waited >= kAfterPowerDown) cut(now);
            return;
        case Supply::kOn: break;
    }

    dialog_->aim(goal_);
    if (in_ppp_ && has_address_) dialog_->on_address();
    if (in_ppp_ && !has_address_ && !over_ && now - called_at_ >= kAddressPatience) {
        ESP_LOGW(kTag, "no address");
        esp_netif_action_stop(netif_, nullptr, 0, nullptr);
        over_ = true;
    }
    if (in_ppp_ && over_) {
        ESP_LOGI(kTag, "connection over");
        in_ppp_ = has_address_ = false;
        modem_port::flow_control(false);
        dialog_->on_hung_up(now);
    }
    receive(now);
    const std::string text = dialog_->poll(now);
    if (!text.empty()) modem_port::write(text.data(), text.size());
    if (const auto note = dialog_->take_note()) ESP_LOGW(kTag, "%s", note->c_str());
    switch (dialog_->take_request()) {
        case ModemDialog::Request::kNone: break;
        case ModemDialog::Request::kHangUp: esp_netif_action_stop(netif_, nullptr, 0, nullptr); break;
        case ModemDialog::Request::kReset:
            ESP_LOGW(kTag, "reset");
            modem_port::reset(true);
            return enter(Supply::kResetting, now);
    }
    if (dialog_->off()) enter(Supply::kEnding, now);
}

void Modem::receive(Uptime now) {
    std::array<char, 512> buffer;
    while (const std::size_t size = modem_port::read(buffer)) {
        std::size_t taken = 0;
        if (!in_ppp_) {
            const bool was_armed = dialog_->armed();
            taken = dialog_->read({buffer.data(), size}, now);
            if (dialog_->online()) begin_ppp(now);
            if (!was_armed && dialog_->armed()) ESP_LOGI(kTag, "doorbell ready");
        }
        if (!in_ppp_ || taken == size) continue;
        if (dialog_->says_goodbye({buffer.data() + taken, size - taken})) {
            ESP_LOGW(kTag, "the network ended the connection");
            esp_netif_action_stop(netif_, nullptr, 0, nullptr);
        }
        esp_netif_receive(netif_, buffer.data() + taken, size - taken, nullptr);
    }
}

void Modem::begin_ppp(Uptime now) {
    ESP_LOGI(kTag, "connected to the network");
    over_ = has_address_ = false;
    in_ppp_ = true;
    modem_port::flow_control(true);
    called_at_ = now;
    esp_netif_action_start(netif_, nullptr, 0, nullptr);
}

void Modem::cut(Uptime now) {
    ESP_LOGI(kTag, "off");
    dialog_.reset();
    modem_port::close();
    board::set_modem_supply(false);
    cut_at = esp_rtc_get_time_us();
    allowed_at_ = now + kOffTime;
    enter(Supply::kOff, now);
}

}  // namespace chlorophyll

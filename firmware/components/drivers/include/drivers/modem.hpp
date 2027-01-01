#pragma once

#include "core/modem_dialog.hpp"
#include "core/settings.hpp"
#include "core/time.hpp"

#include "esp_err.h"
#include "esp_netif.h"

#include <atomic>
#include <optional>
#include <string_view>

namespace chlorophyll {

// The cellular modem: its supply, its serial port and its PPP connection. All from the main task. What is said to
// it is in core/modem_dialog.hpp.
class Modem {
public:
    using Goal = ModemDialog::Goal;

    // After network::start(). `settings` must outlive this object. Without it, the modem stays off.
    esp_err_t start(const Settings& settings, Uptime now);

    // Turns it on again if it has to be online.
    void aim(Goal goal) { goal_ = goal; }

    // To be called every 10 ms.
    void poll(Uptime now);

    bool up() const { return has_address_; }
    bool armed() const { return dialog_ && dialog_->armed(); }  // the doorbell
    bool rung() const { return dialog_ && dialog_->rung(); }
    bool settled() const { return supply_ == Supply::kOff || (goal_ == Goal::kDoorbell && armed()); }  // ready for deep sleep

    esp_netif_t* interface() const { return netif_; }

private:
    enum class Supply { kOff, kStarting, kOn, kResetting, kEnding };

    static void on_event(void* self, esp_event_base_t base, std::int32_t event, void* data);
    void enter(Supply supply, Uptime now) { supply_ = supply, since_ = now; }
    void receive(Uptime now);
    void begin_ppp(Uptime now);
    void cut(Uptime now);

    const Settings* settings_ = nullptr;  // null: no modem
    std::optional<ModemDialog> dialog_;
    Goal goal_ = Goal::kOnline;
    Supply supply_ = Supply::kOff;
    Uptime since_{};
    Uptime allowed_at_{};  // to turn it on
    Uptime called_at_{};
    bool in_ppp_ = false;
    esp_netif_t* netif_ = nullptr;
    std::atomic<bool> has_address_ = false;
    std::atomic<bool> over_ = false;  // the PPP connection
};

}  // namespace chlorophyll

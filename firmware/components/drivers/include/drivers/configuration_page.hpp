#pragma once

#include "core/page.hpp"
#include "core/settings.hpp"
#include "drivers/release_update.hpp"

#include "esp_err.h"
#include "esp_http_server.h"

#include <atomic>
#include <mutex>

namespace chlorophyll {

// The web server of the access point: settings and updates. It runs in its own task. The main one gives it what to
// show, and does what it asks.
class ConfigurationPage {
public:
    // settings: those in use.
    explicit ConfigurationPage(const Settings& settings) : settings_(settings) {}

    esp_err_t start();
    void stop();  // not while busy(): it would wait for the end
    bool running() const { return server_; }

    void show(const PageStatus& status);

    bool busy() const { return busy_ || release_.working(); }  // receiving something
    bool updating() const { return updating_ || release_.installing(); }  // the firmware
    bool take_used() { return used_.exchange(false) || release_.working(); }  // since the last call, by a person
    bool take_reached() { return reached_.exchange(false); }  // the same, or by a page that refreshes itself
    bool restart_asked() const { return restart_asked_ || release_.installed(); }  // new settings or firmware. The answer may still be on its way

private:
    class Busy;

    template <esp_err_t (ConfigurationPage::*handler)(httpd_req_t*)>
    static esp_err_t checked(httpd_req_t* request);

    PageStatus status();
    esp_err_t send_page(httpd_req_t* request);
    esp_err_t send_status(httpd_req_t* request);
    esp_err_t send_settings(httpd_req_t* request);
    esp_err_t receive_settings(httpd_req_t* request);
    esp_err_t receive_firmware(httpd_req_t* request);
    esp_err_t look_for_release(httpd_req_t* request);
    esp_err_t install_release(httpd_req_t* request);
    std::string_view update_refusal();

    const Settings& settings_;
    httpd_handle_t server_ = nullptr;

    ReleaseUpdate release_;

    std::mutex mutex_;
    PageStatus status_;

    std::atomic<bool> busy_ = false;
    std::atomic<bool> updating_ = false;
    std::atomic<bool> used_ = false;
    std::atomic<bool> reached_ = false;
    std::atomic<bool> restart_asked_ = false;
};

}  // namespace chlorophyll

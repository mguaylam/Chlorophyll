#include "drivers/configuration_page.hpp"

#include "drivers/firmware_update.hpp"
#include "drivers/network.hpp"
#include "drivers/storage.hpp"

#include "esp_log.h"
#include "esp_timer.h"

#include <algorithm>
#include <memory>

namespace chlorophyll {
namespace {

constexpr char kTag[] = "page";
constexpr std::size_t kLongestSettings = 24 * 1024;  // the certificates, mostly
constexpr std::size_t kChunk = 4096;                 // a sector of the flash
constexpr Uptime kSettingsTime = 15s;
constexpr Uptime kFirmwareTime = 5min;  // the radio of the TCU must not stay on for a phone that left
constexpr Uptime kRefusalTime = 20s;
constexpr int kSilences = 10;           // of 2 s, in a row

extern const char kPage[] asm("_binary_page_html_start");

// Receives the whole body, piece by piece. False: it stopped, or `use` refused a piece.
bool receive(httpd_req_t* request, char* buffer, std::size_t size, Uptime patience, auto use) {
    const std::int64_t end = esp_timer_get_time() + std::chrono::microseconds(patience).count();
    int silences = 0;
    for (std::size_t left = request->content_len; left > 0;) {
        if (esp_timer_get_time() > end) return false;
        const int received = httpd_req_recv(request, buffer, std::min(left, size));
        if (received == HTTPD_SOCK_ERR_TIMEOUT && ++silences < kSilences) continue;
        if (received <= 0) return false;
        silences = 0;
        if (!use(buffer, static_cast<std::size_t>(received))) return false;
        left -= received;
    }
    return true;
}

esp_err_t send_json(httpd_req_t* request, const std::string& json, const char* status = HTTPD_200) {
    httpd_resp_set_status(request, status);
    httpd_resp_set_type(request, "application/json");
    return httpd_resp_send(request, json.data(), static_cast<ssize_t>(json.size()));
}

// Reads the rest of the body first: a phone that is still sending would lose the answer.
esp_err_t refuse(httpd_req_t* request, const char* status, std::string_view error) {
    ESP_LOGW(kTag, "%s: %.*s", request->uri, static_cast<int>(error.size()), error.data());
    const std::int64_t end = esp_timer_get_time() + std::chrono::microseconds(kRefusalTime).count();
    char ignored[512];
    int left = 0;
    while ((left = httpd_req_recv(request, ignored, sizeof(ignored))) > 0 && esp_timer_get_time() < end) {}
    const esp_err_t sent = send_json(request, error_json(error), status);
    return left == 0 ? sent : ESP_FAIL;  // closes the connection
}

std::string header(httpd_req_t* request, const char* name) {
    char value[64];
    return httpd_req_get_hdr_value_str(request, name, value, sizeof(value)) == ESP_OK ? value : "";
}

esp_err_t on_open(httpd_handle_t, int socket) { return network::from_access_point(socket) ? ESP_OK : ESP_FAIL; }

}  // namespace

// Tells the main task not to stop the server, for as long as it lives.
class ConfigurationPage::Busy {
public:
    explicit Busy(std::atomic<bool>& flag) : flag_(flag) { flag_ = true; }
    ~Busy() { flag_ = false; }
    Busy(const Busy&) = delete;
    Busy& operator=(const Busy&) = delete;

private:
    std::atomic<bool>& flag_;
};

esp_err_t ConfigurationPage::start() {
    if (server_) return ESP_OK;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 12 * 1024;  // JSON, and the signature of an update
    config.max_uri_handlers = 12;
    config.lru_purge_enable = true;
    config.recv_wait_timeout = 2;
    config.send_wait_timeout = 2;
    config.open_fn = on_open;
    if (const esp_err_t error = httpd_start(&server_, &config); error != ESP_OK) {
        server_ = nullptr;
        return error;
    }
    using Page = ConfigurationPage;
    const httpd_uri_t uris[] = {
        {"/", HTTP_GET, checked<&Page::send_page>, this},
        {"/status", HTTP_GET, checked<&Page::send_status>, this},
        {"/settings", HTTP_GET, checked<&Page::send_settings>, this},
        {"/settings", HTTP_POST, checked<&Page::receive_settings>, this},
        {"/firmware", HTTP_POST, checked<&Page::receive_firmware>, this},
        {"/release/look", HTTP_POST, checked<&Page::look_for_release>, this},
        {"/release/install", HTTP_POST, checked<&Page::install_release>, this},
    };
    for (const httpd_uri_t& uri : uris) ESP_ERROR_CHECK(httpd_register_uri_handler(server_, &uri));
    return ESP_OK;
}

void ConfigurationPage::stop() {
    if (server_) httpd_stop(server_);
    server_ = nullptr;
}

void ConfigurationPage::show(const PageStatus& status) {
    const std::lock_guard lock(mutex_);
    status_ = status;
}

PageStatus ConfigurationPage::status() {
    const std::lock_guard lock(mutex_);
    return status_;
}

template <esp_err_t (ConfigurationPage::*handler)(httpd_req_t*)>
esp_err_t ConfigurationPage::checked(httpd_req_t* request) {
    auto& page = *static_cast<ConfigurationPage*>(request->user_ctx);
    std::optional<Busy> busy;
    if (request->method != HTTP_GET) busy.emplace(page.busy_);
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    httpd_resp_set_hdr(request, "X-Content-Type-Options", "nosniff");
    if (!asked_by_number(header(request, "Host"))) return refuse(request, "403 Forbidden", "wrong_host");
    if (request->method != HTTP_GET) {
        if (header(request, "X-Chlorophyll").empty()) return refuse(request, "403 Forbidden", "wrong_page");
        if (page.restart_asked()) return refuse(request, "409 Conflict", "restarting");
    }
    page.reached_ = true;
    return (page.*handler)(request);
}

esp_err_t ConfigurationPage::send_page(httpd_req_t* request) {
    used_ = true;
    httpd_resp_set_hdr(request, "Content-Security-Policy",
                       "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; "
                       "img-src data:; form-action 'none'; base-uri 'none'; frame-ancestors 'none'");
    return httpd_resp_sendstr(request, kPage);
}

// Asked every few seconds by an open page: does not count as used, or a forgotten phone would keep the TCU awake.
esp_err_t ConfigurationPage::send_status(httpd_req_t* request) {
    PageStatus now = status();
    now.release = release_.status();
    return send_json(request, to_json(now));
}

esp_err_t ConfigurationPage::send_settings(httpd_req_t* request) { return send_json(request, public_json(settings_)); }

esp_err_t ConfigurationPage::receive_settings(httpd_req_t* request) {
    used_ = true;
    if (release_.working()) return refuse(request, "409 Conflict", "updating");  // or the restart would interrupt it
    if (request->content_len > kLongestSettings) return refuse(request, "413 Content Too Large", "too_long");
    std::string json;
    json.reserve(request->content_len);
    char buffer[512];
    const auto add = [&](const char* data, std::size_t size) { return json.append(data, size), true; };
    if (!receive(request, buffer, sizeof(buffer), kSettingsTime, add)) {
        return refuse(request, "408 Request Timeout", "interrupted");
    }

    const auto settings = change_settings(settings_, json);
    if (!settings) return refuse(request, "400 Bad Request", settings.error());
    if (!storage::save_settings(to_json(*settings))) {
        return refuse(request, "500 Internal Server Error", "storage_failed");
    }
    ESP_LOGI(kTag, "new settings");
    const esp_err_t sent = send_json(request, "{}");
    restart_asked_ = true;
    return sent;
}

std::string_view ConfigurationPage::update_refusal() {
    const PageStatus now = status();
    if (now.on_trial) return "on_trial";
    return release_.working() ? "updating" : now.update_refusal;
}

esp_err_t ConfigurationPage::look_for_release(httpd_req_t* request) {
    used_ = true;
    if (!release_.look()) return refuse(request, "409 Conflict", "updating");
    return send_json(request, "{}");
}

esp_err_t ConfigurationPage::install_release(httpd_req_t* request) {
    used_ = true;
    if (const auto refusal = update_refusal(); !refusal.empty()) return refuse(request, "409 Conflict", refusal);
    if (!release_.install()) return refuse(request, "409 Conflict", "no_release");
    return send_json(request, "{}");
}

esp_err_t ConfigurationPage::receive_firmware(httpd_req_t* request) {
    used_ = true;
    if (const auto refusal = update_refusal(); !refusal.empty()) return refuse(request, "409 Conflict", refusal);
    const Busy updating(updating_);

    firmware_update::Writer writer;
    const auto buffer = std::make_unique<char[]>(kChunk);
    esp_err_t result = writer.start();
    if (result != ESP_OK) return refuse(request, "500 Internal Server Error", "storage_failed");
    const auto write = [&](const char* data, std::size_t size) {
        used_ = true;
        result = writer.write(data, size);
        return result == ESP_OK;
    };
    const bool complete = receive(request, buffer.get(), kChunk, kFirmwareTime, write);
    if (result != ESP_OK) return refuse(request, "400 Bad Request", "not_a_firmware");
    if (!complete) return refuse(request, "408 Request Timeout", "interrupted");
    if (writer.finish() != ESP_OK) return refuse(request, "400 Bad Request", "wrong_signature");
    ESP_LOGI(kTag, "new firmware");
    const esp_err_t sent = send_json(request, "{}");
    restart_asked_ = true;
    return sent;
}

}  // namespace chlorophyll

#include "drivers/release_update.hpp"

#include "drivers/firmware_update.hpp"
#include "drivers/network.hpp"

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "sdkconfig.h"

#include <memory>

namespace chlorophyll {
namespace {

constexpr char kTag[] = "release";
constexpr char kReleases[] = CONFIG_CHLOROPHYLL_RELEASES;
constexpr char kFile[] = "chlorophyll-signed.bin";
constexpr std::uint32_t kStack = 12 * 1024;  // TLS, and the signature
constexpr UBaseType_t kPriority = 3;
constexpr int kPatience = 15'000;  // ms, for each answer
constexpr std::int64_t kLongestDownload = 5 * 60 * 1'000'000;
constexpr int kChunk = 4096;  // a sector of the flash. Also the longest header: GitHub sends to an address of about 1 KB
constexpr int kMostRedirections = 4;

class Request {
public:
    explicit Request(const std::string& address) {
        esp_http_client_config_t config = {};
        config.url = address.c_str();
        config.crt_bundle_attach = esp_crt_bundle_attach;
        config.timeout_ms = kPatience;
        config.buffer_size = kChunk;
        config.buffer_size_tx = kChunk;
        // Megabytes: never over cellular, even when it is the usual way out.
        if (esp_netif_get_netif_impl_name(network::interface(), interface_.ifr_name) == ESP_OK) config.if_name = &interface_;
        config.user_agent = "Chlorophyll";  // GitHub refuses a request without one
        client_ = esp_http_client_init(&config);
    }
    ~Request() {
        if (client_) esp_http_client_cleanup(client_);
    }
    Request(const Request&) = delete;
    Request& operator=(const Request&) = delete;

    // The status of the answer, 0 if there is none.
    int send() {
        if (!client_ || esp_http_client_open(client_, 0) != ESP_OK) return 0;
        if (esp_http_client_fetch_headers(client_) < 0) return 0;
        return esp_http_client_get_status_code(client_);
    }

    // Where the answer sends us, never without encryption. Empty: nowhere.
    std::string redirection() {
        char address[kChunk];
        if (esp_http_client_set_redirection(client_) != ESP_OK ||
            esp_http_client_get_url(client_, address, sizeof(address)) != ESP_OK) {
            return "";
        }
        esp_http_client_close(client_);
        return std::string_view(address).starts_with("https://") ? address : "";
    }

    std::int64_t size() { return esp_http_client_get_content_length(client_); }
    int read(char* buffer, int size) { return esp_http_client_read(client_, buffer, size); }

private:
    ifreq interface_ = {};
    esp_http_client_handle_t client_ = nullptr;
};

bool redirects(int status) { return status == 301 || status == 302 || status == 303 || status == 307 || status == 308; }

}  // namespace

bool ReleaseUpdate::look() { return start(&ReleaseUpdate::look_now); }

bool ReleaseUpdate::install() {
    return status().step == ReleaseStatus::Step::kFound && start(&ReleaseUpdate::install_now);
}

ReleaseStatus ReleaseUpdate::status() {
    const std::lock_guard lock(mutex_);
    return status_;
}

void ReleaseUpdate::set(ReleaseStatus::Step step, std::string_view error) {
    if (!error.empty()) ESP_LOGW(kTag, "%.*s", static_cast<int>(error.size()), error.data());
    const std::lock_guard lock(mutex_);
    status_.step = step;
    status_.error = error;
}

bool ReleaseUpdate::start(void (ReleaseUpdate::*work)()) {
    if (working_ || installed_) return false;
    work_ = work;
    const bool installs = work == &ReleaseUpdate::install_now;
    set(installs ? ReleaseStatus::Step::kInstalling : ReleaseStatus::Step::kLooking);
    installing_ = installs;
    working_ = true;
    const auto run = [](void* self) {
        auto& update = *static_cast<ReleaseUpdate*>(self);
        (update.*update.work_)();  // all it used is released before the next line
        update.installing_ = false;
        update.working_ = false;
        vTaskDelete(nullptr);
    };
    if (xTaskCreate(run, "release", kStack, this, kPriority, nullptr) == pdPASS) return true;
    installing_ = working_ = false;
    set(ReleaseStatus::Step::kFailed, "no_memory");
    return true;  // the page shows why
}

void ReleaseUpdate::look_now() {
    using Step = ReleaseStatus::Step;
    if (!network::up()) return set(Step::kFailed, "no_network");
    Request request(std::string(kReleases) + "/latest");
    const int status = request.send();
    if (status == 0) return set(Step::kFailed, "no_answer");
    const auto tag = redirects(status) ? release_tag(request.redirection()) : std::nullopt;
    if (!tag) return set(Step::kFailed, "no_release");
    ESP_LOGI(kTag, "latest: %s", tag->c_str());
    {
        const std::lock_guard lock(mutex_);
        status_.tag = *tag;
        status_.percent = 0;
    }
    set(newer_release(*tag, firmware_update::version()) ? Step::kFound : Step::kUpToDate);
}

void ReleaseUpdate::install_now() {
    using Step = ReleaseStatus::Step;
    const std::int64_t end = esp_timer_get_time() + kLongestDownload;
    Request request(std::string(kReleases) + "/download/" + status().tag + "/" + kFile);
    int status = request.send();
    for (int i = 0; i < kMostRedirections && redirects(status); ++i) {
        if (request.redirection().empty()) return set(Step::kFailed, "no_answer");
        status = request.send();
    }
    const std::int64_t size = request.size();
    if (status != 200 || size <= 0) return set(Step::kFailed, status == 0 ? "no_answer" : "no_release");

    firmware_update::Writer writer;
    if (writer.start() != ESP_OK) return set(Step::kFailed, "storage_failed");
    const auto buffer = std::make_unique<char[]>(kChunk);
    for (std::int64_t done = 0; done < size;) {
        const int received = request.read(buffer.get(), kChunk);
        if (received <= 0 || esp_timer_get_time() > end) return set(Step::kFailed, "interrupted");
        if (writer.write(buffer.get(), received) != ESP_OK) return set(Step::kFailed, "not_a_firmware");
        done += received;
        const std::lock_guard lock(mutex_);
        status_.percent = static_cast<int>(done * 100 / size);
    }
    if (writer.finish() != ESP_OK) return set(Step::kFailed, "wrong_signature");
    ESP_LOGI(kTag, "installed");
    installed_ = true;
    set(Step::kInstalled);
}

}  // namespace chlorophyll

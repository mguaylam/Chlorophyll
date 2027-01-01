#include "gateway_server.hpp"

#include "esp_check.h"
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_tls.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string_view>

namespace chlorophyll {
namespace {

constexpr char kTag[] = "gateway";
constexpr int kWorkers = 2;  // each encrypted connection takes about 40 KB
constexpr int kWaiting = 4;
constexpr std::uint32_t kStack = 8192;
constexpr UBaseType_t kPriority = 3;
constexpr std::size_t kLongestHead = 8192;
constexpr std::size_t kChunk = 2048;
constexpr int kServerPatience = 30'000;  // ms
constexpr int kUnitPatience = 15;        // s
constexpr std::uint32_t kHandshake = 6'000;  // bytes, about

class Tls {
public:
    ~Tls() {
        if (tls_) esp_tls_conn_destroy(tls_);
    }
    bool connect(const Forward& to, const std::string& ca) {
        esp_tls_cfg_t config = {};
        config.timeout_ms = kServerPatience;
        if (to.carwings && !ca.empty()) {
            config.cacert_buf = reinterpret_cast<const unsigned char*>(ca.c_str());
            config.cacert_bytes = ca.size() + 1;
        } else {
            config.crt_bundle_attach = esp_crt_bundle_attach;
        }
        tls_ = esp_tls_init();
        return tls_ && esp_tls_conn_new_sync(to.host.c_str(), static_cast<int>(to.host.size()), to.port, &config, tls_) == 1;
    }
    bool write(std::string_view bytes) {
        while (!bytes.empty()) {
            const auto sent = esp_tls_conn_write(tls_, bytes.data(), bytes.size());
            if (sent <= 0) return false;
            bytes.remove_prefix(sent);
        }
        return true;
    }
    // 0 at the end, negative if it went wrong or took too long.
    int read(std::array<char, kChunk>& buffer) {
        return static_cast<int>(esp_tls_conn_read(tls_, buffer.data(), buffer.size()));
    }

private:
    esp_tls_t* tls_ = nullptr;
};

bool send_all(int socket, std::string_view bytes) {
    while (!bytes.empty()) {
        const auto sent = send(socket, bytes.data(), bytes.size(), 0);
        if (sent <= 0) return false;
        bytes.remove_prefix(sent);
    }
    return true;
}

int open_socket(int type, std::uint32_t address, std::uint16_t port) {
    const int opened = socket(AF_INET, type, 0);
    if (opened < 0) return -1;
    const int yes = 1;  // the configuration page listens on the same port, for the phones
    setsockopt(opened, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in own = {};
    own.sin_family = AF_INET;
    own.sin_port = htons(port);
    own.sin_addr.s_addr = address;
    if (bind(opened, reinterpret_cast<sockaddr*>(&own), sizeof(own)) == 0) return opened;
    close(opened);
    return -1;
}

}  // namespace

esp_err_t GatewayServer::start(const GatewayRules& rules, const std::string& carwings_ca, std::uint32_t own,
                               std::uint32_t unit) {
    rules_ = rules;
    carwings_ca_ = carwings_ca;
    own_ = own;
    unit_ = unit;
    waiting_ = xQueueCreate(kWaiting, sizeof(int));
    ESP_RETURN_ON_FALSE(waiting_, ESP_ERR_NO_MEM, kTag, "queue");
    names_ = open_socket(SOCK_DGRAM, own_, 53);
    listening_ = open_socket(SOCK_STREAM, own_, 80);
    ESP_RETURN_ON_FALSE(names_ >= 0 && listening_ >= 0 && listen(listening_, kWaiting) == 0, ESP_FAIL, kTag, "sockets");

    const auto task = [&](TaskFunction_t run, const char* name, std::uint32_t stack) {
        return xTaskCreate(run, name, stack, this, kPriority, nullptr) == pdPASS;
    };
    bool started = task([](void* self) { static_cast<GatewayServer*>(self)->answer_names(); }, "names", 4096);
    started &= task([](void* self) { static_cast<GatewayServer*>(self)->accept_requests(); }, "gateway", 3072);
    for (int i = 0; i < kWorkers; ++i) {
        started &= task([](void* self) { static_cast<GatewayServer*>(self)->work(); }, "forward", kStack);
    }
    return started ? ESP_OK : ESP_ERR_NO_MEM;
}

void GatewayServer::answer_names() {
    std::array<char, 512> buffer;
    while (true) {
        sockaddr_in from = {};
        socklen_t size = sizeof(from);
        const auto received = recvfrom(names_, buffer.data(), buffer.size(), 0, reinterpret_cast<sockaddr*>(&from), &size);
        if (received < 0) vTaskDelay(pdMS_TO_TICKS(100));
        if (received <= 0 || from.sin_addr.s_addr != unit_) continue;
        const std::string answer = dns_answer({buffer.data(), static_cast<std::size_t>(received)}, ntohl(own_));
        if (!answer.empty()) sendto(names_, answer.data(), answer.size(), 0, reinterpret_cast<sockaddr*>(&from), size);
    }
}

void GatewayServer::accept_requests() {
    while (true) {
        sockaddr_in from = {};
        socklen_t size = sizeof(from);
        const int unit = accept(listening_, reinterpret_cast<sockaddr*>(&from), &size);
        if (unit < 0) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        // The chip also takes, from the Wi-Fi, packets for our address on the PPP link.
        if (from.sin_addr.s_addr != unit_ || xQueueSend(waiting_, &unit, 0) != pdTRUE) close(unit);
    }
}

void GatewayServer::work() {
    while (true) {
        int unit = -1;
        xQueueReceive(waiting_, &unit, portMAX_DELAY);
        const timeval patience = {.tv_sec = kUnitPatience, .tv_usec = 0};
        setsockopt(unit, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof(patience));
        setsockopt(unit, SOL_SOCKET, SO_SNDTIMEO, &patience, sizeof(patience));
        serve(unit);
        close(unit);
    }
}

// Then reads what is still coming, for a short time: closed too early, the unit would lose the answer.
void GatewayServer::refuse(int unit, int status) {
    ESP_LOGW(kTag, "answered %d", status);
    if (!send_all(unit, refusal(status))) return;
    shutdown(unit, SHUT_WR);
    const timeval patience = {.tv_sec = 1, .tv_usec = 0};
    setsockopt(unit, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof(patience));
    const std::int64_t end = esp_timer_get_time() + 5'000'000;
    std::array<char, 256> ignored;
    while (esp_timer_get_time() < end && recv(unit, ignored.data(), ignored.size(), 0) > 0) {}
}

void GatewayServer::serve(int unit) {
    const auto buffer = std::make_unique<std::array<char, kChunk>>();
    const auto from_unit = [&] { return static_cast<int>(recv(unit, buffer->data(), buffer->size(), 0)); };

    std::string received;
    std::optional<std::size_t> size;
    while (!(size = head_size(received))) {
        if (received.size() > kLongestHead) return refuse(unit, 431);
        const int more = from_unit();
        if (more <= 0) return;
        received.append(buffer->data(), more);
    }
    const auto request = forward(std::string_view(received).substr(0, *size), rules_);
    if (!request) return refuse(unit, request.error());
    if (!allowed_) return refuse(unit, 503);  // no network, or too much data today

    Tls server;
    bytes_ += kHandshake;
    if (!server.connect(*request, carwings_ca_)) return refuse(unit, 502);
    if (request->wants_continue && !send_all(unit, "HTTP/1.1 100 Continue\r\n\r\n")) return;

    // The request.
    bytes_ += request->head.size();
    if (!server.write(request->head)) return refuse(unit, 502);
    std::uint64_t left = request->body_size;
    std::string_view ready = std::string_view(received).substr(*size);
    while (left > 0) {
        if (ready.empty()) {
            const int more = from_unit();
            if (more <= 0) return;
            ready = {buffer->data(), static_cast<std::size_t>(more)};
        }
        ready = ready.substr(0, std::min<std::uint64_t>(left, ready.size()));
        bytes_ += ready.size();
        if (!allowed_ || !server.write(ready)) return refuse(unit, 502);
        left -= ready.size();
        ready = {};
    }

    // The answer.
    received.clear();
    while (!(size = head_size(received))) {
        const int more = received.size() > 2 * kLongestHead ? -1 : server.read(*buffer);
        if (more <= 0) return refuse(unit, 502);
        bytes_ += more;
        received.append(buffer->data(), more);
    }
    const auto head = answer(std::string_view(received).substr(0, *size), request->head.starts_with("HEAD "));
    if (!head) return refuse(unit, 502);
    ESP_LOGI(kTag, "%s: %.3s", request->carwings ? "CARWINGS" : "other site", head->head.c_str() + 9);
    if (!send_all(unit, head->head)) return;
    std::uint64_t expected = head->body_size.value_or(UINT64_MAX);
    ready = std::string_view(received).substr(*size);
    while (expected > 0) {
        ready = ready.substr(0, std::min<std::uint64_t>(expected, ready.size()));
        if (!allowed_ || !send_all(unit, ready)) return;
        expected -= ready.size();
        if (expected == 0) break;
        const int more = server.read(*buffer);
        if (more <= 0) break;
        bytes_ += more;
        ready = {buffer->data(), static_cast<std::size_t>(more)};
    }
    shutdown(unit, SHUT_WR);
}

}  // namespace chlorophyll

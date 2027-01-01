#include "drivers/mqtt.hpp"

#include "core/command.hpp"
#include "core/messages.hpp"

#include "esp_check.h"
#include "esp_log.h"
#include "esp_transport_ssl.h"
#include "lwip/sockets.h"

#include <algorithm>
#include <string_view>

namespace chlorophyll {
namespace {

constexpr char kTag[] = "mqtt";
constexpr int kAtLeastOnce = 1;
constexpr int kBuffer = 2048;
constexpr std::size_t kLongestKept = kBuffer / 2;  // longer than any valid command: refused as such
constexpr int kEvents = 32;
constexpr TickType_t kPatience = pdMS_TO_TICKS(3000);  // for the main task, shorter than the watchdog

const char* name(Outside::Topic topic) {
    switch (topic) {
        case Outside::Topic::kResult: return "result";
        case Outside::Topic::kState: return "state";
        case Outside::Topic::kAlert: return "alert";
        case Outside::Topic::kBattery: return "battery";
    }
    return "";
}

bool retained(Outside::Topic topic) { return topic == Outside::Topic::kState || topic == Outside::Topic::kBattery; }

}  // namespace

esp_err_t Mqtt::start(const Settings& settings) {
    prefix_ = "chlorophyll/" + settings.car_id + "/";
    command_topic_ = prefix_ + "cmd";
    events_ = xQueueCreate(kEvents, sizeof(RawEvent));
    answers_ = xQueueCreate(1, sizeof(Answer));
    ESP_RETURN_ON_FALSE(events_ && answers_, ESP_ERR_NO_MEM, kTag, "queues");

    // Our own transport, only to be able to cut it: see cut().
    transport_ = esp_transport_ssl_init();
    ESP_RETURN_ON_FALSE(transport_, ESP_ERR_NO_MEM, kTag, "transport");
    esp_transport_ssl_set_cert_data(transport_, settings.broker_ca.c_str(), static_cast<int>(settings.broker_ca.size()));

    const std::string client_id = "chlorophyll-" + settings.car_id;
    const std::string link_topic = prefix_ + "link";
    const std::string lost = lost_message();

    esp_mqtt_client_config_t config = {};
    config.broker.address.hostname = settings.broker_host.c_str();
    config.broker.address.port = settings.broker_port;
    config.broker.address.transport = MQTT_TRANSPORT_OVER_SSL;
    config.network.transport = transport_;
    config.network.reconnect_timeout_ms = 5000;
    config.credentials.client_id = client_id.c_str();
    if (!settings.broker_user.empty()) config.credentials.username = settings.broker_user.c_str();
    if (!settings.broker_password.empty()) config.credentials.authentication.password = settings.broker_password.c_str();
    config.session.disable_clean_session = true;  // commands wait in the broker while the TCU sleeps
    config.session.keepalive = 60;
    config.session.message_retransmit_timeout = 10'000;  // cellular can be slow
    config.session.last_will.topic = link_topic.c_str();
    config.session.last_will.msg = lost.c_str();
    config.session.last_will.qos = kAtLeastOnce;
    config.session.last_will.retain = true;
    config.buffer.size = kBuffer;
    config.outbox.limit = 32 * 1024;
    client_ = esp_mqtt_client_init(&config);  // copies the texts
    ESP_RETURN_ON_FALSE(client_, ESP_FAIL, kTag, "client");
    ESP_RETURN_ON_ERROR(esp_mqtt_client_register_event(client_, MQTT_EVENT_ANY, on_event, this), kTag, "events");
    return esp_mqtt_client_start(client_);
}

std::optional<Mqtt::Event> Mqtt::next_event() {
    RawEvent raw;
    if (!events_ || xQueueReceive(events_, &raw, 0) != pdTRUE) return std::nullopt;
    return Event{raw.kind, raw.number, std::unique_ptr<std::string>(raw.text)};
}

void Mqtt::answer(int command, bool safe) {
    const Answer answer{command, safe};
    xQueueOverwrite(answers_, &answer);
}

std::optional<int> Mqtt::publish(Outside::Topic topic, const std::string& message) {
    return enqueue(prefix_ + name(topic), message, retained(topic));
}

std::optional<int> Mqtt::publish_link(const std::string& message) { return enqueue(prefix_ + "link", message, true); }

// Since version 1.2.0 of the client, this only takes the lock of its outgoing queue, never the one it holds
// while it hands over a command.
std::optional<int> Mqtt::enqueue(const std::string& topic, const std::string& message, bool retained) {
    if (!client_ || leaving_) return std::nullopt;
    const int number = esp_mqtt_client_enqueue(client_, topic.c_str(), message.data(), static_cast<int>(message.size()),
                                               kAtLeastOnce, retained, true);
    return number > 0 ? std::optional(number) : std::nullopt;
}

void Mqtt::disconnect() {
    hold();
    if (client_) esp_mqtt_client_disconnect(client_);
}

void Mqtt::on_event(void* self, esp_event_base_t, std::int32_t, void* data) {
    static_cast<Mqtt*>(self)->handle(*static_cast<esp_mqtt_event_t*>(data));
}

// Runs in the MQTT task.
void Mqtt::handle(const esp_mqtt_event_t& event) {
    switch (event.event_id) {
        case MQTT_EVENT_BEFORE_CONNECT:
            while (leaving_) vTaskDelay(pdMS_TO_TICKS(50));
            break;
        case MQTT_EVENT_CONNECTED:
            if (leaving_) return cut();
            ESP_LOGI(kTag, "connected, session %s", event.session_present ? "kept" : "new");
            publish_link(online_message());
            if (esp_mqtt_client_subscribe(client_, command_topic_.c_str(), kAtLeastOnce) < 0) return cut();
            if (!post(Event::Kind::kConnected, 0)) cut();
            break;
        case MQTT_EVENT_DISCONNECTED:
            // Must not be lost: the main task would wait for answers that never come.
            while (!post(Event::Kind::kDisconnected, 0)) ESP_LOGE(kTag, "main task stuck");
            break;
        case MQTT_EVENT_PUBLISHED:
            if (!post(Event::Kind::kPublished, event.msg_id)) cut();
            break;
        case MQTT_EVENT_DELETED:
            cut();  // never acknowledged: the Tcu publishes it again after the reconnection
            break;
        case MQTT_EVENT_DATA:
            // The client acknowledges the message as soon as this function returns, whatever happened.
            if (!deliver(event)) cut();
            break;
        default:
            break;
    }
}

bool Mqtt::deliver(const esp_mqtt_event_t& event) {
    if (event.current_data_offset > 0) return true;  // rest of a message that is too long, already refused
    if (std::string_view(event.topic, event.topic_len) != command_topic_) return true;
    if (leaving_) return false;

    const int command = ++commands_;
    const std::size_t size = std::min<std::size_t>(event.data_len, kLongestKept);
    auto text = std::make_unique<std::string>(event.data, size);
    if (!post(Event::Kind::kCommand, command, text.get())) return false;
    text.release();  // now belongs to the main task

    const TickType_t start = xTaskGetTickCount();
    Answer answer;
    while (true) {
        const TickType_t waited = xTaskGetTickCount() - start;
        if (waited >= kPatience || xQueueReceive(answers_, &answer, kPatience - waited) != pdTRUE) return false;
        if (answer.command == command) return answer.safe;
    }
}

bool Mqtt::post(Event::Kind kind, int number, std::string* text) {
    const RawEvent event{kind, number, text};
    return xQueueSend(events_, &event, kPatience) == pdTRUE;
}

// From an event handler only. esp_mqtt_client_disconnect() would come too late: the client would first
// acknowledge the message it is handing over. With the socket closed for sending, it cannot.
void Mqtt::cut() {
    ESP_LOGW(kTag, "connection cut");
    const int socket = esp_transport_get_socket(transport_);
    if (socket >= 0) shutdown(socket, SHUT_RDWR);
}

}  // namespace chlorophyll

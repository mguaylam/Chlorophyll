#pragma once

#include "core/settings.hpp"
#include "core/tcu.hpp"

#include "esp_err.h"
#include "esp_event.h"
#include "esp_transport.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "mqtt_client.h"

#include <atomic>
#include <memory>
#include <optional>
#include <string>

namespace chlorophyll {

// The ESP32's own MQTT client. It runs in its own task, and hands everything over to the main one.
class Mqtt {
public:
    struct Event {
        enum class Kind { kConnected, kDisconnected, kPublished, kCommand };
        Kind kind;
        int number = 0;                       // of the message published, or of the command
        std::unique_ptr<std::string> text{};  // of the command
    };

    // `settings` must outlive this object: the certificate is not copied. Connects, and connects again by itself.
    esp_err_t start(const Settings& settings);

    // Every kCommand must be given to answer(). Until then the broker waits, and so does the MQTT task.
    std::optional<Event> next_event();

    // safe: the command is in flash. Otherwise the connection is cut, and the broker sends it again later.
    void answer(int command, bool safe);

    // The number comes back in a kPublished event, once the broker has the message.
    std::optional<int> publish(Outside::Topic topic, const std::string& message);
    std::optional<int> publish_link(const std::string& message);

    // Goodbye, without waiting. No command is accepted any more, and there is no new connection until resume().
    void disconnect();
    void hold() { leaving_ = true; }  // the same, when there is no connection
    void resume() { leaving_ = false; }

private:
    struct RawEvent {
        Event::Kind kind;
        int number;
        std::string* text;
    };
    struct Answer {
        int command;
        bool safe;
    };

    static void on_event(void* self, esp_event_base_t, std::int32_t, void* data);
    void handle(const esp_mqtt_event_t& event);
    bool deliver(const esp_mqtt_event_t& event);
    bool post(Event::Kind kind, int number, std::string* text = nullptr);
    void cut();
    std::optional<int> enqueue(const std::string& topic, const std::string& message, bool retained);

    std::string prefix_;
    std::string command_topic_;
    esp_transport_handle_t transport_ = nullptr;
    esp_mqtt_client_handle_t client_ = nullptr;
    QueueHandle_t events_ = nullptr;
    QueueHandle_t answers_ = nullptr;
    int commands_ = 0;
    std::atomic<bool> leaving_ = false;
};

}  // namespace chlorophyll

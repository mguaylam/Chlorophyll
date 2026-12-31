// Entry point. So far: put the board in its safe state and report what can be measured at boot.

#include "board/board.hpp"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "esp_timer.h"

namespace {
constexpr char kTag[] = "main";
}

extern "C" void app_main() {
    ESP_ERROR_CHECK(chlorophyll::board::enter_safe_state());

    ESP_LOGI(kTag, "board safe %lld us after start, reset reason %d", esp_timer_get_time(),
             static_cast<int>(esp_reset_reason()));
    ESP_LOGI(kTag, "free memory: %u bytes internal, %u of %u bytes PSRAM",
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
             static_cast<unsigned>(esp_psram_get_size()));
}

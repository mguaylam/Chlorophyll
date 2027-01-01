#include "drivers/firmware_update.hpp"

#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_system.h"

#include <cstring>
#include <utility>

namespace chlorophyll::firmware_update {
namespace {

constexpr char kTag[] = "update";

}  // namespace

bool on_trial() {
    esp_ota_img_states_t state;
    return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
           state == ESP_OTA_IMG_PENDING_VERIFY;
}

void keep() {
    const esp_err_t result = esp_ota_mark_app_valid_cancel_rollback();
    if (result == ESP_OK) ESP_LOGI(kTag, "new firmware kept");
    if (result != ESP_OK) ESP_LOGE(kTag, "not kept: %s", esp_err_to_name(result));
}

void go_back() {
    ESP_LOGE(kTag, "nobody reached this firmware: back to the previous one");
    esp_ota_mark_app_invalid_rollback_and_reboot();
    esp_restart();  // no other firmware: this one again
}

const char* version() { return esp_app_get_description()->version; }

std::uint32_t build_number() {
    std::uint32_t number;
    std::memcpy(&number, esp_app_get_description()->app_elf_sha256, sizeof(number));
    return number;
}

esp_err_t Writer::start() {
    slot_ = esp_ota_get_next_update_partition(nullptr);
    if (!slot_) return ESP_ERR_NOT_FOUND;
    return esp_ota_begin(slot_, OTA_WITH_SEQUENTIAL_WRITES, &handle_);  // erases little by little, not for seconds
}

esp_err_t Writer::write(const char* data, std::size_t size) { return esp_ota_write(handle_, data, size); }

esp_err_t Writer::finish() {
    esp_err_t result = esp_ota_end(std::exchange(handle_, 0));
    if (result == ESP_OK) result = esp_ota_set_boot_partition(slot_);
    if (result != ESP_OK) ESP_LOGE(kTag, "refused: %s", esp_err_to_name(result));
    return result;
}

}  // namespace chlorophyll::firmware_update

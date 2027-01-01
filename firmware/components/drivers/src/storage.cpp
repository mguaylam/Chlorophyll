#include "drivers/storage.hpp"

#include "esp_check.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

#include <utility>

namespace chlorophyll::storage {
namespace {

constexpr char kTag[] = "storage";
constexpr char kSpace[] = "tcu";
constexpr char kQueue[] = "queue";

class Space {
public:
    explicit Space(nvs_open_mode_t mode) { opened_ = nvs_open(kSpace, mode, &handle_) == ESP_OK; }
    ~Space() {
        if (opened_) nvs_close(handle_);
    }
    Space(const Space&) = delete;
    Space& operator=(const Space&) = delete;

    explicit operator bool() const { return opened_; }
    nvs_handle_t operator*() const { return handle_; }

private:
    nvs_handle_t handle_{};
    bool opened_ = false;
};

}  // namespace

esp_err_t start() {
    const esp_err_t result = nvs_flash_init();
    if (result != ESP_ERR_NVS_NO_FREE_PAGES && result != ESP_ERR_NVS_NEW_VERSION_FOUND) return result;
    // Unreadable for good. Better an empty memory than a TCU that restarts for ever.
    ESP_LOGE(kTag, "erased: %s", esp_err_to_name(result));
    ESP_RETURN_ON_ERROR(nvs_flash_erase(), kTag, "erase");
    return nvs_flash_init();
}

bool save_queue(std::string_view json) {
    const Space space(NVS_READWRITE);
    if (!space) return false;
    const esp_err_t written = nvs_set_blob(*space, kQueue, json.data(), json.size());
    const bool saved = written == ESP_OK && nvs_commit(*space) == ESP_OK;
    if (!saved) ESP_LOGE(kTag, "queue not saved: %s", esp_err_to_name(written));
    return saved;
}

std::string load_queue() {
    const Space space(NVS_READONLY);
    std::size_t size = 0;
    if (!space || nvs_get_blob(*space, kQueue, nullptr, &size) != ESP_OK) return {};
    std::string json(size, '\0');
    if (nvs_get_blob(*space, kQueue, json.data(), &size) != ESP_OK) return {};
    return json;
}

}  // namespace chlorophyll::storage

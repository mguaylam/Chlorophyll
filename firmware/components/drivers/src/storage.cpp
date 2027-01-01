#include "drivers/storage.hpp"

#include "core/page.hpp"

#include "bootloader_random.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_random.h"
#include "sdkconfig.h"
#include "nvs.h"
#include "nvs_flash.h"

#include <utility>

namespace chlorophyll::storage {
namespace {

constexpr char kTag[] = "storage";
constexpr char kSpace[] = "tcu";
constexpr char kQueue[] = "queue";
constexpr char kSettings[] = "settings";
constexpr char kAccess[] = "access";
constexpr char kNaviId[] = "navi_id";

class Space {
public:
    explicit Space(nvs_open_mode_t mode) { result_ = nvs_open(kSpace, mode, &handle_); }
    ~Space() {
        if (result_ == ESP_OK) nvs_close(handle_);
    }
    Space(const Space&) = delete;
    Space& operator=(const Space&) = delete;

    esp_err_t result() const { return result_; }
    nvs_handle_t operator*() const { return handle_; }

private:
    nvs_handle_t handle_{};
    esp_err_t result_;
};

bool save(const char* key, std::string_view json) {
    const Space space(NVS_READWRITE);
    esp_err_t result = space.result();
    if (result == ESP_OK) result = nvs_set_blob(*space, key, json.data(), json.size());
    if (result == ESP_OK) result = nvs_commit(*space);
    if (result != ESP_OK) ESP_LOGE(kTag, "%s not saved: %s", key, esp_err_to_name(result));
    return result == ESP_OK;
}

std::string load(const char* key) {
    const Space space(NVS_READONLY);
    esp_err_t result = space.result();
    std::size_t size = 0;
    if (result == ESP_OK) result = nvs_get_blob(*space, key, nullptr, &size);
    std::string json(size, '\0');
    if (result == ESP_OK) result = nvs_get_blob(*space, key, json.data(), &size);
    if (result == ESP_OK) return json;
    // Not found: never saved.
    if (result != ESP_ERR_NVS_NOT_FOUND) ESP_LOGE(kTag, "%s not read: %s", key, esp_err_to_name(result));
    return {};
}

}  // namespace

esp_err_t start() {
    const esp_err_t result = nvs_flash_init();
    if (result != ESP_ERR_NVS_NO_FREE_PAGES && result != ESP_ERR_NVS_NEW_VERSION_FOUND) return result;
    // Unreadable for good. Better an empty memory than a TCU that restarts for ever.
    ESP_LOGE(kTag, "erased: %s", esp_err_to_name(result));
    ESP_RETURN_ON_ERROR(nvs_flash_erase(), kTag, "erase");
    return nvs_flash_init();
}

bool save_queue(std::string_view json) { return save(kQueue, json); }
std::string load_queue() { return load(kQueue); }

bool save_settings(std::string_view json) { return save(kSettings, json); }
std::string load_settings() { return load(kSettings); }

bool save_navi_id(std::string_view id) { return save(kNaviId, id); }
std::string load_navi_id() { return load(kNaviId); }

std::string access_point_password() {
    std::string password = load(kAccess);
    if (!password.empty()) return password;
    std::string random(12, '\0');
#if !CONFIG_CHLOROPHYLL_EMULATOR
    bootloader_random_enable();  // without the radio, the numbers would be predictable
#endif
    esp_fill_random(random.data(), random.size());
#if !CONFIG_CHLOROPHYLL_EMULATOR
    bootloader_random_disable();
#endif
    password = access_password(random);
    save(kAccess, password);  // if it fails, another one next time
    return password;
}

}  // namespace chlorophyll::storage

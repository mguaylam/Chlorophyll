#pragma once

#include "esp_err.h"

#include <string>
#include <string_view>

namespace chlorophyll::storage {

// What must survive a 12 V cut, in the flash partition `nvs`.
// Without it, the TCU still works, and refuses commands: it could not avoid running one twice.
esp_err_t start();

bool save_queue(std::string_view json);  // true once it is in flash
std::string load_queue();

// The settings, as JSON. Empty: not configured.
bool save_settings(std::string_view json);
std::string load_settings();                // empty if there is none

// The identifier that the navigation unit gave itself. Empty: none yet.
bool save_navi_id(std::string_view id);
std::string load_navi_id();

// Of the configuration page. Chosen at random at the first start, then always the same. To be called before the ADC
// and the radio start: the source of randomness borrows them.
std::string access_point_password();

}  // namespace chlorophyll::storage

#pragma once

#include "esp_err.h"

#include <string>
#include <string_view>

namespace chlorophyll::storage {

// What must survive a 12 V cut, in the flash partition `nvs`.
// Without it, the TCU still works, and refuses commands: it could not avoid running one twice.
esp_err_t start();

bool save_queue(std::string_view json);  // true once it is in flash
std::string load_queue();                // empty if there is none

}  // namespace chlorophyll::storage

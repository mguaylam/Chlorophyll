#pragma once

#include "esp_err.h"
#include "esp_ota_ops.h"

#include <cstddef>
#include <cstdint>

// The two firmware slots. A new firmware is written in the one that does not run, and is on trial at its first
// start: unless keep() is called, any restart brings the previous one back.
namespace chlorophyll::firmware_update {

bool on_trial();
void keep();
[[noreturn]] void go_back();

const char* version();
std::uint32_t build_number();  // different for each build

class Writer {
public:
    ~Writer() {
        if (handle_) esp_ota_abort(handle_);
    }

    esp_err_t start();
    esp_err_t write(const char* data, std::size_t size);

    // Checks the signature, then chooses this firmware for the next start.
    esp_err_t finish();

private:
    const esp_partition_t* slot_ = nullptr;
    esp_ota_handle_t handle_ = 0;
};

}  // namespace chlorophyll::firmware_update

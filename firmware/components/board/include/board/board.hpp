#pragma once

#include "esp_err.h"

namespace chlorophyll::board {

// Drives every pin of kPins to its safe state: CAN driver off, modem off, USB detached.
// For a cold boot only: it would cut the modem supply that deep sleep keeps on.
esp_err_t enter_safe_state();

}  // namespace chlorophyll::board

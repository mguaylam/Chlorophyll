#pragma once

#include "esp_err.h"

namespace chlorophyll::board {

// Drives every pin of kPins to its safe state: CAN driver off, modem off, USB detached.
// To be called first at each start. After a deep sleep that kept the modem on, the modem stays on.
esp_err_t enter_safe_state();

// Never before its serial port is off: it must not be fed through its pins.
esp_err_t set_modem_supply(bool on);

// Last call before deep sleep: the modem supply stays on, or off, until enter_safe_state().
esp_err_t hold_modem_supply(bool on);

// The deep sleep that just ended kept the modem on: it is still connected.
bool modem_was_kept_on();

}  // namespace chlorophyll::board

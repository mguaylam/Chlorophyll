#pragma once

#include "core/command.hpp"

#define ARDUINOJSON_ENABLE_ARDUINO_STRING 0
#define ARDUINOJSON_ENABLE_ARDUINO_STREAM 0
#define ARDUINOJSON_ENABLE_ARDUINO_PRINT 0
#define ARDUINOJSON_ENABLE_PROGMEM 0
#include <ArduinoJson.h>

namespace chlorophyll {

std::expected<Command, Refusal> command_from_json(JsonObjectConst json);
void command_to_json(const Command& command, JsonObject json);

}  // namespace chlorophyll

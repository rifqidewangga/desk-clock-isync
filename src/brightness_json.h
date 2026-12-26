#pragma once

#include <ArduinoJson.h>

#include "brightness.h"

// The same JSON is used in the settings file and in the API:
// {"day":{"display":6,"strip":0},"night":{"display":1,"strip":100},"nightFrom":18,"nightTo":6}
namespace brightness {

void write(JsonObject out, const Plan& plan);

// Changes only what is in the JSON. False if a value is not allowed, and then the target may be half changed: use a copy.
bool read(JsonVariantConst in, Level& level);
bool read(JsonVariantConst in, Plan& plan);

}  // namespace brightness

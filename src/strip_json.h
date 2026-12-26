#pragma once

#include <ArduinoJson.h>

#include "led_effects.h"

// The same JSON is used in the settings file and in the API: {"effect":"steady","color":"#ffc946","speed":5}
namespace led_effects {

void write(JsonObject out, const Look& look);

// Changes only what is in the JSON. False if a value is not allowed, and then the target may be half changed: use a copy.
bool read(JsonVariantConst in, Look& look);

}  // namespace led_effects

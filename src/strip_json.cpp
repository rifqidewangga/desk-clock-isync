#include "strip_json.h"

#include <cstdio>

namespace led_effects {

void write(JsonObject out, const Look& look) {
    char color[8];
    snprintf(color, sizeof(color), "#%06x", unsigned(look.color & 0xFFFFFF));
    out["effect"] = name(look.effect);
    out["color"] = color;
    out["speed"] = look.speed;
}

bool read(JsonVariantConst in, Look& look) {
    if (!in["effect"].isNull() && !parseEffect(in["effect"].as<const char*>(), look.effect)) return false;
    if (!in["color"].isNull() && !parseColor(in["color"].as<const char*>(), look.color)) return false;
    if (in["speed"].isNull()) return true;
    const int speed = in["speed"].is<int>() ? in["speed"].as<int>() : 0;
    if (speed < kSlowest || speed > kFastest) return false;
    look.speed = uint8_t(speed);
    return true;
}

}  // namespace led_effects

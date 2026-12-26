#include "brightness_json.h"

namespace brightness {

namespace {

bool readNumber(JsonVariantConst in, uint8_t highest, uint8_t& target) {
    if (in.isNull()) return true;
    if (!in.is<int>()) return false;
    const int number = in.as<int>();
    if (number < 0 || number > highest) return false;
    target = uint8_t(number);
    return true;
}

void write(JsonObject out, const Level& level) {
    out["display"] = level.display;
    out["strip"] = level.strip;
}

}  // namespace

void write(JsonObject out, const Plan& plan) {
    write(out["day"].to<JsonObject>(), plan.day);
    write(out["night"].to<JsonObject>(), plan.night);
    out["nightFrom"] = plan.nightFrom;
    out["nightTo"] = plan.nightTo;
}

bool read(JsonVariantConst in, Level& level) {
    if (in.isNull()) return true;
    return in.is<JsonObjectConst>() && readNumber(in["display"], kMaxDisplay, level.display) &&
           readNumber(in["strip"], kMaxStrip, level.strip);
}

bool read(JsonVariantConst in, Plan& plan) {
    return read(in["day"], plan.day) && read(in["night"], plan.night) && readNumber(in["nightFrom"], 23, plan.nightFrom) &&
           readNumber(in["nightTo"], 23, plan.nightTo);
}

}  // namespace brightness

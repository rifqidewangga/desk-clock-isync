#include "brightness.h"

namespace brightness {

bool isNight(const Plan& plan, uint8_t hour) {
    if (plan.nightFrom <= plan.nightTo) return hour >= plan.nightFrom && hour < plan.nightTo;
    return hour >= plan.nightFrom || hour < plan.nightTo;  // past midnight
}

uint8_t stripPower(uint8_t percent) {
    if (percent == 0) return 0;
    if (percent >= kMaxStrip) return 255;
    const uint8_t power = uint32_t(percent) * percent * 255 / (kMaxStrip * kMaxStrip);
    return power ? power : 1;
}

}  // namespace brightness

#include "brightness.h"

namespace brightness {

bool isNight(const Plan& plan, uint8_t hour) {
    if (plan.nightFrom <= plan.nightTo) return hour >= plan.nightFrom && hour < plan.nightTo;
    return hour >= plan.nightFrom || hour < plan.nightTo;  // past midnight
}

}  // namespace brightness

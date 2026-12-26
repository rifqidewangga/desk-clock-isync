#pragma once

#include <cstdint>

// How bright the clock is by day and by night. No Arduino code, so it can be tested on a PC.
namespace brightness {

constexpr uint8_t kMaxDisplay = 16;
constexpr uint8_t kMaxStrip = 100;

struct Level {
    uint8_t display;  // 0 is off, 1 to 16 are the steps of the MAX7219
    uint8_t strip;    // percent, 0 is off
};

struct Plan {
    Level day = {6, 0};
    Level night = {1, 100};
    // Full hours, 0 to 23. The same hour twice means there is no night.
    uint8_t nightFrom = 18;
    uint8_t nightTo = 6;
};

bool isNight(const Plan& plan, uint8_t hour);

// What the LED driver needs, 0 to 255. Not proportional, because eyes notice small differences in dim light much more.
uint8_t stripPower(uint8_t percent);

}  // namespace brightness

#pragma once

#include <Arduino.h>

#include "lighting.h"

// The 8 color LEDs (WS2812).
class LedStrip {
public:
    explicit LedStrip(const Lighting& lighting) : lighting_(lighting) {}

    // Takes over the pin of the FLASH button.
    void begin();
    bool started() const { return started_; }
    void loop();

private:
    const Lighting& lighting_;
    bool started_ = false;
    led_effects::Frame shown_ = {};
    uint32_t drawnAt_ = 0;
    uint32_t shownAt_ = 0;
};

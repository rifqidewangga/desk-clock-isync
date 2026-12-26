#pragma once

#include <Arduino.h>

#include "lighting.h"

// The 8 warm white LEDs (WS2812).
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
    int shownPower_ = -1;
    uint32_t shownAt_ = 0;
};

#pragma once

#include <Arduino.h>

#include "config_store.h"
#include "connectivity.h"
#include "lighting.h"

// The LED matrix, 32 x 8. It shows the time, and now and then a message that scrolls past.
class Display {
public:
    Display(const ConfigStore& store, const Connectivity& connectivity, const Lighting& lighting)
        : store_(store), connectivity_(connectivity), lighting_(lighting) {}

    void begin();
    void loop();
    // While new firmware arrives, loop() does not run and the time would stand still. This stays until loop() runs again.
    void showUpdate(int percent);

private:
    String nextMessage();
    void stepMessage();
    void drawClock();

    const ConfigStore& store_;
    const Connectivity& connectivity_;
    const Lighting& lighting_;

    String message_;  // empty: the time is shown
    int position_ = 0;
    uint32_t steppedAt_ = 0;
    uint32_t messageEndedAt_ = 0;
    uint32_t drawnAt_ = 0;
    uint32_t configuredAt_ = 0;
    bool setupShown_ = false;
    bool dateShown_ = false;
    bool addressShown_ = false;
    bool recoveryShown_ = false;
};

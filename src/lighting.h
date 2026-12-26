#pragma once

#include <Arduino.h>

#include "config_store.h"

// How bright the display and the LED strip have to be at this moment.
class Lighting {
public:
    explicit Lighting(const ConfigStore& store) : store_(store) {}

    void loop();

    // While the time is not known, it is day.
    bool night() const;
    brightness::Level level() const;

    // Shows a level for a few seconds without saving it, for the sliders on the page.
    void preview(const brightness::Level& level);

private:
    const ConfigStore& store_;
    brightness::Level preview_ = {};
    bool previewing_ = false;
    uint32_t previewedAt_ = 0;
};

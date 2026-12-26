#pragma once

#include <Arduino.h>

#include "config_store.h"

// What the display and the LED strip have to show at this moment.
class Lighting {
public:
    explicit Lighting(const ConfigStore& store) : store_(store) {}

    void loop();

    // While the time is not known, it is day.
    bool night() const;
    brightness::Level level() const;
    led_effects::Look look() const;

    // These show something for a few seconds without saving it, while someone tries it on the page.
    void preview(const brightness::Level& level);
    void preview(const led_effects::Look& look);

private:
    const ConfigStore& store_;
    brightness::Level preview_ = {};
    bool previewing_ = false;
    uint32_t previewedAt_ = 0;
    led_effects::Look previewLook_;
    bool previewingLook_ = false;
    uint32_t lookPreviewedAt_ = 0;
};

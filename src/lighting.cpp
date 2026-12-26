#include "lighting.h"

#include <algorithm>

#include "local_clock.h"

namespace {
constexpr uint32_t kPreviewMs = 5000;
constexpr uint32_t kLookPreviewMs = 10000;  // the effects need more time
constexpr uint8_t kPreviewPercent = 50;
}  // namespace

void Lighting::loop() {
    if (previewing_ && millis() - previewedAt_ > kPreviewMs) previewing_ = false;
    if (previewingLook_ && millis() - lookPreviewedAt_ > kLookPreviewMs) previewingLook_ = false;
}

bool Lighting::night() const {
    return local_clock::known() && brightness::isNight(store_.settings().brightness, local_clock::now() / 3600 % 24);
}

brightness::Level Lighting::level() const {
    if (previewing_) return preview_;
    const brightness::Plan& plan = store_.settings().brightness;
    brightness::Level level = night() ? plan.night : plan.day;
    if (previewingLook_ && level.strip == 0) {  // a color cannot be tried on a strip that is off
        level.strip = std::max(plan.day.strip, plan.night.strip);
        if (level.strip == 0) level.strip = kPreviewPercent;
    }
    return level;
}

led_effects::Look Lighting::look() const { return previewingLook_ ? previewLook_ : store_.settings().strip; }

void Lighting::preview(const brightness::Level& level) {
    preview_ = level;
    previewing_ = true;
    previewedAt_ = millis();
}

void Lighting::preview(const led_effects::Look& look) {
    previewLook_ = look;
    previewingLook_ = true;
    lookPreviewedAt_ = millis();
}

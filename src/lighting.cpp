#include "lighting.h"

#include "local_clock.h"

namespace {
constexpr uint32_t kPreviewMs = 5000;
}

void Lighting::loop() {
    if (previewing_ && millis() - previewedAt_ > kPreviewMs) previewing_ = false;
}

bool Lighting::night() const {
    return local_clock::known() && brightness::isNight(store_.settings().brightness, local_clock::now() / 3600 % 24);
}

brightness::Level Lighting::level() const {
    if (previewing_) return preview_;
    const brightness::Plan& plan = store_.settings().brightness;
    return night() ? plan.night : plan.day;
}

void Lighting::preview(const brightness::Level& level) {
    preview_ = level;
    previewing_ = true;
    previewedAt_ = millis();
}

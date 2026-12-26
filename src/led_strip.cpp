#include "led_strip.h"

#include <FastLED.h>

#include "pins.h"

namespace {
constexpr uint32_t kFrameMs = 20;
// Sent again this often even without a change, to repair a disturbed signal.
constexpr uint32_t kRefreshMs = 1000;
CRGB leds[led_effects::kLeds];
}  // namespace

void LedStrip::begin() {
    FastLED.addLeds<WS2812, pins::kStrip, GRB>(leds, led_effects::kLeds);
    // led_effects gives the exact values for the LEDs. Do not use setBrightness(), setCorrection() or setTemperature():
    // they round dim colors down, and then only red is left.
    FastLED.setDither(DISABLE_DITHER);
    started_ = true;
}

void LedStrip::loop() {
    if (!started_) return;
    const uint32_t now = millis();
    if (now - drawnAt_ < kFrameMs) return;
    drawnAt_ = now;
    const led_effects::Frame frame = led_effects::render(lighting_.look(), lighting_.level().strip, now);
    if (frame == shown_ && now - shownAt_ < kRefreshMs) return;
    shown_ = frame;
    shownAt_ = now;
    for (int i = 0; i < led_effects::kLeds; i++) leds[i] = CRGB(frame[i].red, frame[i].green, frame[i].blue);
    FastLED.show();
}

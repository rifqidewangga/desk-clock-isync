#include "led_strip.h"

#include <FastLED.h>

#include "pins.h"

namespace {
constexpr int kLeds = 8;
// Sent again this often even without a change, to repair a disturbed signal.
constexpr uint32_t kRefreshMs = 1000;
CRGB leds[kLeds];
}  // namespace

void LedStrip::begin() {
    FastLED.addLeds<WS2812, pins::kStrip, GRB>(leds, kLeds).setCorrection(TypicalSMD5050);
    FastLED.setTemperature(CRGB(255, 150, 15));
    // Dithering changes the light a little with every refresh. At one refresh per second that is a visible flicker.
    FastLED.setDither(DISABLE_DITHER);
    started_ = true;
}

void LedStrip::loop() {
    if (!started_) return;
    const uint8_t power = brightness::stripPower(lighting_.level().strip);
    if (power == shownPower_ && millis() - shownAt_ < kRefreshMs) return;
    shownPower_ = power;
    shownAt_ = millis();
    fill_solid(leds, kLeds, power ? CRGB::White : CRGB::Black);
    FastLED.setBrightness(power);
    FastLED.show();
}

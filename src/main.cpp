#include <Arduino.h>

#include "config_store.h"
#include "connectivity.h"
#include "display.h"
#include "firmware_updater.h"
#include "led_strip.h"
#include "lighting.h"
#include "local_clock.h"
#include "pins.h"
#include "web_ui.h"

namespace {

constexpr uint32_t kResetWindowMs = 5000;
constexpr uint32_t kResetHoldMs = 5000;

ConfigStore store;
Connectivity connectivity(store);
Lighting lighting(store);
Display display(store, connectivity, lighting);
LedStrip strip(lighting);
FirmwareUpdater updater;
WebUi webUi(store, connectivity, lighting, display, updater);

// Pressing the FLASH button soon after the start, and holding it for 5 seconds, erases all settings.
// The button is on the data wire of the LED strip, so the strip has to wait until this is over.
void checkResetButton() {
    static bool wasPressed = false;
    static uint32_t pressedAt = 0;
    if (strip.started()) return;
    const uint32_t now = millis();
    const bool pressed = digitalRead(pins::kFlashButton) == LOW;
    if (pressed && !wasPressed) pressedAt = now;
    wasPressed = pressed;
    if (!pressed) {
        if (now > kResetWindowMs) strip.begin();
        return;
    }
    if (now - pressedAt < kResetHoldMs) return;
    Serial.println("Erasing all settings");
    store.factoryReset();
    // Restarting with the button held down would start the flashing mode instead of this program.
    while (digitalRead(pins::kFlashButton) == LOW) delay(20);
    ESP.restart();
}

}  // namespace

void setup() {
    Serial.begin(115200);
    Serial.printf("\n\nDesk Clock, version %s, build %s\n", FirmwareUpdater::version().c_str(),
                  FirmwareUpdater::buildId().c_str());
    pinMode(pins::kFlashButton, INPUT_PULLUP);
    store.begin();
    display.begin();
    local_clock::setUtcOffset(store.settings().utcOffset);
    local_clock::begin();
    connectivity.begin();
    webUi.begin();
}

// Nothing in here may wait: the clock, the web page and the Wi-Fi all depend on it.
void loop() {
    connectivity.loop();
    local_clock::loop();
    webUi.loop();
    lighting.loop();
    display.loop();
    checkResetButton();
    strip.loop();
    delay(1);
}

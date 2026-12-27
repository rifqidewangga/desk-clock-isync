#include "display.h"

#include <Adafruit_GFX.h>
#include <Max72xxPanel.h>
#include <time.h>

#include <algorithm>

#include "ClockFontRD.h"
#include "local_clock.h"
#include "pins.h"

namespace {

constexpr int kModules = 4;
constexpr int kLetterWidth = 6;  // with the space after it
constexpr uint32_t kStepMs = 50;
constexpr uint32_t kRedrawMs = 100;
constexpr uint32_t kSetupMessageEveryMs = 10000;
// The display switches itself off if its power drops for a moment, for example when the LED strip turns on.
constexpr uint32_t kConfigureMs = 1000;

// Created on first use and not before setup(), because the constructor already talks to the display.
Max72xxPanel& matrix() {
    static Max72xxPanel panel(pins::kMatrixCs, kModules, 1);
    return panel;
}

String dateText(uint32_t seconds) {
    const time_t value = seconds;
    struct tm parts;
    gmtime_r(&value, &parts);
    char day[16], monthAndYear[24];
    strftime(day, sizeof(day), "%A", &parts);
    strftime(monthAndYear, sizeof(monthAndYear), "%B %Y", &parts);
    return String(day) + ", " + parts.tm_mday + " " + monthAndYear;
}

}  // namespace

void Display::begin() {
    for (int module = 0; module < kModules; module++) {
        matrix().setRotation(module, 3);
        matrix().setPosition(module, kModules - 1 - module, 0);
    }
    matrix().fillScreen(0);
    matrix().write();
}

void Display::loop() {
    const uint32_t now = millis();
    if (now - configuredAt_ >= kConfigureMs) {
        configuredAt_ = now;
        matrix().configure();
    }
    if (message_.isEmpty()) {
        message_ = nextMessage();
        position_ = 0;
        steppedAt_ = now - kStepMs;
    }
    if (!message_.isEmpty()) {
        if (now - steppedAt_ < kStepMs) return;
        steppedAt_ = now;
        stepMessage();
    } else if (now - drawnAt_ >= kRedrawMs) {
        drawnAt_ = now;
        drawClock();
    }
}

void Display::showUpdate(int percent) {
    const String text = String(percent) + "%";
    matrix().setIntensity(std::max<int>(lighting_.level().display, 1) - 1);
    matrix().fillScreen(0);
    const int left = (matrix().width() - int(text.length()) * kLetterWidth + 1) / 2;
    for (int i = 0; i < int(text.length()); i++) matrix().drawChar(left + i * kLetterWidth, 0, text[i], 1, 0, 1);
    matrix().write();
}

// Each is shown once, except the one that is needed for the setup.
String Display::nextMessage() {
    if (!store_.settings().configured()) {
        if (setupShown_ && millis() - messageEndedAt_ < kSetupMessageEveryMs) return "";
        setupShown_ = true;
        return "Setup: join Wi-Fi " + connectivity_.hotspotName();
    }
    if (!dateShown_ && local_clock::known()) {
        dateShown_ = true;
        return dateText(local_clock::now());
    }
    if (!addressShown_ && connectivity_.online()) {
        addressShown_ = true;
        return WiFi.localIP().toString();
    }
    const bool recovery = connectivity_.hotspotActive() && !connectivity_.online();
    if (!recovery) {
        recoveryShown_ = false;
    } else if (!recoveryShown_) {
        recoveryShown_ = true;
        return (store_.settings().offline ? "Settings: join Wi-Fi " : "No Wi-Fi. To change it, join ") + connectivity_.hotspotName();
    }
    return "";
}

void Display::stepMessage() {
    matrix().setIntensity(std::max<int>(lighting_.level().display, 1) - 1);  // readable even if the display is off
    matrix().fillScreen(0);
    const int left = matrix().width() - position_;
    for (int i = 0; i < int(message_.length()); i++) {
        const int x = left + i * kLetterWidth;
        if (x > -kLetterWidth && x < matrix().width()) matrix().drawChar(x, 0, message_[i], 1, 0, 1);
    }
    matrix().write();

    if (++position_ > int(message_.length()) * kLetterWidth + matrix().width()) {
        message_ = "";
        messageEndedAt_ = millis();
    }
}

void Display::drawClock() {
    const uint8_t level = lighting_.level().display;
    matrix().fillScreen(0);
    if (level > 0) {
        matrix().setIntensity(level - 1);
        const uint32_t now = local_clock::now();
        if (local_clock::known()) {
            const int hour = now / 3600 % 24, minute = now / 60 % 60;
            if (hour >= 10) matrix().drawBitmap(0, 0, CF_LEFT[hour / 10], 8, 8, 1);
            matrix().drawBitmap(7, 0, CF_LEFT[hour % 10], 8, 8, 1);
            matrix().drawBitmap(17, 0, CF_RIGHT[minute / 10], 8, 8, 1);
            matrix().drawBitmap(24, 0, CF_RIGHT[minute % 10], 8, 8, 1);
        } else {
            for (const int x : {1, 8, 20, 27}) matrix().fillRect(x, 4, 4, 1, 1);  // --:--
        }
        if (now % 2 == 0) {
            matrix().fillRect(15, 1, 2, 2, 1);
            matrix().fillRect(15, 6, 2, 2, 1);
        }
    }
    matrix().write();
}

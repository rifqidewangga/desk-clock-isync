#pragma once

#include <Arduino.h>

#include "brightness.h"
#include "led_effects.h"

struct Settings {
    bool offline = false;  // used without Wi-Fi: only with its own hotspot
    String ssid;           // empty before the setup, and when offline
    String wifiPassword;
    String hostname = "desk-clock";
    String adminPassword;
    brightness::Plan brightness;
    led_effects::Look strip;
    int utcOffset = 7 * 60;  // the time zone, in minutes ahead of UTC

    bool configured() const { return offline || !ssid.isEmpty(); }
};

// Everything that survives a restart, kept as a small file in flash.
// The file is written next to the old one and then renamed, so a power cut never leaves half a file.
class ConfigStore {
public:
    void begin();

    const Settings& settings() const { return settings_; }

    // Each returns false, and changes nothing, if it could not be saved.
    bool saveWifi(const String& ssid, const String& password, const String& adminPassword);
    // For use without Wi-Fi. Forgets the network. An empty admin password keeps the old one.
    bool saveOffline(const String& adminPassword);
    bool saveAdminPassword(const String& password);
    bool saveHostname(const String& hostname);
    bool saveBrightness(const brightness::Plan& plan);
    bool saveStrip(const led_effects::Look& look);
    bool saveUtcOffset(int minutes);

    void factoryReset();

private:
    bool save(const Settings& next);

    Settings settings_;
};

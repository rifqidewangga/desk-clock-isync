#include "config_store.h"

#include <ArduinoJson.h>
#include <LittleFS.h>

#include "brightness_json.h"
#include "local_clock.h"
#include "strip_json.h"

namespace {
constexpr const char* kFile = "/settings.json";
constexpr const char* kNewFile = "/settings.json.new";
}  // namespace

void ConfigStore::begin() {
    if (!LittleFS.begin()) Serial.println("Error: Could not open the settings storage");
    File file = LittleFS.open(kFile, "r");
    if (!file) return;  // not set up yet
    JsonDocument doc;
    if (const auto error = deserializeJson(doc, file)) {
        Serial.printf("Error: The settings are unreadable: %s\n", error.c_str());
        return;
    }
    settings_.offline = doc["offline"] | false;
    settings_.ssid = doc["ssid"] | "";
    settings_.wifiPassword = doc["wifiPassword"] | "";
    settings_.hostname = doc["hostname"] | settings_.hostname.c_str();
    settings_.adminPassword = doc["adminPassword"] | "";
    brightness::Plan plan;
    if (brightness::read(doc["brightness"], plan)) settings_.brightness = plan;
    led_effects::Look look;
    if (led_effects::read(doc["strip"], look)) settings_.strip = look;
    const int utcOffset = doc["utcOffset"] | settings_.utcOffset;
    if (local_clock::isUtcOffset(utcOffset)) settings_.utcOffset = utcOffset;
}

bool ConfigStore::save(const Settings& next) {
    JsonDocument doc;
    doc["offline"] = next.offline;
    doc["ssid"] = next.ssid;
    doc["wifiPassword"] = next.wifiPassword;
    doc["hostname"] = next.hostname;
    doc["adminPassword"] = next.adminPassword;
    brightness::write(doc["brightness"].to<JsonObject>(), next.brightness);
    led_effects::write(doc["strip"].to<JsonObject>(), next.strip);
    doc["utcOffset"] = next.utcOffset;

    File file = LittleFS.open(kNewFile, "w");
    const bool written = file && !doc.overflowed() && serializeJson(doc, file) == measureJson(doc);
    file.close();
    if (!written || !LittleFS.rename(kNewFile, kFile)) {
        Serial.println("Error: Could not save the settings");
        return false;
    }
    settings_ = next;
    return true;
}

bool ConfigStore::saveWifi(const String& ssid, const String& password, const String& adminPassword) {
    Settings next = settings_;
    next.offline = false;
    next.ssid = ssid;
    next.wifiPassword = password;
    if (!adminPassword.isEmpty()) next.adminPassword = adminPassword;
    return save(next);
}

bool ConfigStore::saveOffline(const String& adminPassword) {
    Settings next = settings_;
    next.offline = true;
    next.ssid = next.wifiPassword = "";
    if (!adminPassword.isEmpty()) next.adminPassword = adminPassword;
    return save(next);
}

bool ConfigStore::saveAdminPassword(const String& password) {
    Settings next = settings_;
    next.adminPassword = password;
    return save(next);
}

bool ConfigStore::saveHostname(const String& hostname) {
    Settings next = settings_;
    next.hostname = hostname;
    return save(next);
}

bool ConfigStore::saveBrightness(const brightness::Plan& plan) {
    Settings next = settings_;
    next.brightness = plan;
    return save(next);
}

bool ConfigStore::saveStrip(const led_effects::Look& look) {
    Settings next = settings_;
    next.strip = look;
    return save(next);
}

bool ConfigStore::saveUtcOffset(int minutes) {
    Settings next = settings_;
    next.utcOffset = minutes;
    return save(next);
}

void ConfigStore::factoryReset() {
    if (!LittleFS.format()) Serial.println("Error: Could not erase the settings");
    settings_ = Settings{};
}

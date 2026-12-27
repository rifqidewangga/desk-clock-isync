#pragma once

#include <Arduino.h>
#include <DNSServer.h>
#include <ESP8266WiFi.h>

#include <vector>

#include "config_store.h"

// Owns the Wi-Fi radio.
//
// Not configured:     open setup hotspot with a captive portal.
// Configured:         joins the saved network and keeps retrying.
// Offline too long:   opens a recovery hotspot, protected by the admin password, and still keeps
//                     retrying. After a power cut the router usually boots slower than this device.
class Connectivity {
public:
    enum class Join { Idle, Connecting, Connected, Failed };

    struct Network {
        String ssid;
        int rssi;
        const char* security;  // "open" or "password"
    };

    explicit Connectivity(ConfigStore& store) : store_(store) {}

    void begin();
    void loop();

    bool online() const { return online_; }
    bool hotspotActive() const { return hotspotActive_; }
    // True when everyone who can reach the device had to know the hotspot (= admin) password.
    bool onlyTrustedClients() const { return hotspotActive_ && hotspotSecured_ && !online_; }
    const String& hotspotName() const { return hotspotName_; }
    IPAddress hotspotIp() const;
    bool isHotspotClient(const IPAddress& ip) const;

    // Tries a network and saves it, with the admin password if one is given, only if it works.
    // On failure the previous network is used again.
    void join(const String& ssid, const String& password, const String& adminPassword);
    Join joinState() const { return join_; }
    const char* joinError() const { return joinError_; }

    void requestScan() { scanWanted_ = true; }
    bool scanning() const { return scanWanted_ || scanRunning_; }
    const std::vector<Network>& networks() const { return networks_; }

    void restartMdns();
    // Opens the hotspot again as the settings say now, after the browser has received the reply: for a new admin password, or when the
    // device is no longer going to use Wi-Fi.
    void restartHotspot();

private:
    void stepJoin(uint32_t now);
    void finishJoin(uint32_t now);
    void failJoin(const char* reason);
    void stepSavedNetwork(uint32_t now);
    void stepScan(uint32_t now);
    void collectScan(int count);
    void startHotspot();
    void stopHotspot();
    const char* describeFailure() const;

    ConfigStore& store_;
    DNSServer dns_;
    String hotspotName_;
    bool online_ = false;
    bool hotspotActive_ = false;
    bool hotspotSecured_ = false;
    bool hotspotRestartPending_ = false;
    uint32_t hotspotRestartAt_ = 0;
    uint32_t onlineChangedAt_ = 0;
    uint32_t lastAttemptAt_ = 0;
    bool attempted_ = false;

    Join join_ = Join::Idle;
    const char* joinError_ = "";
    String joinSsid_, joinPassword_, joinAdminPassword_;
    bool joinStarted_ = false;
    uint32_t joinAt_ = 0;
    uint32_t joinAttempts_ = 0;
    uint32_t joinFinishedAt_ = 0;

    bool scanWanted_ = false;
    bool scanRunning_ = false;
    std::vector<Network> networks_;

    bool mdnsRunning_ = false;

    // Written by the Wi-Fi event handler.
    WiFiEventHandler onDisconnected_;
    volatile uint32_t failures_ = 0;
    volatile uint32_t lastFailureAt_ = 0;
    volatile uint8_t failureReason_ = 0;
};

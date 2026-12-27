#include "connectivity.h"

#include <ESP8266mDNS.h>

#include <algorithm>

namespace {

// An uncommon range, so it does not clash with the user's own network.
const IPAddress kHotspotIp(192, 168, 77, 1);
const IPAddress kHotspotMask(255, 255, 255, 0);

// Lets the browser receive the reply before the radio changes network.
constexpr uint32_t kReplyDelayMs = 700;
constexpr uint32_t kJoinTimeoutMs = 25000;
constexpr uint32_t kJoinMaxFailures = 2;
constexpr uint32_t kJoinRetryDelayMs = 1000;
// Keeps the hotspot up after a successful join, so the setup page can show the new address.
constexpr uint32_t kHotspotLingerMs = 60000;
constexpr uint32_t kRecoveryAfterMs = 120000;
constexpr uint32_t kRetryMs = 15000;
// Every attempt disturbs the hotspot, so attempts are rarer while someone is using it.
constexpr uint32_t kRetryWithHotspotMs = 30000;
constexpr uint32_t kRetryWithClientsMs = 120000;

}  // namespace

IPAddress Connectivity::hotspotIp() const { return kHotspotIp; }

bool Connectivity::isHotspotClient(const IPAddress& ip) const {
    return hotspotActive_ && ip[0] == kHotspotIp[0] && ip[1] == kHotspotIp[1] && ip[2] == kHotspotIp[2];
}

void Connectivity::begin() {
    char name[32];
    snprintf(name, sizeof(name), "DeskClock-%04X", unsigned(ESP.getChipId() & 0xFFFF));
    hotspotName_ = name;

    WiFi.persistent(false);
    onDisconnected_ = WiFi.onStationModeDisconnected([this](const WiFiEventStationModeDisconnected& event) {
        if (event.reason == WIFI_DISCONNECT_REASON_ASSOC_LEAVE) return;  // we disconnected ourselves
        failureReason_ = event.reason;
        lastFailureAt_ = millis();
        failures_ = failures_ + 1;
    });
    WiFi.mode(WIFI_STA);
    WiFi.hostname(store_.settings().hostname);
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
    // Retries are timed here, so that they do not make the recovery hotspot unusable.
    WiFi.setAutoReconnect(false);

    onlineChangedAt_ = millis();
    if (store_.settings().ssid.isEmpty()) startHotspot();  // for the setup, or because it is used without Wi-Fi
    if (!store_.settings().configured()) requestScan();
}

void Connectivity::loop() {
    const uint32_t now = millis();
    if (hotspotActive_) dns_.processNextRequest();
    if (mdnsRunning_) MDNS.update();

    const bool online = WiFi.status() == WL_CONNECTED;
    if (online != online_) {
        online_ = online;
        onlineChangedAt_ = now;
        if (online) {
            Serial.printf("Connected to \"%s\". Open http://%s.local or http://%s\n", WiFi.SSID().c_str(),
                          store_.settings().hostname.c_str(), WiFi.localIP().toString().c_str());
            restartMdns();
        } else {
            Serial.println("Wi-Fi connection lost");
        }
    }

    if (hotspotRestartPending_ && now - hotspotRestartAt_ >= kReplyDelayMs) {
        hotspotRestartPending_ = false;
        if (store_.settings().offline) WiFi.disconnect();
        if (hotspotActive_) stopHotspot();
        startHotspot();
    }
    if (join_ == Join::Connecting) {
        stepJoin(now);
        return;
    }
    stepScan(now);
    if (store_.settings().configured()) stepSavedNetwork(now);
}

void Connectivity::join(const String& ssid, const String& password, const String& adminPassword) {
    joinSsid_ = ssid;
    joinPassword_ = password;
    joinAdminPassword_ = adminPassword;
    joinError_ = "";
    joinStarted_ = false;
    joinAt_ = millis();
    join_ = Join::Connecting;
}

void Connectivity::stepJoin(uint32_t now) {
    if (!joinStarted_) {
        if (now - joinAt_ < kReplyDelayMs) return;
        if (scanRunning_) {
            // The radio cannot join while it scans. A scan takes a few seconds at most.
            const int count = WiFi.scanComplete();
            if (count == WIFI_SCAN_RUNNING && now - joinAt_ < kJoinTimeoutMs / 2) return;
            WiFi.scanDelete();
            scanRunning_ = false;
        }
        scanWanted_ = false;
        Serial.printf("Joining \"%s\"\n", joinSsid_.c_str());
        WiFi.disconnect();
        failures_ = 0;
        failureReason_ = 0;
        joinAttempts_ = 1;
        joinStarted_ = true;
        joinAt_ = now;
        WiFi.begin(joinSsid_, joinPassword_);
        return;
    }

    if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == joinSsid_) {
        finishJoin(now);
        return;
    }
    const uint32_t failures = failures_;
    if (failures >= kJoinMaxFailures || now - joinAt_ > kJoinTimeoutMs) {
        failJoin(describeFailure());
    } else if (failures >= joinAttempts_ && now - lastFailureAt_ > kJoinRetryDelayMs) {
        joinAttempts_ = failures + 1;
        WiFi.begin(joinSsid_, joinPassword_);
    }
}

void Connectivity::finishJoin(uint32_t now) {
    if (!store_.saveWifi(joinSsid_, joinPassword_, joinAdminPassword_)) {
        failJoin("Connected, but the settings could not be saved to flash.");
        return;
    }
    join_ = Join::Connected;
    joinFinishedAt_ = now;
    joinPassword_ = joinAdminPassword_ = "";
}

void Connectivity::failJoin(const char* reason) {
    Serial.printf("Could not join \"%s\": %s\n", joinSsid_.c_str(), reason);
    WiFi.disconnect();
    joinError_ = reason;
    join_ = Join::Failed;
    joinPassword_ = joinAdminPassword_ = "";
    attempted_ = false;  // go back to the saved network at once
}

const char* Connectivity::describeFailure() const {
    switch (failureReason_) {
        case WIFI_DISCONNECT_REASON_NO_AP_FOUND:
            return "Network not found. It may be out of range, or 5 GHz only: this device needs 2.4 GHz.";
        case WIFI_DISCONNECT_REASON_AUTH_EXPIRE:
        case WIFI_DISCONNECT_REASON_AUTH_FAIL:
        case WIFI_DISCONNECT_REASON_4WAY_HANDSHAKE_TIMEOUT:
        case WIFI_DISCONNECT_REASON_HANDSHAKE_TIMEOUT:
            return "The network refused the connection. Check the Wi-Fi password.";
        default:
            break;
    }
    if (WiFi.status() == WL_IDLE_STATUS) return "Joined the network, but it did not give this device an IP address.";
    return "Could not connect to the network. Move the device closer to the router and try again.";
}

void Connectivity::stepSavedNetwork(uint32_t now) {
    if (store_.settings().offline) {
        // The hotspot is the only way to the web page, so it stays. Nothing else uses the radio, so nothing disturbs it.
        if (hotspotActive_ || hotspotRestartPending_ || now - lastAttemptAt_ < kRetryMs) return;
        lastAttemptAt_ = now;
        startHotspot();
        return;
    }
    if (online_) {
        const bool lingering =
            now - onlineChangedAt_ < kHotspotLingerMs || (join_ == Join::Connected && now - joinFinishedAt_ < kHotspotLingerMs);
        if (hotspotActive_ && !lingering) stopHotspot();
        return;
    }

    const uint32_t offlineFor = now - onlineChangedAt_;
    // The setup hotspot is open. Once there is an admin password, only a protected one may stay up.
    if (hotspotActive_ && !hotspotSecured_ && offlineFor > kHotspotLingerMs) stopHotspot();
    if (!hotspotActive_ && offlineFor > kRecoveryAfterMs) startHotspot();

    if (scanning()) return;
    uint32_t interval = kRetryMs;
    if (hotspotActive_) interval = WiFi.softAPgetStationNum() ? kRetryWithClientsMs : kRetryWithHotspotMs;
    if (attempted_ && now - lastAttemptAt_ < interval) return;
    attempted_ = true;
    lastAttemptAt_ = now;
    WiFi.begin(store_.settings().ssid, store_.settings().wifiPassword);
}

void Connectivity::stepScan(uint32_t now) {
    if (scanRunning_) {
        const int count = WiFi.scanComplete();
        if (count == WIFI_SCAN_RUNNING) return;
        scanRunning_ = false;
        if (count >= 0) collectScan(count);
        WiFi.scanDelete();
        return;
    }
    if (!scanWanted_) return;
    scanWanted_ = false;
    if (!online_) {
        // A connection attempt in progress would make the scan fail.
        WiFi.disconnect();
        lastAttemptAt_ = now;
    }
    scanRunning_ = WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;
}

void Connectivity::collectScan(int count) {
    networks_.clear();
    for (int i = 0; i < count; i++) {
        const String ssid = WiFi.SSID(i);
        if (ssid.isEmpty()) continue;
        const auto known =
            std::find_if(networks_.begin(), networks_.end(), [&](const Network& network) { return network.ssid == ssid; });
        if (known == networks_.end()) {
            networks_.push_back({ssid, int(WiFi.RSSI(i)), WiFi.encryptionType(i) == ENC_TYPE_NONE ? "open" : "password"});
        } else if (WiFi.RSSI(i) > known->rssi) {
            known->rssi = WiFi.RSSI(i);
        }
    }
    std::sort(networks_.begin(), networks_.end(), [](const Network& a, const Network& b) { return a.rssi > b.rssi; });
}

void Connectivity::startHotspot() {
    const Settings& settings = store_.settings();
    hotspotSecured_ = settings.configured();
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAPConfig(kHotspotIp, kHotspotIp, kHotspotMask);
    if (!WiFi.softAP(hotspotName_, hotspotSecured_ ? settings.adminPassword : String())) {
        Serial.printf("Error: Could not start the hotspot\n");
        return;
    }
    // Every name leads here, which makes phones open the setup page by themselves.
    dns_.start(53, "*", kHotspotIp);
    hotspotActive_ = true;
    Serial.printf("Hotspot \"%s\" is up%s. Join it and open http://%s\n", hotspotName_.c_str(),
                  hotspotSecured_ ? " (use the admin password)" : "", kHotspotIp.toString().c_str());
}

void Connectivity::stopHotspot() {
    dns_.stop();
    WiFi.softAPdisconnect(true);
    hotspotActive_ = false;
    Serial.println("Hotspot is off");
}

void Connectivity::restartHotspot() {
    hotspotRestartPending_ = true;
    hotspotRestartAt_ = millis();
}

void Connectivity::restartMdns() {
    if (mdnsRunning_) MDNS.end();
    mdnsRunning_ = MDNS.begin(store_.settings().hostname);
    if (!mdnsRunning_) {
        Serial.printf("Error: Could not start mDNS\n");
        return;
    }
    MDNS.addService("http", "tcp", 80);
}

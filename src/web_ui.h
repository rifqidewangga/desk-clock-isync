#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESP8266WebServer.h>

#include <array>

#include "config_store.h"
#include "connectivity.h"
#include "display.h"
#include "firmware_updater.h"
#include "lighting.h"
#include "request_server.h"

// Serves the web page and its JSON API. Everything runs in the main loop.
class WebUi {
public:
    WebUi(ConfigStore& store, Connectivity& connectivity, Lighting& lighting, Display& display, FirmwareUpdater& updater)
        : store_(store), connectivity_(connectivity), lighting_(lighting), display_(display), updater_(updater) {}

    void begin();
    void loop();

private:
    using Handler = void (WebUi::*)();

    struct Session {
        String token;
        uint32_t lastUsedAt = 0;
    };

    void route(const char* path, HTTPMethod method, Handler handler);
    void routeProtected(const char* path, HTTPMethod method, Handler handler);

    void getPage();
    void getState();
    void postLogin();
    void postLogout();
    void getJoin();
    void postJoin();
    void postOffline();
    void getNetworks();
    void postScan();
    void getBrightness();
    void postBrightness();
    void postPreview();
    void getStrip();
    void postStrip();
    void postStripPreview();
    void postTime();
    void postInternetTime();
    void postSettings();
    void postFactoryReset();
    void receiveUpdate();
    void postUpdate();
    void handleUnknownPath();

    bool authorized();
    bool passwordMatches(const String& candidate);
    void recordLogin(bool success);
    bool loginBlocked() const;
    String sessionToken() const;
    void startSession();

    void restartSoon();
    bool redirectToPortal();
    bool readBody(JsonDocument& body);
    void sendJson(int code, const JsonDocument& body);
    void sendOk();
    void sendTime();
    void sendError(int code, const String& message);

    ConfigStore& store_;
    Connectivity& connectivity_;
    Lighting& lighting_;
    Display& display_;
    FirmwareUpdater& updater_;
    esp8266webserver::ESP8266WebServerTemplate<RequestServer> server_{80};
    std::array<Session, 8> sessions_;
    uint8_t failedLogins_ = 0;
    uint32_t loginBlockedAt_ = 0;
    bool updateStarted_ = false;
    bool handlingRequest_ = false;
    uint32_t receivedAt_ = 0;
    bool restartPending_ = false;
    uint32_t restartRequestedAt_ = 0;
};

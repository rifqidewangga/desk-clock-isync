#pragma once

#include <Arduino.h>
#include <ESP8266WiFi.h>

#include <array>
#include <string>

#include "http_request.h"

// ESP8266WebServer stops everything while it waits for the rest of a request: for 10 seconds and more, if a phone loses its Wi-Fi in the
// middle of one. With these two classes it only gets requests that have arrived completely.
// Files are the exception. They do not fit in memory, so they arrive while the web server reads them.

// A connection, and the request that has been collected from it.
class RequestClient : public WiFiClient {
public:
    RequestClient() = default;
    explicit RequestClient(const WiFiClient& client) : WiFiClient(client) {}

    // Takes what has arrived, without waiting.
    http_request::State collect();
    // Forgets what the web server has not read, so it cannot mistake that for another request.
    void finish();

    int available() override;
    int read() override;
    int read(uint8_t* buffer, size_t size) override;
    int peek() override;
    size_t peekBytes(uint8_t* buffer, size_t size) override;
    size_t peekAvailable() override;
    const char* peekBuffer() override;
    void peekConsume(size_t size) override;
    // Someone who has hung up cannot get a reply any more. Without these two, the web server tries for 2 seconds.
    int availableForWrite() override { return status() == ESTABLISHED ? WiFiClient::availableForWrite() : 0; }
    bool outputCanTimeout() override { return status() == ESTABLISHED; }

private:
    size_t left() const { return request_.size() - position_; }

    std::string request_;
    size_t position_ = 0;
    bool fileFollows_ = false;
};

class RequestServer : public WiFiServer {
public:
    using ClientType = RequestClient;
    using WiFiServer::WiFiServer;

    // The web server calls these instead of the ones of WiFiServer. A client is only one whose request is ready.
    RequestClient accept();
    bool hasClient();
    size_t hasClientData() { return hasClient(); }

private:
    struct Visitor {
        RequestClient client;
        uint32_t since = 0;
        bool here = false;
        bool ready = false;
    };

    void collect();

    std::array<Visitor, 4> visitors_;
};

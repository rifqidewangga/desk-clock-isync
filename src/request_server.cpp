#include "request_server.h"

#include <algorithm>

namespace {
constexpr size_t kMaxRequest = 3000;
constexpr uint32_t kMaxWaitMs = 10000;
// When every place is taken, a visitor who has not finished after this time makes room for the next one.
constexpr uint32_t kMinWaitMs = 1000;
}  // namespace

// --- RequestClient --------------------------------------------------------------------------

http_request::State RequestClient::collect() {
    const size_t before = request_.size();
    const size_t arrived = std::min<size_t>(WiFiClient::available(), kMaxRequest - before);
    if (arrived == 0) return http_request::State::Incomplete;
    request_.resize(before + arrived);
    request_.resize(before + std::max(WiFiClient::read(reinterpret_cast<uint8_t*>(&request_[before]), arrived), 0));

    const http_request::Progress progress = http_request::check(request_, kMaxRequest);
    fileFollows_ = progress.state == http_request::State::FileFollows;
    if (progress.state == http_request::State::Complete) request_.resize(progress.length);
    if (progress.state == http_request::State::Complete || fileFollows_) {
        // One request for each connection, because only the first one is collected here. The browser is told so in the reply.
        request_.insert(progress.headers - 2, "Connection: close\r\n");
        // Never wait for more than this request, not even if the web server reads it in another way than http_request.
        if (!fileFollows_) setTimeout(0);
    }
    return progress.state;
}

void RequestClient::finish() {
    request_.clear();
    request_.shrink_to_fit();
    position_ = 0;
    fileFollows_ = false;
}

int RequestClient::available() { return int(left()) + (fileFollows_ ? WiFiClient::available() : 0); }

int RequestClient::read() {
    if (left()) return uint8_t(request_[position_++]);
    return fileFollows_ ? WiFiClient::read() : -1;
}

int RequestClient::read(uint8_t* buffer, size_t size) {
    if (!left()) return fileFollows_ ? WiFiClient::read(buffer, size) : 0;
    size = peekBytes(buffer, size);
    position_ += size;
    return int(size);
}

int RequestClient::peek() {
    if (left()) return uint8_t(request_[position_]);
    return fileFollows_ ? WiFiClient::peek() : -1;
}

size_t RequestClient::peekBytes(uint8_t* buffer, size_t size) {
    if (!left()) return fileFollows_ ? WiFiClient::peekBytes(buffer, size) : 0;
    size = std::min(size, left());
    memcpy(buffer, &request_[position_], size);
    return size;
}

size_t RequestClient::peekAvailable() {
    if (left()) return left();
    return fileFollows_ ? WiFiClient::peekAvailable() : 0;
}

const char* RequestClient::peekBuffer() {
    if (left()) return &request_[position_];
    return fileFollows_ ? WiFiClient::peekBuffer() : nullptr;
}

void RequestClient::peekConsume(size_t size) {
    if (left()) position_ += std::min(size, left());
    else if (fileFollows_) WiFiClient::peekConsume(size);
}

// --- RequestServer --------------------------------------------------------------------------

void RequestServer::collect() {
    const uint32_t now = millis();
    Visitor* slowest = nullptr;
    for (Visitor& visitor : visitors_) {
        if (visitor.here && visitor.client.status() != ESTABLISHED) visitor = Visitor{};
        if (visitor.here && !visitor.ready && now - visitor.since > kMaxWaitMs) visitor = Visitor{};
        if (!visitor.here && WiFiServer::hasClient()) {
            visitor.client = RequestClient(WiFiServer::accept());
            visitor.since = now;
            visitor.here = true;
        }
        if (!visitor.here || visitor.ready) continue;
        switch (visitor.client.collect()) {
            case http_request::State::Complete:
            case http_request::State::FileFollows: visitor.ready = true; continue;
            case http_request::State::TooBig: visitor = Visitor{}; continue;
            case http_request::State::Incomplete: break;
        }
        if (!slowest || now - visitor.since > now - slowest->since) slowest = &visitor;
    }
    if (slowest && WiFiServer::hasClient() && now - slowest->since > kMinWaitMs) *slowest = Visitor{};
}

RequestClient RequestServer::accept() {
    collect();
    Visitor* first = nullptr;
    for (Visitor& visitor : visitors_) {
        if (visitor.ready && (!first || int32_t(visitor.since - first->since) < 0)) first = &visitor;
    }
    if (!first) return RequestClient();
    const RequestClient client = first->client;
    *first = Visitor{};
    return client;
}

bool RequestServer::hasClient() {
    collect();
    return std::any_of(visitors_.begin(), visitors_.end(), [](const Visitor& visitor) { return visitor.ready; });
}

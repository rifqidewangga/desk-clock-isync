#include "web_ui.h"

#include <Schedule.h>

#include <algorithm>
#include <climits>

#include "brightness_json.h"
#include "local_clock.h"
#include "strip_json.h"
#include "web_page.h"

namespace {

constexpr const char* kCookie = "dc_session=";
constexpr uint8_t kMaxFailedLogins = 5;
constexpr uint32_t kLoginBlockMs = 30000;
constexpr uint32_t kRestartDelayMs = 1000;
constexpr uint32_t kStalledMs = 10000;
constexpr uint32_t kStalledCheckUs = 200000;
constexpr const char* kWrongBrightness = "The display goes from 0 to 16, the LED strip from 0 to 100, and hours from 0 to 23.";
constexpr const char* kWrongStrip = "Choose one of the effects, a color such as #ffc946, and a speed from 1 to 10.";

// The admin password also protects the recovery hotspot, so it must be a valid WPA2 password.
bool isValidPassphrase(const String& text) {
    return text.length() >= 8 && text.length() <= 63 &&
           std::all_of(text.begin(), text.end(), [](char c) { return c >= 32 && c <= 126; });
}

bool isValidHostname(const String& name) {
    return name.length() >= 1 && name.length() <= 31 && name[0] != '-' && name[name.length() - 1] != '-' &&
           std::all_of(name.begin(), name.end(),
                       [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; });
}

const char* const kWrongAdminPassword = "The admin password needs 8 to 63 letters, digits or symbols, without accents or emoji.";
const char* const kWrongTime = "The time must be in the years 2026 to 2099.";

const char* describe(Connectivity::Join state) {
    switch (state) {
        case Connectivity::Join::Connecting: return "connecting";
        case Connectivity::Join::Connected: return "connected";
        case Connectivity::Join::Failed: return "failed";
        default: return "idle";
    }
}

const char* describe(local_clock::Chip state) {
    switch (state) {
        case local_clock::Chip::Working: return "ok";
        case local_clock::Chip::NotSet: return "not set";
        default: return "not found";
    }
}

const char* describe(local_clock::Sync state) {
    switch (state) {
        case local_clock::Sync::Done: return "done";
        case local_clock::Sync::Refused: return "refused";
        default: return "none";
    }
}

}  // namespace

void WebUi::begin() {
    route("/", HTTP_GET, &WebUi::getPage);
    route("/api/state", HTTP_GET, &WebUi::getState);
    route("/api/login", HTTP_POST, &WebUi::postLogin);
    route("/api/logout", HTTP_POST, &WebUi::postLogout);
    // Without login, because the setup page still needs the result once the device is online.
    route("/api/join", HTTP_GET, &WebUi::getJoin);

    routeProtected("/api/join", HTTP_POST, &WebUi::postJoin);
    routeProtected("/api/offline", HTTP_POST, &WebUi::postOffline);
    routeProtected("/api/networks", HTTP_GET, &WebUi::getNetworks);
    routeProtected("/api/networks/scan", HTTP_POST, &WebUi::postScan);
    routeProtected("/api/brightness", HTTP_GET, &WebUi::getBrightness);
    routeProtected("/api/brightness", HTTP_POST, &WebUi::postBrightness);
    routeProtected("/api/brightness/preview", HTTP_POST, &WebUi::postPreview);
    routeProtected("/api/strip", HTTP_GET, &WebUi::getStrip);
    routeProtected("/api/strip", HTTP_POST, &WebUi::postStrip);
    routeProtected("/api/strip/preview", HTTP_POST, &WebUi::postStripPreview);
    routeProtected("/api/time", HTTP_POST, &WebUi::postTime);
    routeProtected("/api/internet-time", HTTP_POST, &WebUi::postInternetTime);
    routeProtected("/api/settings", HTTP_POST, &WebUi::postSettings);
    routeProtected("/api/factory-reset", HTTP_POST, &WebUi::postFactoryReset);
    server_.on("/api/update", HTTP_POST, [this] { postUpdate(); }, [this] { receiveUpdate(); });
    server_.onNotFound([this] { handleUnknownPath(); });

    server_.collectHeaders("Cookie");
    server_.begin();

    // The web server waits for the rest of a file without a time limit. If a phone loses its Wi-Fi in the middle of one, the clock would
    // stand still until it is unplugged. This function also runs during that wait.
    schedule_recurrent_function_us(
        [this] {
            if (handlingRequest_ && millis() - receivedAt_ > kStalledMs) server_.client().abort();
            return true;
        },
        kStalledCheckUs);
}

void WebUi::loop() {
    handlingRequest_ = true;
    receivedAt_ = millis();
    server_.handleClient();
    server_.client().finish();
    handlingRequest_ = false;
    if (restartPending_ && millis() - restartRequestedAt_ > kRestartDelayMs) ESP.restart();
}

void WebUi::route(const char* path, HTTPMethod method, Handler handler) {
    server_.on(path, method, [this, handler] { (this->*handler)(); });
}

void WebUi::routeProtected(const char* path, HTTPMethod method, Handler handler) {
    server_.on(path, method, [this, handler] {
        if (authorized()) {
            (this->*handler)();
        } else {
            sendError(401, "Please sign in.");
        }
    });
}

// --- Access ---------------------------------------------------------------------------------

bool WebUi::authorized() {
    if (!store_.settings().configured() || connectivity_.onlyTrustedClients()) return true;

    const String token = sessionToken();
    if (!token.isEmpty()) {
        for (Session& session : sessions_) {
            if (session.token == token) {
                session.lastUsedAt = millis();
                return true;
            }
        }
    }
    // For scripts: curl -u admin:password ...
    if (!server_.hasHeader("Authorization") || server_.header("Authorization").isEmpty() || loginBlocked()) return false;
    const bool match = server_.authenticate("admin", store_.settings().adminPassword.c_str());
    recordLogin(match);
    return match;
}

void WebUi::recordLogin(bool success) {
    if (success) {
        failedLogins_ = 0;
    } else {
        if (failedLogins_ < kMaxFailedLogins) failedLogins_++;
        loginBlockedAt_ = millis();
    }
}

bool WebUi::loginBlocked() const { return failedLogins_ >= kMaxFailedLogins && millis() - loginBlockedAt_ < kLoginBlockMs; }

bool WebUi::passwordMatches(const String& candidate) {
    const String& expected = store_.settings().adminPassword;
    uint8_t difference = candidate.length() != expected.length();
    for (size_t i = 0; i < candidate.length(); i++) {
        difference |= candidate[i] ^ expected[expected.isEmpty() ? 0 : i % expected.length()];
    }
    const bool match = !expected.isEmpty() && difference == 0;
    recordLogin(match);
    return match;
}

String WebUi::sessionToken() const {
    const String cookies = server_.header("Cookie");
    const int start = cookies.indexOf(kCookie);
    if (start < 0) return "";
    const int valueStart = start + strlen(kCookie);
    const int end = cookies.indexOf(';', valueStart);
    return end < 0 ? cookies.substring(valueStart) : cookies.substring(valueStart, end);
}

void WebUi::startSession() {
    char token[33];
    for (int i = 0; i < 4; i++) snprintf(token + i * 8, 9, "%08lx", (unsigned long)ESP.random());
    const uint32_t now = millis();
    Session* slot = &sessions_[0];
    for (Session& session : sessions_) {
        if (session.token.isEmpty()) {
            slot = &session;
            break;
        }
        if (now - session.lastUsedAt > now - slot->lastUsedAt) slot = &session;
    }
    slot->token = token;
    slot->lastUsedAt = now;
    server_.sendHeader("Set-Cookie", String(kCookie) + token + "; Path=/; Max-Age=2592000; HttpOnly; SameSite=Strict");
}

void WebUi::postLogin() {
    if (loginBlocked()) return sendError(429, "Too many wrong passwords. Wait 30 seconds and try again.");
    JsonDocument body;
    if (!readBody(body)) return;
    if (!passwordMatches(body["password"].as<String>())) return sendError(401, "Wrong password.");
    startSession();
    sendOk();
}

void WebUi::postLogout() {
    const String token = sessionToken();
    for (Session& session : sessions_) {
        if (!token.isEmpty() && session.token == token) session = Session{};
    }
    server_.sendHeader("Set-Cookie", String(kCookie) + "; Path=/; Max-Age=0; HttpOnly; SameSite=Strict");
    sendOk();
}

// --- Page and captive portal ----------------------------------------------------------------

bool WebUi::redirectToPortal() {
    // Phones test for internet access by opening a known address. Sending them here instead is
    // what makes the setup page pop up.
    if (!connectivity_.isHotspotClient(server_.client().remoteIP())) return false;
    const String portal = connectivity_.hotspotIp().toString();
    if (server_.hostHeader() == portal) return false;
    server_.sendHeader("Location", "http://" + portal + "/");
    server_.sendHeader("Cache-Control", "no-store");
    server_.send(302, "text/plain", "");
    return true;
}

void WebUi::getPage() {
    if (redirectToPortal()) return;
    server_.sendHeader("Cache-Control", "no-cache");
    server_.sendHeader("X-Frame-Options", "DENY");
    server_.sendHeader("Content-Encoding", "gzip");
    server_.send_P(200, "text/html; charset=utf-8", reinterpret_cast<PGM_P>(kWebPage), sizeof(kWebPage));
}

void WebUi::handleUnknownPath() {
    if (redirectToPortal()) return;
    sendError(404, "Not found.");
}

// --- Device and network ---------------------------------------------------------------------

void WebUi::getState() {
    const Settings& settings = store_.settings();
    const bool allowed = authorized();
    JsonDocument out;
    out["mode"] = !settings.configured()    ? "setup"
                  : settings.offline        ? "offline"
                  : connectivity_.online() ? "online"
                                           : "recovery";
    out["authorized"] = allowed;
    out["hostname"] = settings.hostname;
    out["device"] = connectivity_.hotspotName();
    // Without login, so that a script can check which firmware is running.
    out["version"] = FirmwareUpdater::version();
    out["build"] = FirmwareUpdater::buildId();
    if (allowed) {
        out["ssid"] = settings.ssid;
        out["uptime"] = uint32_t(micros64() / 1000000);
        out["utcOffset"] = settings.utcOffset;
        // Moments are local time as text. They are missing while they are not known.
        if (local_clock::known()) out["time"] = local_clock::isoText(local_clock::now());
        out["clockChip"] = describe(local_clock::chip());
        out["timeSync"] = describe(local_clock::lastSync());
        if (local_clock::syncedAt()) out["syncedAt"] = local_clock::isoText(local_clock::syncedAt());
        if (local_clock::refusedTime()) out["internetTime"] = local_clock::isoText(local_clock::refusedTime());
        if (connectivity_.online()) {
            out["ip"] = WiFi.localIP().toString();
            out["rssi"] = WiFi.RSSI();
        }
    }
    sendJson(200, out);
}

void WebUi::getJoin() {
    JsonDocument out;
    out["state"] = describe(connectivity_.joinState());
    if (connectivity_.joinState() == Connectivity::Join::Failed) out["error"] = connectivity_.joinError();
    if (connectivity_.joinState() == Connectivity::Join::Connected) {
        out["ip"] = WiFi.localIP().toString();
        out["hostname"] = store_.settings().hostname;
    }
    sendJson(200, out);
}

void WebUi::postJoin() {
    if (connectivity_.joinState() == Connectivity::Join::Connecting) return sendError(409, "Already connecting.");
    JsonDocument body;
    if (!readBody(body)) return;
    const String ssid = body["ssid"] | "";
    const String password = body["password"] | "";
    const String adminPassword = body["adminPassword"] | "";
    if (ssid.isEmpty() || ssid.length() > 32) return sendError(400, "Choose a Wi-Fi network.");
    if (!password.isEmpty() && (password.length() < 8 || password.length() > 64)) {
        return sendError(400, "A Wi-Fi password has at least 8 characters.");
    }
    const bool firstSetup = !store_.settings().configured();
    if (firstSetup && !isValidPassphrase(adminPassword)) return sendError(400, kWrongAdminPassword);
    connectivity_.join(ssid, password, firstSetup ? adminPassword : String());
    sendOk();
}

void WebUi::postOffline() {
    if (connectivity_.joinState() == Connectivity::Join::Connecting) return sendError(409, "Already connecting.");
    JsonDocument body;
    if (!readBody(body)) return;
    const String adminPassword = body["adminPassword"] | "";
    const bool hasTime = !body["utc"].isNull();
    const uint32_t utc = body["utc"] | 0u;
    // Check everything first, so a request is never half applied.
    const bool firstSetup = !store_.settings().configured();
    if (firstSetup && !isValidPassphrase(adminPassword)) return sendError(400, kWrongAdminPassword);
    if (hasTime && !local_clock::canBeSet(utc)) return sendError(400, kWrongTime);
    if (!store_.saveOffline(firstSetup ? adminPassword : String())) return sendError(500, "Could not save to flash.");
    if (hasTime) local_clock::setTime(utc);
    connectivity_.restartHotspot();
    sendTime();
}

void WebUi::getNetworks() {
    JsonDocument out;
    out["scanning"] = connectivity_.scanning();
    JsonArray list = out["networks"].to<JsonArray>();
    for (const auto& network : connectivity_.networks()) {
        JsonObject item = list.add<JsonObject>();
        item["ssid"] = network.ssid;
        item["rssi"] = network.rssi;
        item["security"] = network.security;
    }
    sendJson(200, out);
}

void WebUi::postScan() {
    connectivity_.requestScan();
    sendOk();
}

void WebUi::postTime() {
    if (!store_.settings().configured()) return sendError(403, "Finish the setup first.");
    JsonDocument body;
    if (!readBody(body)) return;
    const uint32_t utc = body["utc"] | 0u;
    if (!local_clock::canBeSet(utc)) return sendError(400, kWrongTime);
    if (!local_clock::setTime(utc)) return sendError(500, "The clock chip did not take the new time.");
    sendTime();
}

void WebUi::postInternetTime() {
    if (local_clock::useRefusedTime()) return sendOk();
    if (local_clock::lastSync() == local_clock::Sync::Refused) return sendError(500, "The clock chip did not take the new time.");
    sendError(409, "There is no refused internet time any more.");
}

void WebUi::postSettings() {
    JsonDocument body;
    if (!readBody(body)) return;

    // Check everything first, so a request is never half applied.
    const bool hasHostname = body["hostname"].is<const char*>();
    const bool hasPassword = body["newPassword"].is<const char*>();
    const bool hasUtcOffset = !body["utcOffset"].isNull();
    const String hostname = body["hostname"] | "";
    const String newPassword = body["newPassword"] | "";
    const int utcOffset = body["utcOffset"] | INT_MAX;
    if (hasHostname && !isValidHostname(hostname)) {
        return sendError(400, "Use 1 to 31 lowercase letters, digits or hyphens for the device name.");
    }
    if (hasUtcOffset && !local_clock::isUtcOffset(utcOffset)) {
        return sendError(400, "The time zone goes from UTC-12 to UTC+14, in minutes and in steps of 15.");
    }
    if (hasPassword) {
        if (!isValidPassphrase(newPassword)) return sendError(400, kWrongAdminPassword);
        if (loginBlocked()) return sendError(429, "Too many wrong passwords. Wait 30 seconds and try again.");
        if (!passwordMatches(body["currentPassword"] | "")) return sendError(403, "The current password is wrong.");
    }

    if (hasHostname && hostname != store_.settings().hostname) {
        if (!store_.saveHostname(hostname)) return sendError(500, "Could not save to flash.");
        if (connectivity_.online()) connectivity_.restartMdns();
    }
    if (hasUtcOffset) {
        if (!store_.saveUtcOffset(utcOffset)) return sendError(500, "Could not save to flash.");
        local_clock::setUtcOffset(utcOffset);
    }
    if (hasPassword) {
        if (!store_.saveAdminPassword(newPassword)) return sendError(500, "Could not save to flash.");
        // Sign out every other browser, and keep this one signed in.
        sessions_.fill(Session{});
        startSession();
        // The hotspot has the same password.
        if (connectivity_.hotspotActive() && !connectivity_.online()) connectivity_.restartHotspot();
    }
    sendOk();
}

void WebUi::postFactoryReset() {
    store_.factoryReset();
    restartSoon();
    sendOk();
}

// Leaves time to send the reply.
void WebUi::restartSoon() {
    restartPending_ = true;
    restartRequestedAt_ = millis();
}

// --- Firmware update ------------------------------------------------------------------------

void WebUi::receiveUpdate() {
    HTTPUpload& upload = server_.upload();
    receivedAt_ = millis();
    switch (upload.status) {
        case UPLOAD_FILE_START:
            // The setup hotspot is open to everyone nearby, so there are no updates before the setup is done.
            // A refused file is still read to the end, because a browser only shows the reply after sending everything.
            updateStarted_ = store_.settings().configured() && authorized();
            if (updateStarted_) updater_.start(upload.contentLength);
            break;
        case UPLOAD_FILE_WRITE:
            if (!updateStarted_) break;
            updater_.write(upload.buf, upload.currentSize);
            if (!updater_.error()) display_.showUpdate(upload.totalSize * 100 / upload.contentLength);
            break;
        case UPLOAD_FILE_ABORTED:
            if (updateStarted_) updater_.cancel();
            updateStarted_ = false;
            break;
        case UPLOAD_FILE_END:
            break;
    }
}

void WebUi::postUpdate() {
    if (!store_.settings().configured()) return sendError(403, "Finish the setup first.");
    if (!authorized()) return sendError(401, "Please sign in.");
    if (!updateStarted_) return sendError(400, "No firmware file arrived.");
    updateStarted_ = false;
    if (!updater_.finish()) return sendError(400, updater_.error());
    restartSoon();
    sendOk();
}

// --- Brightness -----------------------------------------------------------------------------

void WebUi::getBrightness() {
    JsonDocument out;
    brightness::write(out.to<JsonObject>(), store_.settings().brightness);
    out["now"] = lighting_.night() ? "night" : "day";
    if (local_clock::known()) out["time"] = local_clock::isoText(local_clock::now());
    sendJson(200, out);
}

void WebUi::postBrightness() {
    if (!store_.settings().configured()) return sendError(403, "Finish the setup first.");
    JsonDocument body;
    if (!readBody(body)) return;
    brightness::Plan plan = store_.settings().brightness;
    if (!brightness::read(body.as<JsonVariantConst>(), plan)) return sendError(400, kWrongBrightness);
    if (!store_.saveBrightness(plan)) return sendError(500, "Could not save to flash.");
    sendOk();
}

void WebUi::postPreview() {
    JsonDocument body;
    if (!readBody(body)) return;
    brightness::Level level = lighting_.level();
    if (!brightness::read(body.as<JsonVariantConst>(), level)) return sendError(400, kWrongBrightness);
    lighting_.preview(level);
    sendOk();
}

// --- LED strip ------------------------------------------------------------------------------

void WebUi::getStrip() {
    JsonDocument out;
    led_effects::write(out.to<JsonObject>(), store_.settings().strip);
    sendJson(200, out);
}

void WebUi::postStrip() {
    if (!store_.settings().configured()) return sendError(403, "Finish the setup first.");
    JsonDocument body;
    if (!readBody(body)) return;
    led_effects::Look look = store_.settings().strip;
    if (!led_effects::read(body.as<JsonVariantConst>(), look)) return sendError(400, kWrongStrip);
    if (!store_.saveStrip(look)) return sendError(500, "Could not save to flash.");
    sendOk();
}

void WebUi::postStripPreview() {
    JsonDocument body;
    if (!readBody(body)) return;
    led_effects::Look look = lighting_.look();
    if (!led_effects::read(body.as<JsonVariantConst>(), look)) return sendError(400, kWrongStrip);
    lighting_.preview(look);
    sendOk();
}

// --- Helpers --------------------------------------------------------------------------------

bool WebUi::readBody(JsonDocument& body) {
    if (server_.hasArg("plain") && !deserializeJson(body, server_.arg("plain")) && body.is<JsonObject>()) return true;
    sendError(400, "Expected a JSON object.");
    return false;
}

void WebUi::sendJson(int code, const JsonDocument& body) {
    String text;
    serializeJson(body, text);
    server_.sendHeader("Cache-Control", "no-store");
    server_.send(code, "application/json", text);
}

void WebUi::sendTime() {
    JsonDocument out;
    if (local_clock::known()) out["time"] = local_clock::isoText(local_clock::now());
    out["kept"] = local_clock::chip() == local_clock::Chip::Working;
    sendJson(200, out);
}

void WebUi::sendOk() {
    JsonDocument out;
    out["ok"] = true;
    sendJson(200, out);
}

void WebUi::sendError(int code, const String& message) {
    JsonDocument out;
    out["error"] = message;
    sendJson(code, out);
}

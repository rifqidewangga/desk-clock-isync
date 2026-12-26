#include "http_request.h"

namespace http_request {

namespace {

constexpr std::string_view kLineEnd = "\r\n";
constexpr std::string_view kHeadersEnd = "\r\n\r\n";

char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }

bool sameName(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++) {
        if (lower(a[i]) != lower(b[i])) return false;
    }
    return true;
}

bool startsWith(std::string_view text, std::string_view start) { return text.substr(0, start.size()) == start; }

// The web server reads the body of these methods only.
bool hasBody(std::string_view request) {
    for (const std::string_view method : {"POST ", "PUT ", "PATCH ", "DELETE "}) {
        if (startsWith(request, method)) return true;
    }
    return false;
}

// Stops counting above `most`, so a huge number cannot overflow.
size_t readNumber(std::string_view text, size_t most) {
    size_t number = 0;
    for (const char c : text) {
        if (c < '0' || c > '9' || number > most) break;
        number = number * 10 + size_t(c - '0');
    }
    return number;
}

}  // namespace

Progress check(std::string_view received, size_t most) {
    Progress progress;
    const size_t end = received.find(kHeadersEnd);
    if (end == std::string_view::npos) {
        if (received.size() >= most) progress.state = State::TooBig;
        return progress;
    }
    progress.headers = progress.length = end + kHeadersEnd.size();
    progress.state = State::Complete;
    if (!hasBody(received)) return progress;

    size_t bodyLength = 0;
    size_t lineEnd = received.find(kLineEnd);
    while (lineEnd < end) {
        const size_t start = lineEnd + kLineEnd.size();
        lineEnd = received.find(kLineEnd, start);
        const std::string_view line = received.substr(start, lineEnd - start);
        const size_t colon = line.find(':');
        if (colon == std::string_view::npos) break;  // the web server stops reading here too
        std::string_view value = line.substr(colon + 1);
        while (!value.empty() && value[0] == ' ') value.remove_prefix(1);
        if (sameName(line.substr(0, colon), "Content-Length")) bodyLength = readNumber(value, most);
        if (sameName(line.substr(0, colon), "Content-Type") && startsWith(value, "multipart/")) {
            progress.state = State::FileFollows;
        }
    }
    if (progress.state == State::FileFollows) return progress;
    progress.length += bodyLength;
    if (progress.length > most) progress.state = State::TooBig;
    else if (received.size() < progress.length) progress.state = State::Incomplete;
    return progress;
}

}  // namespace http_request

#pragma once

#include <cstddef>
#include <string_view>

// Tells whether an HTTP request has arrived completely. No Arduino code, so it can be tested on a PC.
namespace http_request {

enum class State {
    Incomplete,
    Complete,
    FileFollows,  // the headers are complete, and a form with a file comes after them
    TooBig,
};

struct Progress {
    State state = State::Incomplete;
    size_t headers = 0;  // their length, with the empty line at the end. 0 until they are complete
    size_t length = 0;   // of the headers and the body. For a file, only of the headers
};

// `received` is everything that has arrived so far, and `most` the longest request that is accepted.
Progress check(std::string_view received, size_t most);

}  // namespace http_request

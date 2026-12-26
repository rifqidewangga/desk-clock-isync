#pragma once

#include <cstdint>

// Decides whether the internet may correct the clock chip. No Arduino code, so it can be tested on a PC.
namespace time_check {

// The clock chip is the main clock and the internet can be wrong, so a big difference is not accepted.
constexpr uint32_t kMaxCorrectionSeconds = 300;
constexpr uint32_t kIgnoredDifferenceSeconds = 5;

enum class Verdict {
    Empty,    // the server did not give a time
    Close,    // the clock chip is right
    Correct,  // set the clock chip
    Refused,  // the difference is too big
};

// Both times are UTC, in seconds since 1970. `chip` does not matter if the chip has lost its time or is missing.
Verdict judge(bool chipUsable, uint32_t chip, uint32_t internet);

}  // namespace time_check

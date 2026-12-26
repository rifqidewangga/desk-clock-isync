#include "time_check.h"

namespace time_check {

namespace {
constexpr uint32_t kOldest = 1735689600;  // 2025-01-01
// A server that refuses to answer sends zeros. They stand for 1900, but look like this moment: 2036-02-07 06:28:16.
constexpr uint32_t kZeroTimestamp = 2085978496;
constexpr uint32_t kZeroTimestampMargin = 60;
}  // namespace

Verdict judge(bool chipUsable, uint32_t chip, uint32_t internet) {
    if (internet < kOldest || internet - kZeroTimestamp < kZeroTimestampMargin) return Verdict::Empty;
    if (!chipUsable) return Verdict::Correct;
    const uint32_t difference = chip > internet ? chip - internet : internet - chip;
    if (difference < kIgnoredDifferenceSeconds) return Verdict::Close;
    return difference < kMaxCorrectionSeconds ? Verdict::Correct : Verdict::Refused;
}

}  // namespace time_check

#pragma once

#include <Arduino.h>

// The time. It comes from the clock chip (DS3231), which has a battery, and the internet corrects that chip every hour. Without internet,
// the user can set it.
// Nothing here waits for the internet.
namespace local_clock {

constexpr bool isUtcOffset(int minutes) { return minutes >= -12 * 60 && minutes <= 14 * 60 && minutes % 15 == 0; }

// Times that can be set by hand. The clock chip only has two digits for the year.
constexpr bool canBeSet(uint32_t utc) { return utc >= 1767225600 && utc < 4102444800; }  // 2026 to 2099

enum class Chip : uint8_t {
    NotFound,
    NotSet,  // it lost power, so its time cannot be used until the internet or the user has set it
    Working,
};

enum class Sync : uint8_t {
    None,  // no answer from the internet since the start
    Done,
    Refused,  // the internet time was too different, see lib/time_check
};

void begin();
void loop();

// The time zone, in minutes ahead of UTC. Can be changed at any time.
void setUtcOffset(int minutes);

// For the user, where there is no internet. Returns false if the clock chip works but did not take the time. If chip() is not Working after
// this, the time is lost at the next restart.
bool setTime(uint32_t utc);

// Without a working chip, the time is only known once the internet or the user has given it.
bool known();
// Seconds since 1970, local time. Only useful if known().
uint32_t now();
String isoText(uint32_t seconds);  // "2026-12-26T18:00:00"

Chip chip();
Sync lastSync();
// When the internet last confirmed or corrected the time, in local time, or 0 if it has not since the start.
uint32_t syncedAt();

// The internet time that was refused, in local time, or 0 if there is none.
uint32_t refusedTime();
// For the user, who can see which time is right: sets the clock to the refused time. If this returns false and lastSync() is still
// Refused, the clock chip did not take the new time. Otherwise there was no refused time any more.
bool useRefusedTime();

}  // namespace local_clock

#include "local_clock.h"

#include <RTClib.h>
#include <Wire.h>
#include <coredecls.h>
#include <sys/time.h>
#include <time.h>

#include "time_check.h"

namespace local_clock {

namespace {

constexpr uint8_t kChipAddress = 0x68;
constexpr uint32_t kReadMs = 250;
// The chip always holds UTC+7, whatever time zone the user has chosen, because the clocks that are in use were set like that.
constexpr int32_t kChipOffsetSeconds = 7 * 3600;

RTC_DS3231 rtc;
Chip chipState = Chip::NotFound;
uint32_t chipUtc = 0;
uint32_t readAt = 0;

bool syncArrived = false;
bool internetTimeHeld = false;  // the system clock runs on the last answer from the internet, also if it was refused
bool systemTimeUsable = false;  // the system clock can replace the chip
Sync syncState = Sync::None;
uint32_t syncedAtUtc = 0;
int32_t offsetSeconds = 0;

uint32_t utcNow() { return chipState == Chip::Working ? chipUtc : uint32_t(time(nullptr)); }

bool chipAnswers() {
    for (int attempt = 0; attempt < 2; attempt++) {
        Wire.beginTransmission(kChipAddress);
        if (Wire.endTransmission() == 0) return true;
        // If a restart interrupts the chip while it sends, it keeps holding the data wire, and nobody can use it any more.
        // This lets it finish.
        Wire.status();
    }
    return false;
}

void readChip() {
    readAt = millis();
    const Chip before = chipState;
    // RTClib does not report a failed read, and then returns a random time.
    if (!chipAnswers()) {
        chipState = Chip::NotFound;
    } else {
        const DateTime time = rtc.now();
        chipState = !rtc.lostPower() && time.isValid() ? Chip::Working : Chip::NotSet;
        if (chipState == Chip::Working) chipUtc = time.unixtime() - kChipOffsetSeconds;
    }
    if (chipState == before) return;
    Serial.println(chipState == Chip::Working  ? "Clock chip works"
                   : chipState == Chip::NotSet ? "Clock chip has lost its time. Waiting for the internet"
                                               : "Error: No answer from the clock chip");
}

void setChip(uint32_t utc) {
    if (chipState == Chip::NotFound) return;
    rtc.adjust(DateTime(utc + kChipOffsetSeconds));  // also clears the "lost power" flag
    readChip();
}

void finishSync(const char* result) {
    systemTimeUsable = true;
    syncState = Sync::Done;
    syncedAtUtc = utcNow();
    Serial.printf("Internet time %s: %s\n", result, isoText(now()).c_str());
}

void useInternetTime() {
    const uint32_t utc = uint32_t(time(nullptr));
    readChip();
    const auto verdict = time_check::judge(chipState == Chip::Working, chipUtc, utc);
    internetTimeHeld = verdict != time_check::Verdict::Empty;
    switch (verdict) {
        case time_check::Verdict::Empty:
            Serial.println("Error: The time server did not give a time");
            // This answer has replaced the refused time in the system clock, so useRefusedTime() must not use it.
            if (syncState == Sync::Refused) syncState = Sync::None;
            return;
        case time_check::Verdict::Refused:
            syncState = Sync::Refused;
            Serial.printf("Error: Internet time refused, the clock chip is %d seconds ahead of it\n", int(chipUtc - utc));
            return;
        case time_check::Verdict::Correct:
            setChip(utc);
            finishSync("used");
            return;
        case time_check::Verdict::Close:
            finishSync("agrees");
            return;
    }
}

}  // namespace

void begin() {
    rtc.begin();
    readChip();
    if (chipState == Chip::NotFound) Serial.println("Error: No clock chip found. Check its wires");

    // Called from the main loop, but possibly in the middle of something else. So only remember it here.
    settimeofday_cb([](bool fromInternet) {
        if (fromInternet) syncArrived = true;
    });
    // Does not wait for the answer. It is asked again every hour, and more often until the first one arrives.
    // Not pool.ntp.org: its answers were empty on this network.
    configTime(0, 0, "time.google.com", "time.cloudflare.com");
}

void loop() {
    if (syncArrived) {
        syncArrived = false;
        useInternetTime();
    } else if (millis() - readAt >= kReadMs) {
        readChip();
    }
}

void setUtcOffset(int minutes) { offsetSeconds = minutes * 60; }

bool setTime(uint32_t utc) {
    readChip();
    setChip(utc);
    if (chipState == Chip::Working) {
        if (utcNow() - utc > 2) {
            Serial.println("Error: The clock chip did not take the new time");
            return false;
        }
        Serial.printf("Time set by the user: %s\n", isoText(now()).c_str());
        if (!internetTimeHeld) return true;
        // Shows a mistake at once. But it does not correct the chip: without Wi-Fi, the system clock may have drifted for weeks.
        if (time_check::judge(true, utc, uint32_t(time(nullptr))) == time_check::Verdict::Refused) {
            syncState = Sync::Refused;
        } else if (syncState == Sync::Refused) {
            finishSync("agrees");
        }
        return true;
    }
    const timeval value = {time_t(utc), 0};
    settimeofday(&value, nullptr);
    internetTimeHeld = false;
    systemTimeUsable = true;
    if (syncState == Sync::Refused) syncState = Sync::None;
    Serial.printf("Time set by the user, without a clock chip: %s\n", isoText(now()).c_str());
    return true;
}

bool known() { return chipState == Chip::Working || systemTimeUsable; }

uint32_t now() { return utcNow() + offsetSeconds; }

String isoText(uint32_t seconds) {
    const time_t value = seconds;
    struct tm parts;
    gmtime_r(&value, &parts);
    char text[24];
    strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%S", &parts);
    return text;
}

Chip chip() { return chipState; }
Sync lastSync() { return syncState; }
uint32_t syncedAt() { return syncedAtUtc ? syncedAtUtc + offsetSeconds : 0; }

// The system clock holds the last answer of the internet and keeps counting, also if that answer was refused.
uint32_t refusedTime() { return syncState == Sync::Refused ? uint32_t(time(nullptr)) + offsetSeconds : 0; }

bool useRefusedTime() {
    loop();  // an answer that has just arrived replaces the refused one
    if (syncState != Sync::Refused) return false;
    const uint32_t wanted = uint32_t(time(nullptr));
    readChip();
    setChip(wanted);
    if (utcNow() - wanted > 2) {
        Serial.println("Error: The clock chip did not take the new time");
        return false;
    }
    finishSync("used, as the user asked");
    return true;
}

}  // namespace local_clock

#include "local_clock.h"

#include <RTClib.h>
#include <Wire.h>
#include <coredecls.h>
#include <time.h>

#include "time_check.h"

namespace local_clock {

namespace {

constexpr uint8_t kChipAddress = 0x68;
constexpr uint32_t kReadMs = 250;

RTC_DS3231 rtc;
Chip chipState = Chip::NotFound;
uint32_t chipTime = 0;  // local time, because the chip has always been set to local time
uint32_t readAt = 0;

bool syncArrived = false;
bool internetTimeUsable = false;
Sync syncState = Sync::None;
uint32_t syncedAtSeconds = 0;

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
        if (chipState == Chip::Working) chipTime = time.unixtime();
    }
    if (chipState == before) return;
    Serial.println(chipState == Chip::Working  ? "Clock chip works"
                   : chipState == Chip::NotSet ? "Clock chip has lost its time. Waiting for the internet"
                                               : "Error: No answer from the clock chip");
}

void setChip(uint32_t utc) {
    if (chipState == Chip::NotFound) return;
    rtc.adjust(DateTime(utc + kUtcOffsetSeconds));  // also clears the "lost power" flag
    readChip();
}

void finishSync(const char* result) {
    internetTimeUsable = true;
    syncState = Sync::Done;
    syncedAtSeconds = now();
    Serial.printf("Internet time %s: %s\n", result, isoText(now()).c_str());
}

void useInternetTime() {
    const uint32_t utc = uint32_t(time(nullptr));
    readChip();
    const auto verdict = time_check::judge(chipState == Chip::Working, chipTime - kUtcOffsetSeconds, utc);
    switch (verdict) {
        case time_check::Verdict::Empty:
            Serial.println("Error: The time server did not give a time");
            // This answer has replaced the refused time in the system clock, so useRefusedTime() must not use it.
            if (syncState == Sync::Refused) syncState = Sync::None;
            return;
        case time_check::Verdict::Refused:
            syncState = Sync::Refused;
            Serial.printf("Error: Internet time refused, the clock chip is %d seconds ahead of it\n",
                          int(chipTime - kUtcOffsetSeconds - utc));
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

bool known() { return chipState == Chip::Working || internetTimeUsable; }

uint32_t now() { return chipState == Chip::Working ? chipTime : uint32_t(time(nullptr)) + kUtcOffsetSeconds; }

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
uint32_t syncedAt() { return syncedAtSeconds; }

// The system clock holds the last answer of the internet and keeps counting, also if that answer was refused.
uint32_t refusedTime() { return syncState == Sync::Refused ? uint32_t(time(nullptr)) + kUtcOffsetSeconds : 0; }

bool useRefusedTime() {
    loop();  // an answer that has just arrived replaces the refused one
    const uint32_t wanted = refusedTime();
    if (!wanted) return false;
    readChip();
    setChip(wanted - kUtcOffsetSeconds);
    if (now() - wanted > 2) {
        Serial.println("Error: The clock chip did not take the new time");
        return false;
    }
    finishSync("used, as the user asked");
    return true;
}

}  // namespace local_clock

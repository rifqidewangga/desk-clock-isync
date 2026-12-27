#include "firmware_updater.h"

#include <Updater.h>

#include "build_info.h"

// The version number of this firmware. Raise it for every release.
#define FW_VERSION "1.6.0"

namespace {

// firmware_image and web/index.html look for this text in firmware files: keep the three in step.
const char kLabel[] = "@DESKCLOCK-FW|" FW_VERSION "|" FW_BUILD "|";

constexpr const char* kNotOurs = "This is not a Desk Clock firmware file. Choose the file named firmware.bin.";
constexpr const char* kDamaged = "The file is damaged or incomplete. Build or download it again.";
constexpr const char* kTooBig = "The file is too big for this device.";
constexpr const char* kFlashError = "Could not write to flash. Try again.";

String labelPart(int index) {
    const char* start = kLabel;
    while (index-- > 0) start = strchr(start, '|') + 1;
    String part = start;
    return part.substring(0, part.indexOf('|'));
}

}  // namespace

String FirmwareUpdater::version() { return labelPart(1); }
String FirmwareUpdater::buildId() { return labelPart(2); }

void FirmwareUpdater::start(size_t maxSize) {
    cancel();
    error_ = nullptr;
    checker_ = firmware_image::Checker{};
    if (!Update.begin(maxSize)) fail(Update.getError() == UPDATE_ERROR_SPACE ? kTooBig : kFlashError);
}

void FirmwareUpdater::write(uint8_t* data, size_t length) {
    if (error_) return;
    checker_.add(data, length);
    if (Update.write(data, length) != length) fail(kFlashError);
}

bool FirmwareUpdater::finish() {
    if (error_) return false;
    switch (checker_.result()) {
        case firmware_image::Check::Ok: break;
        case firmware_image::Check::NotOurs: fail(kNotOurs); return false;
        case firmware_image::Check::Damaged: fail(kDamaged); return false;
    }
    if (!Update.end(true)) {
        fail(kFlashError);
        return false;
    }
    Serial.println("New version received. It is installed during the restart");
    return true;
}

void FirmwareUpdater::cancel() {
    // The announced size is always larger than the file, so this never counts as complete.
    if (Update.isRunning()) Update.end(false);
}

void FirmwareUpdater::fail(const char* error) {
    cancel();
    error_ = error;
    Serial.printf("Error: Update refused: %s\n", error);
}

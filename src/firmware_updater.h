#pragma once

#include <Arduino.h>

#include "firmware_image.h"

// Installs new firmware over the network.
//
// The file goes into unused flash and is checked there. Only a complete and undamaged one replaces the running
// version, during the next start. The ESP8266 keeps no copy of the old version to go back to.
class FirmwareUpdater {
public:
    static String version();
    static String buildId();  // differs whenever the source code differs, even with the same version number

    // One upload: start, write for every piece, then finish. Errors are kept until the next start.
    void start(size_t maxSize);
    void write(uint8_t* data, size_t length);
    bool finish();
    void cancel();
    const char* error() const { return error_; }

private:
    void fail(const char* error);

    const char* error_ = nullptr;
    firmware_image::Checker checker_;
};

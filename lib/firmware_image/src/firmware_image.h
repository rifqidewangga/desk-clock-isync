#pragma once

#include <cstddef>
#include <cstdint>

// Checks firmware files for this device. No Arduino code, so it can be tested on a PC.
//
// The ESP8266 cannot go back to the previous version after an update, so a wrong or damaged file must be found
// before it is installed. Every file contains a label, "@DESKCLOCK-FW|version|build|", which web/index.html
// reads too, and the length and checksum that the ESP8266 build tools put at a fixed place.
namespace firmware_image {

constexpr const char* kLabelStart = "@DESKCLOCK-FW|";

enum class Check { Ok, NotOurs, Damaged };

class Checker {
public:
    // Call for every piece of the file, in order.
    void add(const uint8_t* data, size_t length);
    // After the last piece.
    Check result() const;

private:
    uint32_t offset_ = 0;
    uint32_t crc_ = 0xFFFFFFFF;
    uint32_t expectedLength_ = 0;
    uint32_t expectedCrc_ = 0;
    size_t labelMatched_ = 0;
    bool startsRight_ = false;
};

}  // namespace firmware_image

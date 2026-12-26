#include "firmware_image.h"

#include <cstring>

namespace firmware_image {

namespace {
constexpr uint8_t kImageMagic = 0xE9;
// elf2bin.py writes them here, and calculates the checksum with zeros in their place.
constexpr uint32_t kLengthOffset = 4096 + 16;
constexpr uint32_t kCrcOffset = kLengthOffset + 4;
constexpr uint32_t kCrcPolynomial = 0x04C11DB7;
}  // namespace

void Checker::add(const uint8_t* data, size_t length) {
    const size_t labelLength = strlen(kLabelStart);
    for (size_t i = 0; i < length; i++, offset_++) {
        uint8_t byte = data[i];
        if (offset_ == 0) startsRight_ = byte == kImageMagic;

        // Starting over like this is only right because the first character is not repeated in the label.
        if (labelMatched_ < labelLength) {
            if (byte == uint8_t(kLabelStart[labelMatched_])) labelMatched_++;
            else labelMatched_ = byte == uint8_t(kLabelStart[0]) ? 1 : 0;
        }

        if (offset_ >= kLengthOffset && offset_ < kCrcOffset + 4) {
            uint32_t& target = offset_ < kCrcOffset ? expectedLength_ : expectedCrc_;
            target |= uint32_t(byte) << (offset_ % 4 * 8);
            byte = 0;
        }
        crc_ ^= uint32_t(byte) << 24;
        for (int bit = 0; bit < 8; bit++) crc_ = crc_ & 0x80000000 ? crc_ << 1 ^ kCrcPolynomial : crc_ << 1;
    }
}

Check Checker::result() const {
    if (!startsRight_) return Check::NotOurs;
    if (offset_ == expectedLength_ && crc_ == expectedCrc_) {
        return labelMatched_ == strlen(kLabelStart) ? Check::Ok : Check::NotOurs;
    }
    // Only a file that is recognisably ours can be called damaged.
    return labelMatched_ == strlen(kLabelStart) ? Check::Damaged : Check::NotOurs;
}

}  // namespace firmware_image

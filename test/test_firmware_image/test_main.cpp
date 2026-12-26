#include <firmware_image.h>
#include <unity.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace firmware_image;
using File = std::vector<uint8_t>;

void setUp() {}
void tearDown() {}

namespace {

void put32(File& file, size_t offset, uint32_t value) {
    for (int i = 0; i < 4; i++) file[offset + i] = uint8_t(value >> (i * 8));
}

// Does what elf2bin.py does, written differently from the code under test.
void sign(File& file) {
    put32(file, 4112, 0);
    put32(file, 4116, 0);
    uint32_t crc = 0xFFFFFFFF;
    for (const uint8_t byte : file) {
        for (int bit = 7; bit >= 0; bit--) {
            const bool flip = (crc >> 31) != ((byte >> bit) & 1u);
            crc = (crc << 1) ^ (flip ? 0x04C11DB7 : 0);
        }
    }
    put32(file, 4112, uint32_t(file.size()));
    put32(file, 4116, crc);
}

File makeFile(const std::string& label = "@DESKCLOCK-FW|1.2.3|0123456789ab|") {
    File file(20000);
    for (size_t i = 0; i < file.size(); i++) file[i] = uint8_t(i * 7 + i / 256);
    file[0] = 0xE9;
    std::copy(label.begin(), label.end(), file.begin() + 9001);
    sign(file);
    return file;
}

Check check(const File& file, size_t piece = 2048) {
    Checker checker;
    for (size_t i = 0; i < file.size(); i += piece) checker.add(&file[i], std::min(piece, file.size() - i));
    return checker.result();
}

}  // namespace

void test_our_file_is_accepted_in_pieces_of_any_size() {
    for (const size_t piece : {1, 3, 1460, 2048, 100000}) TEST_ASSERT_TRUE(check(makeFile(), piece) == Check::Ok);
}

void test_the_label_is_found_after_a_false_start() {
    TEST_ASSERT_TRUE(check(makeFile("@DESK@@DESKCLOCK-FW|1.2.3|0123456789ab|")) == Check::Ok);
}

void test_other_files_are_refused() {
    TEST_ASSERT_TRUE(check(makeFile("@SOMETHING-ELSE|1.2.3|")) == Check::NotOurs);
    TEST_ASSERT_TRUE(check({}) == Check::NotOurs);
    TEST_ASSERT_TRUE(check({0xE9}) == Check::NotOurs);
    File page = makeFile();
    page[0] = '<';
    TEST_ASSERT_TRUE(check(page) == Check::NotOurs);
}

void test_damage_is_found_anywhere() {
    for (const size_t offset : {1, 4111, 4112, 4116, 4120, 12345, 19999}) {
        File file = makeFile();
        file[offset] ^= 0x10;
        TEST_ASSERT_TRUE(check(file) == Check::Damaged);
    }
    File cut = makeFile();
    cut.resize(cut.size() - 1);
    TEST_ASSERT_TRUE(check(cut) == Check::Damaged);
    File longer = makeFile();
    longer.push_back(0);
    TEST_ASSERT_TRUE(check(longer) == Check::Damaged);
}

void test_the_real_firmware_is_accepted() {
    FILE* source = fopen(".pio/build/nodemcuv2/firmware.bin", "rb");
    if (!source) TEST_IGNORE_MESSAGE("run \"pio run\" first");
    File file(2000000);
    file.resize(fread(file.data(), 1, file.size(), source));
    fclose(source);
    TEST_ASSERT_TRUE(check(file) == Check::Ok);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_our_file_is_accepted_in_pieces_of_any_size);
    RUN_TEST(test_the_label_is_found_after_a_false_start);
    RUN_TEST(test_other_files_are_refused);
    RUN_TEST(test_damage_is_found_anywhere);
    RUN_TEST(test_the_real_firmware_is_accepted);
    return UNITY_END();
}

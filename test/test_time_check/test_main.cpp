#include <time_check.h>
#include <unity.h>

#include <initializer_list>

using namespace time_check;

void setUp() {}
void tearDown() {}

namespace {
constexpr uint32_t kNow = 1798243200;  // 2026-12-26 00:00 UTC
constexpr uint32_t kZeroAnswer = 2085978496;
}  // namespace

void test_small_differences_are_left_alone() {
    for (const int offset : {-4, 0, 4}) TEST_ASSERT_TRUE(judge(true, kNow + offset, kNow) == Verdict::Close);
}

void test_drift_is_corrected() {
    for (const int offset : {-299, -5, 5, 299}) TEST_ASSERT_TRUE(judge(true, kNow + offset, kNow) == Verdict::Correct);
}

void test_big_differences_are_refused() {
    for (const int offset : {-3600, -300, 300, 3600}) TEST_ASSERT_TRUE(judge(true, kNow + offset, kNow) == Verdict::Refused);
}

void test_a_chip_that_lost_its_time_is_always_set() {
    TEST_ASSERT_TRUE(judge(false, 946684800, kNow) == Verdict::Correct);  // 2000-01-01, how the chip starts
    TEST_ASSERT_TRUE(judge(false, kNow, kNow) == Verdict::Correct);
}

void test_an_answer_without_a_time_is_never_used() {
    for (const bool usable : {true, false}) {
        for (const uint32_t answer : {uint32_t(0), uint32_t(1000), kZeroAnswer, kZeroAnswer + 59}) {
            TEST_ASSERT_TRUE(judge(usable, kNow, answer) == Verdict::Empty);
        }
    }
    TEST_ASSERT_TRUE(judge(false, 0, kZeroAnswer - 1) == Verdict::Correct);
    TEST_ASSERT_TRUE(judge(false, 0, kZeroAnswer + 60) == Verdict::Correct);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_small_differences_are_left_alone);
    RUN_TEST(test_drift_is_corrected);
    RUN_TEST(test_big_differences_are_refused);
    RUN_TEST(test_a_chip_that_lost_its_time_is_always_set);
    RUN_TEST(test_an_answer_without_a_time_is_never_used);
    return UNITY_END();
}

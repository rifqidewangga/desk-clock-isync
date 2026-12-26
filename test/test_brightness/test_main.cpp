#include <brightness.h>
#include <unity.h>

#include <initializer_list>

using namespace brightness;

void setUp() {}
void tearDown() {}

void test_night_goes_past_midnight() {
    const Plan plan;  // 18:00 to 06:00
    for (int hour = 0; hour < 24; hour++) TEST_ASSERT_EQUAL(hour >= 18 || hour < 6, isNight(plan, hour));
}

void test_night_within_one_day() {
    Plan plan;
    plan.nightFrom = 1;
    plan.nightTo = 5;
    for (int hour = 0; hour < 24; hour++) TEST_ASSERT_EQUAL(hour >= 1 && hour < 5, isNight(plan, hour));
}

void test_the_same_hour_twice_means_no_night() {
    for (const uint8_t same : {0, 6, 23}) {
        Plan plan;
        plan.nightFrom = plan.nightTo = same;
        for (int hour = 0; hour < 24; hour++) TEST_ASSERT_FALSE(isNight(plan, hour));
    }
}

void test_strip_power_covers_the_whole_range() {
    TEST_ASSERT_EQUAL(0, stripPower(0));
    TEST_ASSERT_EQUAL(1, stripPower(1));  // on, however dim
    TEST_ASSERT_EQUAL(63, stripPower(50));
    TEST_ASSERT_EQUAL(255, stripPower(100));
    for (int percent = 1; percent <= 100; percent++) TEST_ASSERT_TRUE(stripPower(percent) >= stripPower(percent - 1));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_night_goes_past_midnight);
    RUN_TEST(test_night_within_one_day);
    RUN_TEST(test_the_same_hour_twice_means_no_night);
    RUN_TEST(test_strip_power_covers_the_whole_range);
    return UNITY_END();
}

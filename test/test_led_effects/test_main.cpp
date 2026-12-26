#include <led_effects.h>
#include <unity.h>

#include <algorithm>
#include <initializer_list>

using namespace led_effects;

void setUp() {}
void tearDown() {}

namespace {

constexpr uint32_t kColors[] = {kWarmWhite, 0xFFFFFF, 0xFF0000, 0xFF7A00, 0xFFD500, 0x00FF00, 0x00E5FF, 0x0000FF, 0x8000FF, 0xFF0090};

Look makeLook(Effect effect, uint32_t color = kWarmWhite, uint8_t speed = 5) {
    Look look;
    look.effect = effect;
    look.color = color;
    look.speed = speed;
    return look;
}

int sum(const Frame& frame) {
    int total = 0;
    for (const Color& color : frame) total += color.red + color.green + color.blue;
    return total;
}

}  // namespace

void test_warm_white_is_the_default_and_full_at_100() {
    for (const Color& color : render(Look{}, 100, 12345)) TEST_ASSERT_TRUE(color == (Color{255, 103, 15}));
}

void test_0_percent_is_off() {
    for (int effect = 0; effect < kEffects; effect++) TEST_ASSERT_EQUAL(0, sum(render(makeLook(Effect(effect)), 0, 777)));
}

// Dim light has too few steps for the exact color, but it must not turn into another one. It once did: warm white became red.
void test_a_color_stays_the_same_at_every_brightness() {
    for (const uint32_t wanted : kColors) {
        const Color full = render(makeLook(Effect::Steady, wanted), 100, 0)[0];
        const int strongest = std::max({full.red, full.green, full.blue});
        for (int percent = 1; percent <= 100; percent++) {
            const Color color = render(makeLook(Effect::Steady, wanted), percent, 0)[0];
            const int peak = std::max({color.red, color.green, color.blue});
            TEST_ASSERT_TRUE(peak > 0);
            TEST_ASSERT_INT_WITHIN(17, full.red * 100 / strongest, color.red * 100 / peak);
            TEST_ASSERT_INT_WITHIN(17, full.green * 100 / strongest, color.green * 100 / peak);
            TEST_ASSERT_INT_WITHIN(17, full.blue * 100 / strongest, color.blue * 100 / peak);
        }
    }
}

void test_more_percent_is_never_dimmer() {
    for (const uint32_t color : kColors) {
        for (int percent = 1; percent <= 100; percent++) {
            const Look look = makeLook(Effect::Steady, color);
            TEST_ASSERT_TRUE(sum(render(look, percent, 0)) >= sum(render(look, percent - 1, 0)));
        }
    }
}

void test_no_color_or_effect_needs_more_power_than_warm_white() {
    const int allowed = sum(render(Look{}, 100, 0)) + kLeds * 3 / 2;  // rounding
    for (int effect = 0; effect < kEffects; effect++) {
        for (const uint32_t color : kColors) {
            for (uint32_t ms = 0; ms < 40000; ms += 130) {
                TEST_ASSERT_LESS_OR_EQUAL(allowed, sum(render(makeLook(Effect(effect), color), 100, ms)));
            }
        }
    }
}

void test_only_steady_stands_still() {
    for (int effect = 0; effect < kEffects; effect++) {
        const Look look = makeLook(Effect(effect));
        bool moved = false;
        for (uint32_t ms = 0; ms < 10000; ms += 20) moved |= render(look, 60, ms) != render(look, 60, ms + 20);
        TEST_ASSERT_EQUAL(look.effect != Effect::Steady, moved);
    }
}

// Changes from one frame to the next (20 ms) must look smooth, also at the highest speed. Only a new spark may be sudden.
void test_effects_do_not_flash() {
    for (const Effect effect : {Effect::Breathe, Effect::Cycle, Effect::Rainbow, Effect::Scanner, Effect::Candle}) {
        const Look look = makeLook(effect, 0xFF0000, kFastest);
        for (uint32_t ms = 0; ms < 20000; ms += 20) {
            const Frame now = render(look, 100, ms), next = render(look, 100, ms + 20);
            for (int led = 0; led < kLeds; led++) TEST_ASSERT_INT_WITHIN(90, now[led].red, next[led].red);
        }
    }
}

void test_speed_changes_how_long_a_breath_takes() {
    const auto breath = [](uint8_t speed) {  // from dark to dark
        const Look look = makeLook(Effect::Breathe, kWarmWhite, speed);
        uint32_t ms = 0;
        while (sum(render(look, 100, ms)) == 0) ms += 10;
        while (sum(render(look, 100, ms)) > 0) ms += 10;
        const uint32_t start = ms;
        while (sum(render(look, 100, ms)) == 0) ms += 10;
        while (sum(render(look, 100, ms)) > 0) ms += 10;
        return ms - start;
    };
    TEST_ASSERT_UINT32_WITHIN(50, 5000, breath(5));
    TEST_ASSERT_UINT32_WITHIN(50, 1250, breath(kFastest));
    TEST_ASSERT_UINT32_WITHIN(100, 15151, breath(kSlowest));
}

void test_the_scanner_reaches_both_ends() {
    bool first = false, last = false;
    for (uint32_t ms = 0; ms < 4000; ms += 20) {
        const Frame frame = render(makeLook(Effect::Scanner), 100, ms);
        first |= frame[0].red > 240 && frame[7].red == 0;
        last |= frame[7].red > 240 && frame[0].red == 0;
    }
    TEST_ASSERT_TRUE(first && last);
}

void test_texts() {
    uint32_t color = 1;
    TEST_ASSERT_TRUE(parseColor("#fFc946", color));
    TEST_ASSERT_EQUAL_HEX32(kWarmWhite, color);
    for (const char* wrong : {"", "#", "ffc946", "#ffc94", "#ffc9466", "#ffc94g", "#ffc9 6", "red"}) TEST_ASSERT_FALSE(parseColor(wrong, color));
    TEST_ASSERT_FALSE(parseColor(nullptr, color));
    TEST_ASSERT_EQUAL_HEX32(kWarmWhite, color);
    for (int i = 0; i < kEffects; i++) {
        Effect effect = Effect::Steady;
        TEST_ASSERT_TRUE(parseEffect(name(Effect(i)), effect) && effect == Effect(i));
    }
    Effect effect = Effect::Candle;
    TEST_ASSERT_FALSE(parseEffect("disco", effect) || parseEffect("", effect) || parseEffect(nullptr, effect));
    TEST_ASSERT_TRUE(effect == Effect::Candle);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_warm_white_is_the_default_and_full_at_100);
    RUN_TEST(test_0_percent_is_off);
    RUN_TEST(test_a_color_stays_the_same_at_every_brightness);
    RUN_TEST(test_more_percent_is_never_dimmer);
    RUN_TEST(test_no_color_or_effect_needs_more_power_than_warm_white);
    RUN_TEST(test_only_steady_stands_still);
    RUN_TEST(test_effects_do_not_flash);
    RUN_TEST(test_speed_changes_how_long_a_breath_takes);
    RUN_TEST(test_the_scanner_reaches_both_ends);
    RUN_TEST(test_texts);
    return UNITY_END();
}

#include "led_effects.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace led_effects {

namespace {

// The brightness of the three LEDs in one lamp, each 0 to 1 and proportional to the light.
struct Light {
    float red, green, blue;
};

// Below this, an LED has too few steps to mix a color: warm white would turn red.
constexpr float kDimmest = 3;
// The strip never uses more power than warm white at 100%, which the power supply has always had to deliver.
// White, for example, would need almost twice as much.
constexpr float kMostLight = (255 + 103 + 15) * kLeds;

constexpr float kSpeed[kFastest + 1] = {0, 0.33f, 0.43f, 0.57f, 0.76f, 1, 1.32f, 1.74f, 2.3f, 3.03f, 4};

constexpr const char* kNames[kEffects] = {"steady", "breathe", "cycle", "rainbow", "scanner", "candle", "sparkle"};

float toLinear(uint32_t value) {  // the sRGB curve, nearly
    const float v = value / 255.0f;
    return v * (v * (v * 0.305306f + 0.682171f) + 0.012523f);
}

Light lightOf(uint32_t color) {
    Light light = {toLinear(color >> 16 & 255), toLinear(color >> 8 & 255), toLinear(color & 255)};
    const float strongest = std::max({light.red, light.green, light.blue});
    if (strongest <= 0) light = {1, 1, 1};  // there is no black light
    else light = {light.red / strongest, light.green / strongest, light.blue / strongest};
    // The green and the blue LED look brighter than the red one. These are the values of TypicalSMD5050 in FastLED.
    return {light.red, light.green * 176 / 255, light.blue * 240 / 255};
}

// `turn` is the place on the color wheel, 0 to 1.
uint32_t rainbowColor(float turn) {
    const float place = (turn - std::floor(turn)) * 6;
    const int part = std::min(int(place), 5);
    const uint32_t up = uint32_t(255 * (place - part)), down = 255 - up;
    switch (part) {
        case 0: return 0xFF0000 | up << 8;
        case 1: return down << 16 | 0x00FF00;
        case 2: return 0x00FF00 | up;
        case 3: return down << 8 | 0x0000FF;
        case 4: return up << 16 | 0x0000FF;
        default: return 0xFF0000 | down;
    }
}

uint32_t periodMs(uint32_t atNormalSpeed, uint8_t speed) {
    return uint32_t(atNormalSpeed / kSpeed[std::clamp(speed, kSlowest, kFastest)]);
}

// How far the movement is, 0 to 1, then it starts again.
float progress(uint32_t ms, uint32_t period) { return float(ms % period) / period; }

// A number that looks random, 0 to 1, but is always the same for the same input.
float chance(uint32_t a, uint32_t b) {
    uint32_t x = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
    x = (x ^ x >> 15) * 0x2C1B3C6Du;
    x = (x ^ x >> 12) * 0x297A2D39u;
    return float((x ^ x >> 15) & 0xFFFF) / 0xFFFF;
}

// Goes smoothly from one random number to the next.
float wander(uint32_t which, uint32_t ms, uint32_t stepMs) {
    const float part = progress(ms, stepMs), smooth = part * part * (3 - 2 * part);
    return chance(which, ms / stepMs) * (1 - smooth) + chance(which, ms / stepMs + 1) * smooth;
}

// The level of one LED, 0 to 1.
float levelOf(const Look& look, int led, uint32_t ms) {
    switch (look.effect) {
        case Effect::Breathe: {
            const float wave = (1 - std::cos(progress(ms, periodMs(5000, look.speed)) * 6.2831853f)) / 2;
            return wave * wave;
        }
        case Effect::Scanner: {
            const float there = progress(ms, periodMs(4000, look.speed)) * 2;
            const float place = (there < 1 ? there : 2 - there) * (kLeds - 1);
            const float near = std::max(0.0f, 1 - std::fabs(led - place) / 2.5f);
            return near * near;
        }
        case Effect::Candle: {
            const uint32_t step = periodMs(240, look.speed);
            return 0.35f + 0.4f * wander(kLeds, ms, step) + 0.25f * wander(led, ms, step);
        }
        case Effect::Sparkle: {
            const uint32_t period = periodMs(1500, look.speed);
            const uint32_t own = ms + uint32_t(chance(led, 0) * period);  // not all at the same moment
            const float part = progress(own, period), glow = 0.06f;
            if (chance(led, own / period + 1) > 0.5f) return glow;
            const float star = part < 0.1f ? part * 10 : 1 - (part - 0.1f) / 0.9f;
            return glow + (1 - glow) * star * star;
        }
        default:
            return 1;
    }
}

Color shade(const Light& light, float level) {
    if (level < kDimmest / 2) return {0, 0, 0};
    level = std::floor(std::max(level, kDimmest) + 0.5f);  // before mixing, which makes dim colors more exact
    const auto value = [level](float part) { return uint8_t(std::min(part * level + 0.5f, 255.0f)); };
    return {value(light.red), value(light.green), value(light.blue)};
}

}  // namespace

Frame render(const Look& look, uint8_t percent, uint32_t ms) {
    Frame frame = {};
    if (percent == 0) return frame;
    // Not proportional, because eyes notice small differences in dim light much more.
    const float step = (std::min<int>(percent, 100) - 1) / 99.0f;
    const float peak = kDimmest + (255 - kDimmest) * step * step;

    std::array<Light, kLeds> lights;
    std::array<float, kLeds> levels;
    if (look.effect != Effect::Cycle && look.effect != Effect::Rainbow) {
        lights.fill(lightOf(look.color));
    } else if (look.effect == Effect::Cycle) {
        lights.fill(lightOf(rainbowColor(progress(ms, periodMs(40000, look.speed)))));
    } else {
        const float turn = progress(ms, periodMs(6000, look.speed));
        for (int led = 0; led < kLeds; led++) lights[led] = lightOf(rainbowColor(turn + float(led) / kLeds));
    }

    float total = 0;
    for (int led = 0; led < kLeds; led++) {
        levels[led] = peak * levelOf(look, led, ms);
        total += levels[led] * (lights[led].red + lights[led].green + lights[led].blue);
    }
    const float limit = total > kMostLight ? kMostLight / total : 1;
    for (int led = 0; led < kLeds; led++) frame[led] = shade(lights[led], levels[led] * limit);
    return frame;
}

const char* name(Effect effect) { return kNames[int(effect)]; }

bool parseEffect(const char* text, Effect& effect) {
    for (int i = 0; text && i < kEffects; i++) {
        if (strcmp(text, kNames[i]) != 0) continue;
        effect = Effect(i);
        return true;
    }
    return false;
}

bool parseColor(const char* text, uint32_t& color) {
    if (!text || text[0] != '#' || strlen(text) != 7) return false;
    uint32_t value = 0;
    for (const char* c = text + 1; *c; c++) {
        const char digit = *c | 0x20;  // lower case
        if (*c >= '0' && *c <= '9') value = value << 4 | uint32_t(*c - '0');
        else if (digit >= 'a' && digit <= 'f') value = value << 4 | uint32_t(digit - 'a' + 10);
        else return false;
    }
    color = value;
    return true;
}

}  // namespace led_effects

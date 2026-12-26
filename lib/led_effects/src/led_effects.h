#pragma once

#include <array>
#include <cstdint>

// Calculates what the LED strip shows. No Arduino code, so it can be tested on a PC.
namespace led_effects {

constexpr int kLeds = 8;
constexpr uint8_t kSlowest = 1;
constexpr uint8_t kFastest = 10;
constexpr uint32_t kWarmWhite = 0xFFC946;

enum class Effect : uint8_t {
    Steady,
    Breathe,  // slowly on and off
    Cycle,    // all LEDs go through the colors of the rainbow together
    Rainbow,  // the whole rainbow at once, moving along the strip
    Scanner,  // a dot that moves back and forth
    Candle,
    Sparkle,
};
constexpr int kEffects = 7;

struct Look {
    Effect effect = Effect::Steady;
    // As on a screen, 0xRRGGBB. How dark it is does not matter: the brightness has its own setting. Cycle and Rainbow ignore it.
    uint32_t color = kWarmWhite;
    uint8_t speed = 5;

    bool operator==(const Look& other) const {
        return effect == other.effect && color == other.color && speed == other.speed;
    }
};

// Exactly what the LEDs get, 0 to 255 each.
struct Color {
    uint8_t red, green, blue;

    bool operator==(const Color& other) const { return red == other.red && green == other.green && blue == other.blue; }
};
using Frame = std::array<Color, kLeds>;

// `percent` is the brightness, 0 is off. `ms` is a running clock, for the movement.
Frame render(const Look& look, uint8_t percent, uint32_t ms);

// The names and the "#rrggbb" that the settings file and the API use. The parse functions return false if the text is wrong.
const char* name(Effect effect);
bool parseEffect(const char* text, Effect& effect);
bool parseColor(const char* text, uint32_t& color);

}  // namespace led_effects

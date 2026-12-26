#pragma once

#include <Arduino.h>

// NodeMCU pin names, with the GPIO number that the code uses.
namespace pins {

constexpr uint8_t kMatrixCs = 2;     // D4. The matrix also uses the hardware SPI pins: D5 (CLK) and D7 (DIN)
constexpr uint8_t kStrip = 0;        // D3, data wire of the LED strip
constexpr uint8_t kFlashButton = 0;  // D3 too, so the button can only be read before the strip is started
// The clock chip (DS3231) is on the default I2C pins: D2 (SDA) and D1 (SCL)

}  // namespace pins

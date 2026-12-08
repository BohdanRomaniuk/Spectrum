#include "LedDriver.h"

#if defined(ARDUINO_ARCH_ESP32)

#include <Arduino.h>
#include <FastLED.h>

#include "../Config.h"

namespace spectrum {

namespace {

CRGB gLeds[LED_COUNT];

}  // namespace

bool LedDriver::begin() {
  FastLED.addLeds<WS2812B, LED_PIN, LED_COLOR_ORDER>(gLeds, LED_COUNT);
  // Typical strips have a cold white point; this correction warms it up.
  FastLED.setCorrection(TypicalLEDStrip);
  if (LED_POWER_LIMIT_MA > 0) FastLED.setMaxPowerInVoltsAndMilliamps(LED_VOLTAGE, LED_POWER_LIMIT_MA);
  clear();
  return true;
}

uint16_t LedDriver::count() const { return LED_COUNT; }

void LedDriver::show(const Rgb* pixels, uint8_t brightness) {
  for (uint16_t i = 0; i < LED_COUNT; ++i) gLeds[i].setRGB(pixels[i].r, pixels[i].g, pixels[i].b);
  FastLED.setBrightness(brightness);
  FastLED.show();
}

void LedDriver::clear() {
  for (uint16_t i = 0; i < LED_COUNT; ++i) gLeds[i] = CRGB::Black;
  FastLED.show();
}

}  // namespace spectrum

#endif  // ARDUINO_ARCH_ESP32

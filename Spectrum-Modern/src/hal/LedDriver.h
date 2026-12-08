// Output to the WS2812B strip through FastLED (RMT peripheral).
//
// The firmware renders into its own pixel buffer (core/Color.h); the driver
// copies it to FastLED, applies the global brightness with temporal
// dithering and keeps the current within the power supply's budget.
#pragma once

#include <stdint.h>

#include "../core/Color.h"

namespace spectrum {

class LedDriver {
 public:
  bool begin();
  uint16_t count() const;
  void show(const Rgb* pixels, uint8_t brightness);
  void clear();
};

}  // namespace spectrum

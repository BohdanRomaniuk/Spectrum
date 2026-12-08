// Colour type and colour maths used by the effects.
//
// The firmware keeps its own small colour library instead of using the LED
// driver's types directly. Effects therefore stay independent of the driver
// version and can be rendered and tested on a PC.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace spectrum {

struct Rgb {
  uint8_t r;
  uint8_t g;
  uint8_t b;
};

inline Rgb makeRgb(uint8_t r, uint8_t g, uint8_t b) {
  Rgb c;
  c.r = r;
  c.g = g;
  c.b = b;
  return c;
}

inline bool operator==(const Rgb& a, const Rgb& b) { return a.r == b.r && a.g == b.g && a.b == b.b; }
inline bool operator!=(const Rgb& a, const Rgb& b) { return !(a == b); }

const Rgb kBlack = {0, 0, 0};
const Rgb kWhite = {255, 255, 255};

// Hue positions on the 0..255 colour wheel used throughout the firmware.
namespace hue {
const uint8_t kRed = 0;
const uint8_t kOrange = 32;
const uint8_t kYellow = 64;
const uint8_t kGreen = 96;
const uint8_t kAqua = 128;
const uint8_t kBlue = 160;
const uint8_t kPurple = 192;
const uint8_t kPink = 224;
}  // namespace hue

// HSV to RGB on a perceptually balanced wheel: every fully saturated hue has a
// similar total light output, so yellow is not much brighter than blue on a
// WS2812B strip. `sat` = 0 gives white, `val` scales the result.
Rgb hsv(uint8_t hue, uint8_t sat, uint8_t val);

// Channel-wise operations.
Rgb scaled(Rgb c, uint8_t scale);   // c * scale / 255
Rgb scaledF(Rgb c, float factor);   // factor is clamped to [0, 1]
Rgb mix(Rgb a, Rgb b, float t);     // linear interpolation, t in [0, 1]
Rgb addSaturating(Rgb a, Rgb b);
Rgb brightest(Rgb a, Rgb b);        // per-channel maximum

// 0..1 -> 0..255 with rounding and clamping.
uint8_t unitToByte(float x);
// Perceptual response for "level" style brightness: LEDs look far too bright
// at low duty cycles, so audio levels are squared before display.
float perceptual(float level);

struct GradientStop {
  uint8_t position;  // 0..255 along the gradient, stops sorted ascending
  Rgb color;
};

// Sample a piecewise-linear gradient at t in [0, 1].
Rgb sampleGradient(const GradientStop* stops, size_t count, float t);

}  // namespace spectrum

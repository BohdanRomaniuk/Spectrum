#include "Color.h"

#include "MathUtil.h"

namespace spectrum {

namespace {

// Eight anchor colours, 32 hue steps apart. The values are tuned so that the
// sum of the channels stays roughly constant (around 255..330), which keeps the
// apparent brightness even when the hue changes.
const Rgb kWheel[8] = {
    {255, 0, 0},    // red
    {215, 75, 0},   // orange
    {170, 150, 0},  // yellow
    {0, 255, 0},    // green
    {0, 175, 120},  // aqua
    {0, 0, 255},    // blue
    {125, 0, 205},  // purple
    {215, 0, 95},   // pink
};

inline uint8_t interpolate(uint8_t a, uint8_t b, int frac256) {
  return static_cast<uint8_t>(a + ((static_cast<int>(b) - a) * frac256) / 256);
}

}  // namespace

Rgb hsv(uint8_t hueValue, uint8_t sat, uint8_t val) {
  const int sector = hueValue >> 5;          // 0..7
  const int frac = (hueValue & 31) << 3;     // 0..248
  const Rgb& a = kWheel[sector];
  const Rgb& b = kWheel[(sector + 1) & 7];
  int r = interpolate(a.r, b.r, frac);
  int g = interpolate(a.g, b.g, frac);
  int bl = interpolate(a.b, b.b, frac);

  // Desaturate towards white.
  const int keep = sat;
  const int white = 255 - sat;
  r = (r * keep + 255 * white + 127) / 255;
  g = (g * keep + 255 * white + 127) / 255;
  bl = (bl * keep + 255 * white + 127) / 255;

  // Apply the value.
  r = (r * val + 127) / 255;
  g = (g * val + 127) / 255;
  bl = (bl * val + 127) / 255;
  return makeRgb(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(bl));
}

Rgb scaled(Rgb c, uint8_t scale) {
  return makeRgb(static_cast<uint8_t>((c.r * scale + 127) / 255), static_cast<uint8_t>((c.g * scale + 127) / 255),
                 static_cast<uint8_t>((c.b * scale + 127) / 255));
}

Rgb scaledF(Rgb c, float factor) {
  const float f = clamp01(factor);
  return makeRgb(static_cast<uint8_t>(c.r * f + 0.5f), static_cast<uint8_t>(c.g * f + 0.5f),
                 static_cast<uint8_t>(c.b * f + 0.5f));
}

Rgb mix(Rgb a, Rgb b, float t) {
  const float k = clamp01(t);
  return makeRgb(static_cast<uint8_t>(lerpf(a.r, b.r, k) + 0.5f), static_cast<uint8_t>(lerpf(a.g, b.g, k) + 0.5f),
                 static_cast<uint8_t>(lerpf(a.b, b.b, k) + 0.5f));
}

Rgb addSaturating(Rgb a, Rgb b) {
  const int r = a.r + b.r;
  const int g = a.g + b.g;
  const int bl = a.b + b.b;
  return makeRgb(static_cast<uint8_t>(r > 255 ? 255 : r), static_cast<uint8_t>(g > 255 ? 255 : g),
                 static_cast<uint8_t>(bl > 255 ? 255 : bl));
}

Rgb brightest(Rgb a, Rgb b) {
  return makeRgb(a.r > b.r ? a.r : b.r, a.g > b.g ? a.g : b.g, a.b > b.b ? a.b : b.b);
}

uint8_t unitToByte(float x) { return static_cast<uint8_t>(clamp01(x) * 255.0f + 0.5f); }

float perceptual(float level) {
  const float x = clamp01(level);
  return x * x;
}

Rgb sampleGradient(const GradientStop* stops, size_t count, float t) {
  if (stops == nullptr || count == 0) return kBlack;
  const float pos = clamp01(t) * 255.0f;
  if (pos <= stops[0].position) return stops[0].color;
  for (size_t i = 1; i < count; ++i) {
    if (pos <= stops[i].position) {
      const float span = static_cast<float>(stops[i].position - stops[i - 1].position);
      const float k = span > 0.0f ? (pos - stops[i - 1].position) / span : 1.0f;
      return mix(stops[i - 1].color, stops[i].color, k);
    }
  }
  return stops[count - 1].color;
}

}  // namespace spectrum

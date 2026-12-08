// Effects 1 and 2: level meters.
//
// The bar length follows the loudness relative to its running average, so
// the meter uses its whole length for quiet and loud music alike. The level
// rises almost instantly and falls with an adjustable release; a peak dot
// shows the recent maximum.

#include <cmath>

#include "Effects.h"
#include "Layout.h"

namespace spectrum {

namespace {

const char* const kVuVariants[] = {"center", "edges", "single"};
const uint8_t kVuAxes[] = {0, 1, 0, 1, 0, 1};

const ParamSpec kVuGradientParams[] = {
    {"smooth", 1, 10, 1, 4, false},
    {"gain", 1, 10, 1, 5, false},
};
const EffectDescriptor kVuGradientDescriptor = {"vu", 3, kVuVariants, 2, kVuGradientParams, kVuAxes, true};

const ParamSpec kVuRainbowParams[] = {
    {"smooth", 1, 10, 1, 4, false},
    {"speed", 1, 10, 1, 4, false},
};
const EffectDescriptor kVuRainbowDescriptor = {"vu-rainbow", 3, kVuVariants, 2, kVuRainbowParams, kVuAxes, true};

const float kAttackTau = 0.02f;
// Exponent > 1 expands the upper part of the scale, so the bar reacts to
// accents instead of hovering in the middle.
const float kResponseExponent = 1.3f;

}  // namespace

void VuMeterEffect::reset() {
  for (int c = 0; c < 2; ++c) {
    level_[c].reset();
    peak_[c].reset();
  }
}

void VuMeterEffect::render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) {
  advance(context);
  const uint8_t layout = context.variant < 3 ? context.variant : static_cast<uint8_t>(kBarSingle);
  const float releaseTau = smoothToReleaseTau(context.params[0]);
  const float scale = fullScale(context);
  const bool single = layout == kBarSingle;
  const float input[2] = {single ? audio.vu : audio.vuLeft, single ? audio.vu : audio.vuRight};

  float fill[2];
  float peak[2];
  for (int c = 0; c < 2; ++c) {
    const float target = std::pow(clamp01(input[c] / scale), kResponseExponent);
    fill[c] = level_[c].update(target, context.dt, kAttackTau, releaseTau);
    peak[c] = peak_[c].update(fill[c], context.dt);
  }

  canvas.fill(hsv(palette::kBackgroundHue, 255, unitToByte(context.glow)));
  forEachBarPixel(canvas.size(), layout, [&](int pixel, int step, int barLength, int channel) {
    const float position = barLength > 1 ? static_cast<float>(step) / static_cast<float>(barLength - 1) : 0.0f;
    const float lit = clamp01(fill[channel] * static_cast<float>(barLength) - static_cast<float>(step));
    if (lit > 0.0f) canvas.lighten(pixel, scaledF(colorAt(position), lit));
    const int peakStep = static_cast<int>(peak[channel] * static_cast<float>(barLength)) - 1;
    if (peak[channel] > 0.03f && step == peakStep) canvas.lighten(pixel, colorAt(position));
  });
}

// ---------------------------------------------------------------- gradient

VuGradientEffect::VuGradientEffect() : VuMeterEffect(kVuGradientDescriptor) {}

float VuGradientEffect::fullScale(const FrameContext& context) const {
  // gain 1 needs 3.5 x the average level for a full bar, gain 10 only 1.2 x.
  return mapGeometric(context.params[1], 1, 10, 3.5f, 1.2f);
}

Rgb VuGradientEffect::colorAt(float position) const {
  // Green at the origin, through yellow and orange to red at the end.
  return hsv(static_cast<uint8_t>(static_cast<float>(hue::kGreen) * (1.0f - clamp01(position)) + 0.5f), 255, 255);
}

// ----------------------------------------------------------------- rainbow

VuRainbowEffect::VuRainbowEffect() : VuMeterEffect(kVuRainbowDescriptor), phase_(0.0f) {}

void VuRainbowEffect::reset() {
  VuMeterEffect::reset();
  phase_ = 0.0f;
}

float VuRainbowEffect::fullScale(const FrameContext& context) const {
  (void)context;
  return 2.2f;
}

void VuRainbowEffect::advance(const FrameContext& context) {
  const float hueUnitsPerSecond = mapGeometric(context.params[1], 1, 10, 8.0f, 160.0f);
  phase_ = std::fmod(phase_ + hueUnitsPerSecond * context.dt, 256.0f);
}

Rgb VuRainbowEffect::colorAt(float position) const {
  const float hueValue = phase_ + clamp01(position) * 200.0f;
  return hsv(static_cast<uint8_t>(static_cast<int>(hueValue) & 0xFF), 255, 255);
}

}  // namespace spectrum

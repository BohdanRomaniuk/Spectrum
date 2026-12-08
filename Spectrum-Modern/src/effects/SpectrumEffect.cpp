// Effect 9: spectrum analyser.
//
//   center  bass in the middle of the strip, treble towards both ends
//   linear  bass at the first pixel, treble at the last
//
// The 32 analyser bands are interpolated onto the pixels, so the effect
// looks smooth on short and long strips alike. Left/right spreads the hues
// across the strip (0 = one colour, 10 = the full colour wheel), up/down
// moves the starting hue.

#include "Effects.h"
#include "Layout.h"

namespace spectrum {

namespace {

const ParamSpec kSpectrumParams[] = {
    {"spread", 0, 10, 1, 7, false},
    {"hue", 0, 31, 1, 0, true},
};
const char* const kSpectrumVariants[] = {"center", "linear"};
const uint8_t kSpectrumAxes[] = {0, 1, 0, 1};
const EffectDescriptor kSpectrumDescriptor = {"spectrum", 2, kSpectrumVariants, 2, kSpectrumParams, kSpectrumAxes,
                                              true};

}  // namespace

SpectrumEffect::SpectrumEffect() : Effect(kSpectrumDescriptor) {}

void SpectrumEffect::reset() {
  for (size_t b = 0; b < kSpectrumBands; ++b) bands_[b].reset();
}

void SpectrumEffect::render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) {
  float values[kSpectrumBands];
  for (size_t b = 0; b < kSpectrumBands; ++b) {
    values[b] = bands_[b].update(audio.spectrum[b], context.dt, 0.015f, 0.16f);
  }
  const float spread = static_cast<float>(context.params[0]) * 25.5f;
  const float hueStart = static_cast<float>(context.params[1] * 8);
  const int count = canvas.size();
  const float lastBand = static_cast<float>(kSpectrumBands - 1);

  for (int i = 0; i < count; ++i) {
    const float position = context.variant == 0
                               ? mirroredPosition(i, count)
                               : (count > 1 ? static_cast<float>(i) / static_cast<float>(count - 1) : 0.0f);
    const float x = position * lastBand;
    const int low = static_cast<int>(x);
    const int high = low + 1 < static_cast<int>(kSpectrumBands) ? low + 1 : low;
    const float value = lerpf(values[low], values[high], x - static_cast<float>(low));
    const float level = maxf(perceptual(value), context.glow);
    const int hueValue = static_cast<int>(hueStart + position * spread + 0.5f);
    canvas.set(i, hsv(static_cast<uint8_t>(hueValue & 0xFF), 255, unitToByte(level)));
  }
}

}  // namespace spectrum

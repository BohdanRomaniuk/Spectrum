// Effect 6: stroboscope.
//
//   steady      fixed flash rate (1 to 10 flashes per second, 20 % duty)
//   beat        one white flash per detected beat
//   beat-color  one flash per beat, each in a new colour
//
// The rate is deliberately limited to 10 Hz. Flashing light between about
// 3 and 30 Hz can trigger seizures in people with photosensitive epilepsy;
// the documentation repeats this warning.

#include "Effects.h"

namespace spectrum {

namespace {

const ParamSpec kStrobeParams[] = {
    {"soft", 0, 10, 1, 2, false},
    {"rate", 1, 10, 1, 4, false},
    {"sens", 1, 10, 1, 6, false},
};
const char* const kStrobeVariants[] = {"steady", "beat", "beat-color"};
const uint8_t kStrobeAxes[] = {0, 1, 0, 2, 0, 2};
const EffectDescriptor kStrobeDescriptor = {"strobe", 3, kStrobeVariants, 3, kStrobeParams, kStrobeAxes, true};

const float kSteadyDuty = 0.2f;
const float kBeatFlashSeconds = 0.05f;

}  // namespace

StrobeEffect::StrobeEffect() : Effect(kStrobeDescriptor), phase_(0.0f), flashLeft_(0.0f), hue_(0) {}

void StrobeEffect::reset() {
  beat_.reset();
  light_.reset();
  phase_ = 0.0f;
  flashLeft_ = 0.0f;
}

void StrobeEffect::render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) {
  // "soft" rounds the edges of each flash.
  const float softTau = mapLinear(context.params[0], 0, 10, 0.0f, 0.06f);
  float target;
  if (context.variant == 0) {
    const float period = mapGeometric(context.params[1], 1, 10, 1.0f, 0.1f);
    phase_ += context.dt / period;
    phase_ -= static_cast<float>(static_cast<int>(phase_));
    target = phase_ < kSteadyDuty ? 1.0f : 0.0f;
  } else {
    // Only beats with enough bass flash, so "sens" filters out weak ones.
    const float threshold = mapLinear(context.params[2], 1, 10, 0.85f, 0.15f);
    if (beat_.update(audio.beatCount) && audio.bands3[kLow] >= threshold) {
      flashLeft_ = kBeatFlashSeconds;
      if (context.random != nullptr) hue_ = static_cast<uint8_t>(hue_ + 48 + context.random->below(160));
    }
    target = flashLeft_ > 0.0f ? 1.0f : 0.0f;
    flashLeft_ -= context.dt;
  }
  const float light = light_.update(target, context.dt, 0.5f * softTau, 0.015f + 2.0f * softTau);

  const Rgb color = context.variant == 2 ? hsv(hue_, 255, 255) : kWhite;
  const Rgb background = scaledF(kWhite, 0.5f * context.glow);
  canvas.fill(brightest(scaledF(color, light), background));
}

}  // namespace spectrum

// Effect 7: ambient light, independent of the sound.
//
//   solid    one colour; left/right = hue, up/down = saturation
//   fade     all hues in turn; left/right = cycle time, up/down = saturation
//   rainbow  moving rainbow; left/right = flow speed, up/down = density

#include <cmath>

#include "Effects.h"

namespace spectrum {

namespace {

const ParamSpec kAmbientParams[] = {
    {"hue", 0, 31, 1, 3, true},
    {"sat", 0, 10, 1, 8, false},
    {"cycle", 1, 10, 1, 4, false},
    {"flow", 0, 10, 1, 3, false},
    {"density", 1, 10, 1, 3, false},
};
const char* const kAmbientVariants[] = {"solid", "fade", "rainbow"};
const uint8_t kAmbientAxes[] = {0, 1, 2, 1, 3, 4};
const EffectDescriptor kAmbientDescriptor = {"ambient", 3, kAmbientVariants, 5, kAmbientParams, kAmbientAxes, false};

inline uint8_t saturation(int value) { return static_cast<uint8_t>(clampi(value, 0, 10) * 255 / 10); }

}  // namespace

AmbientEffect::AmbientEffect() : Effect(kAmbientDescriptor), phase_(0.0f) {}

void AmbientEffect::reset() { phase_ = 0.0f; }

void AmbientEffect::render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) {
  (void)audio;
  switch (context.variant) {
    case 1: {
      const float period = mapGeometric(context.params[2], 1, 10, 120.0f, 4.0f);
      phase_ = std::fmod(phase_ + 256.0f * context.dt / period, 256.0f);
      canvas.fill(hsv(static_cast<uint8_t>(phase_), saturation(context.params[1]), 255));
      break;
    }
    case 2: {
      const float speed = mapLinear(context.params[3], 0, 10, 0.0f, 120.0f);
      const float cycles = mapGeometric(context.params[4], 1, 10, 0.25f, 4.0f);
      phase_ = std::fmod(phase_ + speed * context.dt, 256.0f);
      const int count = canvas.size();
      for (int i = 0; i < count; ++i) {
        const float hueValue = phase_ + 256.0f * cycles * static_cast<float>(i) / static_cast<float>(count);
        canvas.set(i, hsv(static_cast<uint8_t>(static_cast<int>(hueValue) & 0xFF), 255, 255));
      }
      break;
    }
    default:
      canvas.fill(hsv(static_cast<uint8_t>(context.params[0] * 8), saturation(context.params[1]), 255));
      break;
  }
}

}  // namespace spectrum

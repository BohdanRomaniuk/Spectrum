// Effect 10: ripples.
//
// Every beat drops a "stone" on the strip: a ring of light that runs outwards
// from where it fell and fades. Accents in the middle and high frequencies
// add smaller ripples. The colour follows the tonal balance of the music
// (bass-heavy passages red and orange, bright ones green and blue).
//
//   random  ripples start at random places
//   center  ripples start in the middle of the strip

#include <cmath>

#include "Effects.h"

namespace spectrum {

namespace {

const ParamSpec kRipplesParams[] = {
    {"speed", 1, 10, 1, 5, false},
    {"sens", 1, 10, 1, 5, false},
};
const char* const kRipplesVariants[] = {"random", "center"};
const uint8_t kRipplesAxes[] = {0, 1, 0, 1};
const EffectDescriptor kRipplesDescriptor = {"ripples", 2, kRipplesVariants, 2, kRipplesParams, kRipplesAxes, true};

const float kFadeTau = 0.7f;
const float kAccentCooldown = 0.12f;

}  // namespace

RipplesEffect::RipplesEffect() : Effect(kRipplesDescriptor), cooldown_(0.0f) {
  for (uint8_t i = 0; i < kMaxRipples; ++i) ripples_[i].intensity = 0.0f;
}

void RipplesEffect::reset() {
  for (uint8_t i = 0; i < kMaxRipples; ++i) ripples_[i].intensity = 0.0f;
  beat_.reset();
  flash_.reset();
  cooldown_ = 0.0f;
}

void RipplesEffect::spawn(float center, uint8_t hueValue, float intensity) {
  // Reuse a free slot, otherwise replace the faintest ripple.
  uint8_t slot = 0;
  for (uint8_t i = 0; i < kMaxRipples; ++i) {
    if (ripples_[i].intensity < ripples_[slot].intensity) slot = i;
  }
  ripples_[slot].center = center;
  ripples_[slot].radius = 0.0f;
  ripples_[slot].intensity = intensity;
  ripples_[slot].hue = hueValue;
}

void RipplesEffect::render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) {
  const int count = canvas.size();
  const float speed = mapGeometric(context.params[0], 1, 10, 12.0f, 120.0f);
  const float margin = sensToMargin(context.params[1]);
  const float lastPixel = static_cast<float>(count > 0 ? count - 1 : 0);

  float center = 0.5f * lastPixel;
  if (context.variant == 0 && context.random != nullptr) center = context.random->uniform() * lastPixel;
  int jitter = 0;
  if (context.random != nullptr) jitter = static_cast<int>(context.random->below(41)) - 20;
  const uint8_t baseHue = static_cast<uint8_t>((static_cast<int>(audio.centroid * 170.0f) + jitter) & 0xFF);

  const bool beat = beat_.update(audio.beatCount);
  flash_.update(maxf(audio.bands3[kMid], audio.bands3[kHigh]), context.dt, margin, 0.1f);
  cooldown_ -= context.dt;
  if (beat) {
    spawn(center, baseHue, 1.0f);
    cooldown_ = kAccentCooldown;
  } else if (flash_.started() && cooldown_ <= 0.0f) {
    spawn(center, static_cast<uint8_t>(baseHue + 24), 0.55f);
    cooldown_ = kAccentCooldown;
  }

  canvas.fill(hsv(palette::kBackgroundHue, 255, unitToByte(context.glow)));
  const float fade = decayFactor(context.dt, kFadeTau);
  for (uint8_t r = 0; r < kMaxRipples; ++r) {
    Ripple& ripple = ripples_[r];
    if (ripple.intensity < 0.02f) continue;
    ripple.radius += speed * context.dt;
    ripple.intensity *= fade;
    if (ripple.radius > static_cast<float>(count)) {
      ripple.intensity = 0.0f;
      continue;
    }
    const float width = 1.5f + 0.08f * ripple.radius;
    const int from = static_cast<int>(std::floor(ripple.center - ripple.radius - width));
    const int to = static_cast<int>(std::ceil(ripple.center + ripple.radius + width));
    for (int i = from; i <= to; ++i) {
      if (i < 0 || i >= count) continue;
      const float distance = std::fabs(static_cast<float>(i) - ripple.center);
      const float ring = 1.0f - std::fabs(distance - ripple.radius) / width;
      if (ring <= 0.0f) continue;
      canvas.add(i, hsv(ripple.hue, 230, unitToByte(ripple.intensity * ring)));
    }
  }
}

}  // namespace spectrum

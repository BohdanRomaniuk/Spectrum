#include "Overlay.h"

#include <cmath>

#include "../core/MathUtil.h"
#include "../input/Keys.h"

namespace spectrum {

namespace {

const uint32_t kIndicatorMs = 1500;
const uint32_t kIndicatorFadeMs = 300;
const uint32_t kPulseMs = 420;

// Smooth 0..1 breathing curve with period `periodMs`.
float breathe(uint32_t nowMs, uint32_t periodMs) {
  const float phase = static_cast<float>(nowMs % periodMs) / static_cast<float>(periodMs);
  return 0.5f - 0.5f * std::cos(2.0f * kPi * phase);
}

void blendPixel(Canvas& canvas, int index, Rgb color, float alpha) {
  canvas.set(index, mix(canvas.get(index), color, alpha));
}

}  // namespace

Overlay::Overlay()
    : indicator_(Indicator::None),
      fraction_(0.0f),
      dots_(0),
      indicatorColor_(kWhite),
      indicatorStartMs_(0),
      indicatorUntilMs_(0),
      pulseColor_(kBlack),
      pulses_(0),
      pulseStartMs_(0),
      busy_(false),
      learning_(false),
      learned_(0),
      layerMarker_(false),
      micFault_(false) {}

void Overlay::showValue(float fraction, Rgb color, uint32_t nowMs) {
  indicator_ = Indicator::Value;
  fraction_ = clamp01(fraction);
  indicatorColor_ = color;
  indicatorStartMs_ = nowMs;
  indicatorUntilMs_ = nowMs + kIndicatorMs;
}

void Overlay::showDots(uint8_t count, Rgb color, uint32_t nowMs) {
  indicator_ = Indicator::Dots;
  dots_ = count;
  indicatorColor_ = color;
  indicatorStartMs_ = nowMs;
  indicatorUntilMs_ = nowMs + kIndicatorMs;
}

void Overlay::showPulses(Rgb color, uint8_t pulses, uint32_t nowMs) {
  pulseColor_ = color;
  pulses_ = pulses;
  pulseStartMs_ = nowMs;
}

bool Overlay::coversStrip(uint32_t nowMs) const {
  return busy_ || learning_ || (pulses_ > 0 && nowMs - pulseStartMs_ < pulses_ * kPulseMs);
}

void Overlay::draw(Canvas& canvas, uint32_t nowMs) const {
  const int count = canvas.size();
  if (count == 0) return;

  // Whole-strip states, in order of priority.
  if (pulses_ > 0 && nowMs - pulseStartMs_ < pulses_ * kPulseMs) {
    const float phase = static_cast<float>((nowMs - pulseStartMs_) % kPulseMs) / static_cast<float>(kPulseMs);
    const float level = std::sin(kPi * phase);
    canvas.fill(scaledF(pulseColor_, 0.1f + 0.9f * level * level));
    return;
  }
  if (learning_) {
    // Learned keys glow aqua, the key expected next blinks white.
    canvas.clear();
    const bool blinkOn = (nowMs / 250) % 2 == 0;
    for (int i = 0; i < kKeyCount && i < count; ++i) {
      if (i < learned_) {
        canvas.set(i, hsv(hue::kAqua, 255, 90));
      } else if (i == learned_) {
        canvas.set(i, blinkOn ? kWhite : kBlack);
      } else {
        canvas.set(i, hsv(hue::kAqua, 255, 12));
      }
    }
    return;
  }
  if (busy_) {
    const float level = 0.08f + 0.35f * breathe(nowMs, 1600);
    canvas.fill(hsv(hue::kBlue, 255, unitToByte(level)));
    return;
  }

  // Short indicators at the start of the strip, fading out at the end.
  int reserved = 0;
  if (indicator_ != Indicator::None && static_cast<int32_t>(indicatorUntilMs_ - nowMs) > 0) {
    const uint32_t left = indicatorUntilMs_ - nowMs;
    const float alpha = left >= kIndicatorFadeMs ? 1.0f : static_cast<float>(left) / kIndicatorFadeMs;
    if (indicator_ == Indicator::Value) {
      const int length = clampi(count / 5, 5, 24) < count ? clampi(count / 5, 5, 24) : count;
      for (int i = 0; i < length; ++i) {
        const float lit = clamp01(fraction_ * static_cast<float>(length) - static_cast<float>(i));
        const Rgb color = mix(scaledF(indicatorColor_, 0.08f), indicatorColor_, lit);
        blendPixel(canvas, i, color, alpha);
      }
      reserved = length;
    } else {
      // Dots with one dark pixel between them, so they can be counted.
      const bool spaced = dots_ * 2 - 1 <= count;
      const int span = spaced ? dots_ * 2 - 1 : (dots_ < count ? dots_ : count);
      for (int i = 0; i < span; ++i) {
        const bool lit = !spaced || i % 2 == 0;
        blendPixel(canvas, i, lit ? indicatorColor_ : kBlack, alpha);
      }
      reserved = span;
    }
  }

  if (layerMarker_ && count > reserved + 1) {
    canvas.set(count - 1, scaledF(kWhite, 0.15f + 0.85f * breathe(nowMs, 1200)));
  }
  if (micFault_ && reserved == 0) {
    canvas.set(0, (nowMs / 500) % 2 == 0 ? hsv(hue::kRed, 255, 255) : kBlack);
  }
}

}  // namespace spectrum

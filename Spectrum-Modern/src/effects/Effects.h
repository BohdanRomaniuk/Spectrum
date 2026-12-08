// The ten light effects.
//
//  #  name        variants                     left/right    up/down
//  1  vu          center, edges, single         smooth        gain
//  2  vu-rainbow  center, edges, single         smooth        speed
//  3  stripes5    classic, bands                smooth        sens
//  4  stripes3    flash, level                  smooth        sens
//  5  flash       all, low, mid, high, mix      smooth        sens
//  6  strobe      steady, beat, beat-color      soft          rate / sens
//  7  ambient     solid, fade, rainbow          hue / cycle / flow   sat / sat / density
//  8  running     all, low, mid, high           speed         sens
//  9  spectrum    center, linear                spread        hue
// 10  ripples     random, center                speed         sens
#pragma once

#include <stdint.h>

#include <vector>

#include "../core/Color.h"
#include "Dynamics.h"
#include "Effect.h"

namespace spectrum {

// Colours of the frequency bands (hue values on the colour wheel).
namespace palette {
const uint8_t kLowHue = hue::kRed;
const uint8_t kMidHue = hue::kGreen;
const uint8_t kHighHue = hue::kBlue;
const uint8_t kBand5Hues[5] = {hue::kRed, 40, hue::kGreen, 140, hue::kPurple};
const uint8_t kBackgroundHue = hue::kPurple;
}  // namespace palette

// Base for the two level meters: the bar layout and the dynamics are shared,
// only the colouring differs.
class VuMeterEffect : public Effect {
 public:
  explicit VuMeterEffect(const EffectDescriptor& descriptor) : Effect(descriptor) {}
  void reset() override;
  void render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) override;

 protected:
  // Level (relative to the running average) that fills the whole bar.
  virtual float fullScale(const FrameContext& context) const = 0;
  // Colour at `position` (0 = start of the bar, 1 = end).
  virtual Rgb colorAt(float position) const = 0;
  virtual void advance(const FrameContext& context) { (void)context; }

 private:
  Follower level_[2];
  PeakHold peak_[2];
};

class VuGradientEffect : public VuMeterEffect {
 public:
  VuGradientEffect();

 protected:
  float fullScale(const FrameContext& context) const override;
  Rgb colorAt(float position) const override;
};

class VuRainbowEffect : public VuMeterEffect {
 public:
  VuRainbowEffect();
  void reset() override;

 protected:
  float fullScale(const FrameContext& context) const override;
  Rgb colorAt(float position) const override;
  void advance(const FrameContext& context) override;

 private:
  float phase_;
};

class FiveStripesEffect : public Effect {
 public:
  FiveStripesEffect();
  void reset() override;
  void render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) override;

 private:
  FlashDetector flash3_[3];
  FlashDetector flash5_[5];
};

class ThreeStripesEffect : public Effect {
 public:
  ThreeStripesEffect();
  void reset() override;
  void render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) override;

 private:
  FlashDetector flash_[3];
  Follower level_[3];
};

class ColorFlashEffect : public Effect {
 public:
  ColorFlashEffect();
  void reset() override;
  void render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) override;

 private:
  FlashDetector flash_[3];
  Follower mixLevel_;
};

class StrobeEffect : public Effect {
 public:
  StrobeEffect();
  void reset() override;
  void render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) override;

 private:
  BeatTrigger beat_;
  Follower light_;
  float phase_;      // position inside the steady strobe period (0..1)
  float flashLeft_;  // seconds the current beat flash stays at full
  uint8_t hue_;
};

class AmbientEffect : public Effect {
 public:
  AmbientEffect();
  void reset() override;
  void render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) override;

 private:
  float phase_;  // hue offset in wheel units, 0..256
};

class RunningEffect : public Effect {
 public:
  RunningEffect();
  void begin(uint16_t length) override;
  void reset() override;
  void render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) override;

 private:
  std::vector<Rgb> trail_;  // index 0 = centre of the strip
  FlashDetector flash_[3];
  float stepCredit_;
};

class SpectrumEffect : public Effect {
 public:
  SpectrumEffect();
  void reset() override;
  void render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) override;

 private:
  Follower bands_[kSpectrumBands];
};

class RipplesEffect : public Effect {
 public:
  RipplesEffect();
  void reset() override;
  void render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) override;

 private:
  struct Ripple {
    float center;     // pixel position
    float radius;     // pixels
    float intensity;  // 0..1
    uint8_t hue;
  };
  void spawn(float center, uint8_t hueValue, float intensity);

  enum { kMaxRipples = 10 };
  Ripple ripples_[kMaxRipples];
  BeatTrigger beat_;
  FlashDetector flash_;
  float cooldown_;
};

}  // namespace spectrum

// Effects 3, 4, 5 and 8: colour-organ effects driven by frequency bands.
//
// Each band works like one lamp of a classic three-channel colour organ:
// bass is red, the middle green and the treble blue. A lamp flashes when
// its band rises clearly above its own recent average (FlashDetector), so
// every channel reacts to its own accents regardless of the overall mix.

#include "Effects.h"
#include "Layout.h"

namespace spectrum {

namespace {

const uint8_t kBandHues[kBands3] = {palette::kLowHue, palette::kMidHue, palette::kHighHue};

inline float fadeTauFor(int smooth) { return smoothToReleaseTau(smooth); }

// ----------------------------------------------------------- descriptors

const ParamSpec kSmoothSensParams[] = {
    {"smooth", 1, 10, 1, 4, false},
    {"sens", 1, 10, 1, 6, false},
};

const char* const kFiveVariants[] = {"classic", "bands"};
const uint8_t kFiveAxes[] = {0, 1, 0, 1};
const EffectDescriptor kFiveDescriptor = {"stripes5", 2, kFiveVariants, 2, kSmoothSensParams, kFiveAxes, true};

const char* const kThreeVariants[] = {"flash", "level"};
const uint8_t kThreeAxes[] = {0, 1, 0, 1};
const EffectDescriptor kThreeDescriptor = {"stripes3", 2, kThreeVariants, 2, kSmoothSensParams, kThreeAxes, true};

const char* const kFlashVariants[] = {"all", "low", "mid", "high", "mix"};
const uint8_t kFlashAxes[] = {0, 1, 0, 1, 0, 1, 0, 1, 0, 1};
const EffectDescriptor kFlashDescriptor = {"flash", 5, kFlashVariants, 2, kSmoothSensParams, kFlashAxes, true};

const ParamSpec kRunningParams[] = {
    {"speed", 1, 10, 1, 5, false},
    {"sens", 1, 10, 1, 6, false},
};
const char* const kRunningVariants[] = {"all", "low", "mid", "high"};
const uint8_t kRunningAxes[] = {0, 1, 0, 1, 0, 1, 0, 1};
const EffectDescriptor kRunningDescriptor = {"running", 4, kRunningVariants, 2, kRunningParams, kRunningAxes, true};

// Additive mix of the three band colours, each weighted by its lamp.
Rgb mixBands(const float* lamps) {
  Rgb color = kBlack;
  for (size_t b = 0; b < kBands3; ++b) color = addSaturating(color, hsv(kBandHues[b], 255, unitToByte(lamps[b])));
  return color;
}

}  // namespace

// ------------------------------------------------------------ 5 stripes

FiveStripesEffect::FiveStripesEffect() : Effect(kFiveDescriptor) {}

void FiveStripesEffect::reset() {
  for (size_t b = 0; b < kBands3; ++b) flash3_[b].reset();
  for (size_t b = 0; b < kBands5; ++b) flash5_[b].reset();
}

void FiveStripesEffect::render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) {
  const float margin = sensToMargin(context.params[1]);
  const float fadeTau = fadeTauFor(context.params[0]);
  // Classic: treble at the ends, bass in the middle (symmetric).
  static const uint8_t kClassicOrder[5] = {kHigh, kMid, kLow, kMid, kHigh};

  float lamps[5];
  uint8_t hues[5];
  if (context.variant == 0) {
    float lamp3[kBands3];
    for (size_t b = 0; b < kBands3; ++b) lamp3[b] = flash3_[b].update(audio.bands3[b], context.dt, margin, fadeTau);
    for (int s = 0; s < 5; ++s) {
      lamps[s] = lamp3[kClassicOrder[s]];
      hues[s] = kBandHues[kClassicOrder[s]];
    }
  } else {
    for (size_t b = 0; b < kBands5; ++b) {
      lamps[b] = flash5_[b].update(audio.bands5[b], context.dt, margin, fadeTau);
      hues[b] = palette::kBand5Hues[b];
    }
  }

  for (int s = 0; s < 5; ++s) {
    int first;
    int last;
    segmentRange(canvas.size(), 5, s, first, last);
    canvas.fillRange(first, last, hsv(hues[s], 255, unitToByte(maxf(lamps[s], context.glow))));
  }
}

// ------------------------------------------------------------ 3 stripes

ThreeStripesEffect::ThreeStripesEffect() : Effect(kThreeDescriptor) {}

void ThreeStripesEffect::reset() {
  for (size_t b = 0; b < kBands3; ++b) {
    flash_[b].reset();
    level_[b].reset();
  }
}

void ThreeStripesEffect::render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) {
  const float fadeTau = fadeTauFor(context.params[0]);
  for (size_t b = 0; b < kBands3; ++b) {
    float lamp;
    if (context.variant == 0) {
      lamp = flash_[b].update(audio.bands3[b], context.dt, sensToMargin(context.params[1]), fadeTau);
    } else {
      // Continuous: brightness follows the band level.
      const float gain = mapLinear(context.params[1], 1, 10, 0.8f, 1.6f);
      lamp = level_[b].update(perceptual(audio.bands3[b] * gain), context.dt, 0.02f, fadeTau);
    }
    int first;
    int last;
    segmentRange(canvas.size(), 3, static_cast<int>(b), first, last);
    canvas.fillRange(first, last, hsv(kBandHues[b], 255, unitToByte(maxf(lamp, context.glow))));
  }
}

// ---------------------------------------------------------- colour flash

ColorFlashEffect::ColorFlashEffect() : Effect(kFlashDescriptor) {}

void ColorFlashEffect::reset() {
  for (size_t b = 0; b < kBands3; ++b) flash_[b].reset();
  mixLevel_.reset();
}

void ColorFlashEffect::render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) {
  const float margin = sensToMargin(context.params[1]);
  const float fadeTau = fadeTauFor(context.params[0]);
  float lamps[kBands3];
  for (size_t b = 0; b < kBands3; ++b) lamps[b] = flash_[b].update(audio.bands3[b], context.dt, margin, fadeTau);

  Rgb color;
  uint8_t backgroundHue = palette::kBackgroundHue;
  switch (context.variant) {
    case 1:
    case 2:
    case 3: {
      const size_t band = context.variant - 1u;
      backgroundHue = kBandHues[band];
      color = hsv(kBandHues[band], 255, unitToByte(lamps[band]));
      break;
    }
    case 4: {
      // Colour follows the tonal balance (bass red ... treble blue), the
      // brightness follows the strongest lamp.
      const uint8_t hueValue = static_cast<uint8_t>(audio.centroid * 170.0f + 0.5f);
      const float level = mixLevel_.update(maxf(lamps[0], maxf(lamps[1], lamps[2])), context.dt, 0.0f, 0.05f);
      backgroundHue = hueValue;
      color = hsv(hueValue, 255, unitToByte(level));
      break;
    }
    default:
      color = mixBands(lamps);
      break;
  }
  canvas.fill(brightest(color, hsv(backgroundHue, 255, unitToByte(context.glow))));
}

// --------------------------------------------------------------- running

RunningEffect::RunningEffect() : Effect(kRunningDescriptor), stepCredit_(0.0f) {}

void RunningEffect::begin(uint16_t length) {
  Effect::begin(length);
  trail_.assign((length + 1u) / 2u, kBlack);
}

void RunningEffect::reset() {
  for (size_t i = 0; i < trail_.size(); ++i) trail_[i] = kBlack;
  for (size_t b = 0; b < kBands3; ++b) flash_[b].reset();
  stepCredit_ = 0.0f;
}

void RunningEffect::render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) {
  if (trail_.empty()) return;
  const float margin = sensToMargin(context.params[1]);
  float lamps[kBands3];
  for (size_t b = 0; b < kBands3; ++b) lamps[b] = flash_[b].update(audio.bands3[b], context.dt, margin, 0.08f);

  Rgb head;
  if (context.variant >= 1 && context.variant <= 3) {
    const size_t band = context.variant - 1u;
    head = hsv(kBandHues[band], 255, unitToByte(lamps[band]));
  } else {
    head = mixBands(lamps);
  }

  // Move the trail outwards from the centre at `speed` pixels per second.
  const float pixelsPerSecond = mapGeometric(context.params[0], 1, 10, 8.0f, 110.0f);
  stepCredit_ += pixelsPerSecond * context.dt;
  int steps = static_cast<int>(stepCredit_);
  stepCredit_ -= static_cast<float>(steps);
  if (steps > static_cast<int>(trail_.size())) steps = static_cast<int>(trail_.size());
  for (int s = 0; s < steps; ++s) {
    for (size_t i = trail_.size() - 1; i > 0; --i) trail_[i] = trail_[i - 1];
    trail_[0] = head;
  }
  // Between two steps keep the brightest light seen at the head.
  trail_[0] = brightest(trail_[0], head);

  canvas.fill(hsv(palette::kBackgroundHue, 255, unitToByte(context.glow)));
  forEachBarPixel(canvas.size(), kBarCenter, [&](int pixel, int step, int barLength, int channel) {
    (void)barLength;
    (void)channel;
    if (step < static_cast<int>(trail_.size())) canvas.lighten(pixel, trail_[step]);
  });
}

}  // namespace spectrum

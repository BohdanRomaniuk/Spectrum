// Tests of the light effects: descriptors, robustness on any strip length
// and the visible behaviour of each effect.

#include <math.h>
#include <string.h>

#include <string>
#include <vector>

#include "../src/effects/EffectList.h"
#include "../src/effects/Layout.h"
#include "TestHarness.h"

using namespace spectrum;

namespace {

const float kDt = 0.01f;  // 100 frames per second, as on the device

// Synthetic analysis frames: a steady groove with a beat every 25 frames,
// on which every band jumps to full level for three frames.
AudioFrame grooveFrame(int n) {
  AudioFrame frame;
  clearFrame(frame);
  const bool accent = n % 25 < 3;
  frame.sequence = static_cast<uint32_t>(n + 1);
  frame.silent = false;
  frame.vu = accent ? 2.5f : 0.8f + 0.2f * sinf(0.3f * static_cast<float>(n));
  frame.vuLeft = frame.vu * 1.1f;
  frame.vuRight = frame.vu * 0.9f;
  frame.levelDb = -30.0f;
  for (size_t b = 0; b < kBands3; ++b) frame.bands3[b] = accent ? 1.0f : 0.2f;
  for (size_t b = 0; b < kBands5; ++b) frame.bands5[b] = accent ? 1.0f : 0.2f;
  for (size_t b = 0; b < kSpectrumBands; ++b) {
    frame.spectrum[b] = 0.5f + 0.5f * sinf(0.1f * static_cast<float>(n) + 0.4f * static_cast<float>(b));
  }
  frame.beatCount = static_cast<uint32_t>(n / 25);
  frame.onset = accent ? 3.0f : 0.0f;
  frame.centroid = 0.5f + 0.4f * sinf(0.05f * static_cast<float>(n));
  return frame;
}

AudioFrame silentFrame(int n) {
  AudioFrame frame;
  clearFrame(frame);
  frame.sequence = static_cast<uint32_t>(n + 1);
  return frame;
}

// A strip with guard pixels on both sides to catch writes out of range.
class Strip {
 public:
  explicit Strip(uint16_t length) : buffer_(length + 2u * kGuard), length_(length) {
    for (size_t i = 0; i < buffer_.size(); ++i) buffer_[i] = kGuardColor();
    canvas_ = Canvas(buffer_.data() + kGuard, length);
    canvas_.clear();
  }
  Canvas& canvas() { return canvas_; }
  bool guardsIntact() const {
    for (size_t i = 0; i < kGuard; ++i) {
      if (buffer_[i] != kGuardColor() || buffer_[kGuard + length_ + i] != kGuardColor()) return false;
    }
    return true;
  }
  bool allBlack() const {
    for (uint16_t i = 0; i < length_; ++i) {
      if (canvas_.get(i) != kBlack) return false;
    }
    return true;
  }
  int litPixels() const {
    int lit = 0;
    for (uint16_t i = 0; i < length_; ++i) lit += canvas_.get(i) != kBlack ? 1 : 0;
    return lit;
  }
  // Sum of all channels (a crude measure of the light output).
  long total() const {
    long sum = 0;
    for (uint16_t i = 0; i < length_; ++i) sum += canvas_.get(i).r + canvas_.get(i).g + canvas_.get(i).b;
    return sum;
  }

 private:
  static const size_t kGuard = 8;
  static Rgb kGuardColor() { return makeRgb(1, 2, 3); }
  std::vector<Rgb> buffer_;
  uint16_t length_;
  Canvas canvas_;
};

const size_t Strip::kGuard;

struct Runner {
  Runner(Effect& e, uint8_t variant, const int16_t* parameters, float glowLevel)
      : effect(e), random(1234u) {
    for (uint8_t p = 0; p < kMaxParams; ++p) params[p] = parameters != nullptr ? parameters[p] : 0;
    if (parameters == nullptr) {
      for (uint8_t p = 0; p < e.paramCount(); ++p) params[p] = e.param(p).def;
    }
    context.nowMs = 0;
    context.dt = kDt;
    context.variant = variant;
    context.params = params;
    context.glow = glowLevel;
    context.random = &random;
    frame = 0;
  }
  template <typename Source>
  void run(Canvas& canvas, int frames, Source source) {
    for (int i = 0; i < frames; ++i, ++frame) {
      context.nowMs = static_cast<uint32_t>(frame * 10);
      const AudioFrame audio = source(frame);
      effect.render(canvas, audio, context);
    }
  }

  Effect& effect;
  Random random;
  int16_t params[kMaxParams];
  FrameContext context;
  int frame;
};

}  // namespace

TEST(effects_descriptors_are_consistent) {
  EffectList effects;
  std::vector<std::string> names;
  for (uint8_t e = 0; e < effects.count(); ++e) {
    const Effect& effect = effects.at(e);
    const std::string name = effect.name();
    CHECK(!name.empty() && name.find(' ') == std::string::npos);
    for (size_t i = 0; i < names.size(); ++i) CHECK(names[i] != name);
    names.push_back(name);
    CHECK_EQ(effects.find(name.c_str()), e);

    CHECK(effect.variantCount() >= 1 && effect.variantCount() <= kMaxVariants);
    CHECK(effect.paramCount() >= 1 && effect.paramCount() <= kMaxParams);
    for (uint8_t v = 0; v < effect.variantCount(); ++v) {
      const std::string variant = effect.variantName(v);
      CHECK(!variant.empty() && variant.find(' ') == std::string::npos);
      for (uint8_t w = 0; w < v; ++w) CHECK(variant != effect.variantName(w));
      const uint8_t horizontal = effect.axisParam(v, Axis::Horizontal);
      const uint8_t vertical = effect.axisParam(v, Axis::Vertical);
      CHECK(horizontal < effect.paramCount());
      CHECK(vertical < effect.paramCount());
      CHECK(horizontal != vertical);
    }
    for (uint8_t p = 0; p < effect.paramCount(); ++p) {
      const ParamSpec& spec = effect.param(p);
      CHECK(spec.name != nullptr && strchr(spec.name, ' ') == nullptr);
      CHECK(spec.min <= spec.def && spec.def <= spec.max);
      CHECK(spec.step >= 1);
      // Every parameter is reachable from the remote in at least one variant.
      bool reachable = false;
      for (uint8_t v = 0; v < effect.variantCount(); ++v) {
        reachable = reachable || effect.axisParam(v, Axis::Horizontal) == p || effect.axisParam(v, Axis::Vertical) == p;
      }
      CHECK(reachable);
    }
  }
  CHECK_EQ(effects.find("nothing"), -1);
  CHECK_EQ(effects.find(nullptr), -1);
  CHECK(strcmp(effects.at(200).name(), effects.at(0).name()) == 0);  // out of range falls back to 0
}

TEST(effects_render_on_any_strip_length) {
  const uint16_t lengths[] = {1, 2, 3, 5, 7, 60, 143, 300};
  for (size_t l = 0; l < sizeof(lengths) / sizeof(lengths[0]); ++l) {
    EffectList effects;
    effects.begin(lengths[l]);
    for (uint8_t e = 0; e < effects.count(); ++e) {
      Effect& effect = effects.at(e);
      for (uint8_t v = 0; v < effect.variantCount(); ++v) {
        for (int setting = 0; setting < 3; ++setting) {
          // Default, minimum and maximum of every parameter.
          int16_t params[kMaxParams] = {0, 0, 0, 0, 0, 0};
          for (uint8_t p = 0; p < effect.paramCount(); ++p) {
            const ParamSpec& spec = effect.param(p);
            params[p] = setting == 0 ? spec.def : (setting == 1 ? spec.min : spec.max);
          }
          Strip strip(lengths[l]);
          effect.reset();
          Runner runner(effect, v, params, 0.06f);
          runner.run(strip.canvas(), 120, grooveFrame);
          runner.run(strip.canvas(), 30, silentFrame);
          if (!strip.guardsIntact()) {
            printf("  %s/%s wrote outside a strip of %u pixels\n", effect.name(), effect.variantName(v),
                   static_cast<unsigned>(lengths[l]));
            CHECK(strip.guardsIntact());
          }
        }
      }
    }
  }
}

TEST(effects_survive_extreme_audio_and_timing) {
  EffectList effects;
  effects.begin(60);
  for (uint8_t e = 0; e < effects.count(); ++e) {
    Effect& effect = effects.at(e);
    for (uint8_t v = 0; v < effect.variantCount(); ++v) {
      Strip strip(60);
      effect.reset();
      Runner runner(effect, v, nullptr, 0.0f);
      // Out-of-range values, a frozen frame (dt = 0) and a long stall (dt = 0.1 s).
      runner.run(strip.canvas(), 50, [](int n) {
        AudioFrame frame = grooveFrame(n);
        frame.vu = frame.vuLeft = frame.vuRight = 1000.0f;
        for (size_t b = 0; b < kBands3; ++b) frame.bands3[b] = 7.0f;
        for (size_t b = 0; b < kSpectrumBands; ++b) frame.spectrum[b] = -3.0f;
        frame.centroid = 9.0f;
        frame.beatCount = static_cast<uint32_t>(n);
        return frame;
      });
      runner.context.dt = 0.0f;
      runner.run(strip.canvas(), 5, grooveFrame);
      runner.context.dt = 0.1f;
      runner.run(strip.canvas(), 50, grooveFrame);
      CHECK(strip.guardsIntact());
    }
  }
}

TEST(effects_go_dark_in_silence) {
  EffectList effects;
  effects.begin(60);
  for (uint8_t e = 0; e < effects.count(); ++e) {
    Effect& effect = effects.at(e);
    if (!effect.descriptor().soundReactive) continue;
    for (uint8_t v = 0; v < effect.variantCount(); ++v) {
      if (strcmp(effect.name(), "strobe") == 0 && v == 0) continue;  // the steady strobe ignores the sound
      Strip strip(60);
      effect.reset();
      Runner runner(effect, v, nullptr, 0.0f);
      runner.run(strip.canvas(), 300, grooveFrame);
      runner.run(strip.canvas(), 500, silentFrame);
      if (!strip.allBlack()) {
        printf("  %s/%s still lit after 5 s of silence\n", effect.name(), effect.variantName(v));
        CHECK(strip.allBlack());
      }
    }
  }
}

TEST(effects_react_to_music) {
  EffectList effects;
  effects.begin(60);
  for (uint8_t e = 0; e < effects.count(); ++e) {
    Effect& effect = effects.at(e);
    for (uint8_t v = 0; v < effect.variantCount(); ++v) {
      Strip strip(60);
      effect.reset();
      Runner runner(effect, v, nullptr, 0.0f);
      int litFrames = 0;
      for (int i = 0; i < 200; ++i) {
        runner.run(strip.canvas(), 1, grooveFrame);
        litFrames += strip.litPixels() > 0 ? 1 : 0;
      }
      if (litFrames == 0) {
        printf("  %s/%s stays dark with music\n", effect.name(), effect.variantName(v));
        CHECK(litFrames > 0);
      }
    }
  }
}

TEST(effects_show_the_glow_background) {
  EffectList effects;
  effects.begin(30);
  for (uint8_t e = 0; e < effects.count(); ++e) {
    Effect& effect = effects.at(e);
    if (!effect.descriptor().soundReactive) continue;
    for (uint8_t v = 0; v < effect.variantCount(); ++v) {
      if (strcmp(effect.name(), "strobe") == 0 && v == 0) continue;
      Strip strip(30);
      effect.reset();
      Runner runner(effect, v, nullptr, 0.22f);
      runner.run(strip.canvas(), 50, silentFrame);
      // Every pixel glows faintly: never black, never bright.
      bool ok = strip.litPixels() == 30;
      for (int i = 0; i < 30; ++i) {
        const Rgb c = strip.canvas().get(i);
        ok = ok && c.r < 90 && c.g < 90 && c.b < 90;
      }
      if (!ok) {
        printf("  %s/%s does not glow evenly\n", effect.name(), effect.variantName(v));
        CHECK(ok);
      }
    }
  }
}

TEST(effects_are_deterministic) {
  // The same input gives the same picture: nothing depends on memory
  // contents or on the order of earlier calls.
  EffectList a;
  EffectList b;
  a.begin(45);
  b.begin(45);
  for (uint8_t e = 0; e < a.count(); ++e) {
    for (uint8_t v = 0; v < a.at(e).variantCount(); ++v) {
      Strip sa(45);
      Strip sb(45);
      a.at(e).reset();
      b.at(e).reset();
      Runner ra(a.at(e), v, nullptr, 0.03f);
      Runner rb(b.at(e), v, nullptr, 0.03f);
      ra.run(sa.canvas(), 137, grooveFrame);
      rb.run(sb.canvas(), 137, grooveFrame);
      CHECK(memcmp(sa.canvas().pixels(), sb.canvas().pixels(), 45 * sizeof(Rgb)) == 0);
    }
  }
}

TEST(effects_steady_strobe_respects_the_rate_limit) {
  EffectList effects;
  effects.begin(10);
  Effect& strobe = effects.at(static_cast<uint8_t>(effects.find("strobe")));
  for (int16_t rate = 1; rate <= 10; ++rate) {
    for (int16_t soft = 0; soft <= 10; soft += 10) {
      Strip strip(10);
      strobe.reset();
      const int16_t params[kMaxParams] = {soft, rate, 6, 0, 0, 0};
      Runner runner(strobe, 0, params, 0.0f);
      int flashes = 0;
      bool wasOn = false;
      for (int i = 0; i < 400; ++i) {  // 4 s
        runner.run(strip.canvas(), 1, silentFrame);
        const bool on = strip.canvas().get(0).r > 128;
        if (on && !wasOn) ++flashes;
        wasOn = on;
      }
      // At most ten flashes per second (one more may start at the end of the window).
      const float perSecond = static_cast<float>(flashes) / 4.0f;
      CHECK(perSecond <= 10.25f);
      if (rate == 1) CHECK(perSecond >= 0.75f && perSecond <= 1.25f);
      if (rate == 10 && soft == 0) CHECK(perSecond >= 9.0f);
    }
  }
}

TEST(effects_vu_bar_length_follows_the_level) {
  EffectList effects;
  effects.begin(40);
  Effect& vu = effects.at(0);
  const int16_t params[kMaxParams] = {4, 10, 0, 0, 0, 0};  // gain 10: 1.2 x the average fills the bar
  for (uint8_t variant = 0; variant < 3; ++variant) {
    // A quiet passage lights only a short bar ...
    Strip strip(40);
    vu.reset();
    Runner runner(vu, variant, params, 0.0f);
    runner.run(strip.canvas(), 200, [](int n) {
      AudioFrame frame = silentFrame(n);
      frame.silent = false;
      frame.vu = frame.vuLeft = frame.vuRight = 0.3f;
      return frame;
    });
    const int quiet = strip.litPixels();
    // ... a loud one the whole strip.
    runner.run(strip.canvas(), 50, [](int n) {
      AudioFrame frame = silentFrame(n);
      frame.silent = false;
      frame.vu = frame.vuLeft = frame.vuRight = 2.0f;
      return frame;
    });
    CHECK(quiet > 0 && quiet < 12);
    CHECK_EQ(strip.litPixels(), 40);
    // Centre layout: the middle pixels light first; edges: the ends.
    runner.run(strip.canvas(), 300, [](int n) {
      AudioFrame frame = silentFrame(n);
      frame.silent = false;
      frame.vu = frame.vuLeft = frame.vuRight = 0.4f;
      return frame;
    });
    if (variant == kBarCenter) CHECK(strip.canvas().get(19) != kBlack && strip.canvas().get(0) == kBlack);
    if (variant == kBarEdges) CHECK(strip.canvas().get(0) != kBlack && strip.canvas().get(19) == kBlack);
    if (variant == kBarSingle) CHECK(strip.canvas().get(0) != kBlack && strip.canvas().get(39) == kBlack);
  }
}

TEST(effects_band_colours_follow_the_classic_order) {
  EffectList effects;
  effects.begin(30);
  // Three stripes: bass red, middle green, treble blue.
  Effect& three = effects.at(static_cast<uint8_t>(effects.find("stripes3")));
  Strip strip(30);
  three.reset();
  Runner runner(three, 1, nullptr, 0.0f);  // "level" variant
  runner.run(strip.canvas(), 100, [](int n) {
    AudioFrame frame = silentFrame(n);
    frame.silent = false;
    frame.bands3[kLow] = 1.0f;
    frame.bands3[kMid] = 1.0f;
    frame.bands3[kHigh] = 1.0f;
    return frame;
  });
  const Rgb low = strip.canvas().get(5);
  const Rgb mid = strip.canvas().get(15);
  const Rgb high = strip.canvas().get(25);
  CHECK(low.r > 200 && low.g < 30 && low.b < 30);
  CHECK(mid.g > 200 && mid.r < 30 && mid.b < 30);
  CHECK(high.b > 200 && high.r < 30 && high.g < 30);

  // Five stripes, classic layout: bass in the middle, treble at the ends.
  Effect& five = effects.at(static_cast<uint8_t>(effects.find("stripes5")));
  Strip strip5(30);
  five.reset();
  Runner runner5(five, 0, nullptr, 0.0f);
  runner5.run(strip5.canvas(), 3, [](int n) {
    AudioFrame frame = silentFrame(n);
    frame.silent = false;
    frame.bands3[kLow] = n == 2 ? 1.0f : 0.0f;  // only the bass jumps
    return frame;
  });
  CHECK(strip5.canvas().get(15).r > 200);
  CHECK(strip5.canvas().get(0) == kBlack);
  CHECK(strip5.canvas().get(29) == kBlack);
}

TEST(effects_spectrum_places_bass_at_the_start_or_centre) {
  EffectList effects;
  effects.begin(64);
  Effect& spectrumEffect = effects.at(static_cast<uint8_t>(effects.find("spectrum")));
  for (uint8_t variant = 0; variant < 2; ++variant) {
    Strip strip(64);
    spectrumEffect.reset();
    Runner runner(spectrumEffect, variant, nullptr, 0.0f);
    runner.run(strip.canvas(), 50, [](int n) {
      AudioFrame frame = silentFrame(n);
      frame.silent = false;
      frame.spectrum[0] = 1.0f;
      frame.spectrum[1] = 1.0f;
      return frame;
    });
    if (variant == 0) {
      CHECK(strip.canvas().get(31) != kBlack && strip.canvas().get(32) != kBlack);
      CHECK(strip.canvas().get(0) == kBlack && strip.canvas().get(63) == kBlack);
    } else {
      CHECK(strip.canvas().get(0) != kBlack);
      CHECK(strip.canvas().get(32) == kBlack && strip.canvas().get(63) == kBlack);
    }
  }
}

TEST(effects_ambient_solid_uses_the_chosen_colour) {
  EffectList effects;
  effects.begin(8);
  Effect& ambient = effects.at(static_cast<uint8_t>(effects.find("ambient")));
  Strip strip(8);
  const int16_t params[kMaxParams] = {12, 10, 4, 3, 3, 0};  // hue 12 * 8 = 96 (green), full saturation
  Runner runner(ambient, 0, params, 0.0f);
  runner.run(strip.canvas(), 3, silentFrame);
  for (int i = 0; i < 8; ++i) CHECK(strip.canvas().get(i) == hsv(96, 255, 255));
}

TEST(layout_helpers) {
  // Every pixel of a bar layout is visited, the middle of an odd strip twice.
  const int lengths[] = {1, 2, 5, 6};
  for (size_t l = 0; l < sizeof(lengths) / sizeof(lengths[0]); ++l) {
    for (uint8_t layout = 0; layout < 3; ++layout) {
      std::vector<int> visits(static_cast<size_t>(lengths[l]), 0);
      forEachBarPixel(lengths[l], layout, [&](int pixel, int step, int barLength, int channel) {
        CHECK(pixel >= 0 && pixel < lengths[l]);
        CHECK(step >= 0 && step < barLength);
        CHECK(channel == 0 || channel == 1);
        if (pixel >= 0 && pixel < lengths[l]) ++visits[static_cast<size_t>(pixel)];
      });
      for (int i = 0; i < lengths[l]; ++i) CHECK(visits[static_cast<size_t>(i)] >= 1);
    }
  }
  int first = 0;
  int last = 0;
  segmentRange(10, 3, 0, first, last);
  CHECK(first == 0 && last == 3);
  segmentRange(10, 3, 2, first, last);
  CHECK(first == 6 && last == 10);
  CHECK_NEAR(mirroredPosition(0, 5), 1.0f, 1e-6f);
  CHECK_NEAR(mirroredPosition(2, 5), 0.0f, 1e-6f);
  CHECK_NEAR(mirroredPosition(4, 5), 1.0f, 1e-6f);
  CHECK_NEAR(mirroredPosition(0, 1), 0.0f, 1e-6f);
}

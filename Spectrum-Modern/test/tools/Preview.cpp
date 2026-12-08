// Renders every effect for a piece of synthetic music and writes one PNG
// per effect, so effects can be judged and compared without hardware.
//
//   make preview            ->  build/previews/01-vu.png ... 10-ripples.png
//                               and build/previews/overview.png
//
// The whole firmware chain runs as on the device: I2S words of a microphone
// in the right slot -> InputConditioner -> AudioAnalyzer (one frame per
// 256 samples) -> Effect::render at 100 frames per second.
//
// Image layout: time runs downwards (50 rows per second), each LED is a
// block of pixels, the variants of an effect stand side by side. The strip
// on the left marks the song sections (intro, groove, chorus, break,
// finale) and every second; the narrow column next to it shows the three
// analyser bands as red / green / blue and each detected beat as a white
// line.

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "../../src/audio/AudioAnalyzer.h"
#include "../../src/audio/InputConditioner.h"
#include "../../src/effects/EffectList.h"
#include "../../src/engine/Settings.h"
#include "../Signals.h"
#include "../Song.h"
#include "PngWriter.h"

using namespace spectrum;

namespace {

const float kRate = 22050.0f;
const uint16_t kLeds = 60;
const int kFps = 100;
const int kRowsPerSecond = 50;
const int kLedWidth = 4;
const int kGap = 10;
const int kRulerWidth = 14;
const int kAudioWidth = 10;

struct Timeline {
  std::vector<AudioFrame> frames;  // analysis frames in order
  std::vector<float> times;        // time at which each frame is available
};

// Runs the song through the input stage and the analyser.
Timeline analyseSong() {
  Timeline timeline;
  static AudioAnalyzer analyzer;
  analyzer.begin(kRate);
  InputConditioner input;
  input.begin(kRate);
  test::Song song(kRate);
  const int hops = static_cast<int>(test::Song::durationSeconds() * kRate / static_cast<float>(kHopSize));
  int32_t words[2 * kHopSize];
  float mono[kHopSize];
  for (int h = 0; h < hops; ++h) {
    for (size_t i = 0; i < kHopSize; ++i) {
      words[2 * i] = 0;
      words[2 * i + 1] = test::toI2sWord(song.next());
    }
    float rmsLeft = 0.0f;
    float rmsRight = 0.0f;
    input.process(words, kHopSize, mono, rmsLeft, rmsRight);
    AudioFrame frame;
    analyzer.processHop(mono, rmsLeft, rmsRight, input.busActive() ? MicStatus::Ok : MicStatus::NoSignal, frame);
    timeline.frames.push_back(frame);
    timeline.times.push_back(song.time());
  }
  return timeline;
}

void sectionColor(float t, uint8_t& r, uint8_t& g, uint8_t& b) {
  if (t < 2.0f) {
    r = 90, g = 90, b = 90;  // intro
  } else if (t < 6.0f) {
    r = 0, g = 110, b = 160;  // groove
  } else if (t < 10.0f) {
    r = 200, g = 120, b = 0;  // chorus
  } else if (t < 12.0f) {
    r = 90, g = 90, b = 90;  // break
  } else {
    r = 220, g = 40, b = 40;  // finale
  }
}

// Ruler and audio column shared by all images.
void drawSideBar(preview::Image& image, const Timeline& timeline, int rows) {
  size_t next = 0;
  uint32_t lastBeats = 0;
  for (int row = 0; row < rows; ++row) {
    const float t = static_cast<float>(row) / kRowsPerSecond;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    sectionColor(t, r, g, b);
    image.fillRect(0, row, kRulerWidth - 4, 1, r, g, b);
    if (row % kRowsPerSecond == 0) image.fillRect(0, row, kRulerWidth - 2, 1, 255, 255, 255);

    while (next + 1 < timeline.times.size() && timeline.times[next + 1] <= t) ++next;
    const AudioFrame& frame = timeline.frames[next];
    image.fillRect(kRulerWidth, row, kAudioWidth, 1, unitToByte(frame.bands3[kLow]), unitToByte(frame.bands3[kMid]),
                   unitToByte(frame.bands3[kHigh]));
    if (frame.beatCount != lastBeats) image.fillRect(kRulerWidth, row, kAudioWidth, 1, 255, 255, 255);
    lastBeats = frame.beatCount;
  }
}

// Renders `effect` in `variant` with its default parameters for the whole
// song into the column that starts at x0.
void renderColumn(preview::Image& image, int x0, Effect& effect, uint8_t variant, float glow,
                  const Timeline& timeline) {
  int16_t params[kMaxParams];
  for (uint8_t p = 0; p < kMaxParams; ++p) params[p] = p < effect.paramCount() ? effect.param(p).def : 0;

  Random random(42);
  FrameContext context;
  context.dt = 1.0f / kFps;
  context.variant = variant;
  context.params = params;
  context.glow = glow;
  context.random = &random;

  std::vector<Rgb> pixels(kLeds);
  Canvas canvas(pixels.data(), kLeds);
  effect.reset();
  const int frames = static_cast<int>(test::Song::durationSeconds() * kFps);
  size_t next = 0;
  for (int f = 0; f < frames; ++f) {
    const float t = static_cast<float>(f) / kFps;
    context.nowMs = static_cast<uint32_t>(f * 1000 / kFps);
    while (next + 1 < timeline.times.size() && timeline.times[next + 1] <= t) ++next;
    effect.render(canvas, timeline.frames[next], context);
    if (f % (kFps / kRowsPerSecond) != 0) continue;
    const int row = f / (kFps / kRowsPerSecond);
    for (int i = 0; i < kLeds; ++i) {
      image.fillRect(x0 + i * kLedWidth, row, kLedWidth - 1, 1, pixels[static_cast<size_t>(i)].r,
                     pixels[static_cast<size_t>(i)].g, pixels[static_cast<size_t>(i)].b);
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  const std::string directory = argc > 1 ? argv[1] : ".";
  const Timeline timeline = analyseSong();
  const int rows = static_cast<int>(test::Song::durationSeconds() * kRowsPerSecond);
  const int columnWidth = kLeds * kLedWidth;
  const int left = kRulerWidth + kAudioWidth + kGap;

  EffectList effects;
  effects.begin(kLeds);
  SettingsData defaults;
  makeDefaultSettings(defaults, effects);
  const float glow = glowForLevel(defaults.glow);

  // One image per effect with all its variants.
  for (uint8_t e = 0; e < effects.count(); ++e) {
    Effect& effect = effects.at(e);
    const int width = left + effect.variantCount() * (columnWidth + kGap);
    preview::Image image(width, rows);
    image.fillRect(0, 0, width, rows, 24, 24, 24);
    drawSideBar(image, timeline, rows);
    for (uint8_t v = 0; v < effect.variantCount(); ++v) {
      renderColumn(image, left + v * (columnWidth + kGap), effect, v, glow, timeline);
    }
    char name[64];
    snprintf(name, sizeof(name), "/%02u-%s.png", static_cast<unsigned>(e + 1), effect.name());
    const std::string path = directory + name;
    if (!image.writePng(path.c_str())) {
      fprintf(stderr, "cannot write %s\n", path.c_str());
      return 1;
    }
    printf("%s  (%s", path.c_str(), effect.variantName(0));
    for (uint8_t v = 1; v < effect.variantCount(); ++v) printf(", %s", effect.variantName(v));
    printf(")\n");
  }

  // Overview: the first variant of every effect side by side.
  const int overviewLed = 2;
  const int overviewColumn = kLeds * overviewLed;
  const int width = left + effects.count() * (overviewColumn + kGap);
  preview::Image overview(width, rows);
  overview.fillRect(0, 0, width, rows, 24, 24, 24);
  drawSideBar(overview, timeline, rows);
  for (uint8_t e = 0; e < effects.count(); ++e) {
    preview::Image column(kLeds * kLedWidth, rows);
    renderColumn(column, 0, effects.at(e), 0, glow, timeline);
    // Downscale the LED blocks from kLedWidth to overviewLed pixels.
    for (int y = 0; y < rows; ++y) {
      for (int i = 0; i < kLeds; ++i) {
        uint8_t r = 0;
        uint8_t g = 0;
        uint8_t b = 0;
        column.get(i * kLedWidth, y, r, g, b);
        overview.fillRect(left + e * (overviewColumn + kGap) + i * overviewLed, y, overviewLed, 1, r, g, b);
      }
    }
  }
  const std::string path = directory + "/overview.png";
  if (!overview.writePng(path.c_str())) {
    fprintf(stderr, "cannot write %s\n", path.c_str());
    return 1;
  }
  printf("%s  (first variant of every effect)\n", path.c_str());
  return 0;
}

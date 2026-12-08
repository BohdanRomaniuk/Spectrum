// Deterministic test signals shared by the unit tests and the preview tool.
#pragma once

#include <math.h>
#include <stdint.h>

#include "../src/core/MathUtil.h"

namespace test {

const float kTwoPi = 2.0f * spectrum::kPi;

// Gaussian noise (Box-Muller) from the firmware's own generator.
class Noise {
 public:
  explicit Noise(uint32_t seed = 12345u) : random_(seed), spare_(0.0f), haveSpare_(false) {}
  float gaussian() {
    if (haveSpare_) {
      haveSpare_ = false;
      return spare_;
    }
    float u = random_.uniform();
    if (u < 1e-7f) u = 1e-7f;
    const float v = random_.uniform();
    const float radius = sqrtf(-2.0f * logf(u));
    spare_ = radius * sinf(kTwoPi * v);
    haveSpare_ = true;
    return radius * cosf(kTwoPi * v);
  }
  float uniform() { return random_.uniform(); }

 private:
  spectrum::Random random_;
  float spare_;
  bool haveSpare_;
};

// Levels in these tests follow the firmware's convention: dB relative to a
// full-scale sine (a sine of amplitude 1 is 0 dB, its mean square is 0.5).
inline float sineAmplitudeForDb(float levelDb) { return powf(10.0f, levelDb / 20.0f); }
inline float noiseSigmaForDb(float levelDb) { return sqrtf(0.5f * powf(10.0f, levelDb / 10.0f)); }

class Sine {
 public:
  Sine(float frequency, float amplitude, float sampleRate)
      : step_(kTwoPi * frequency / sampleRate), phase_(0.0f), amplitude_(amplitude) {}
  float next() {
    const float value = amplitude_ * sinf(phase_);
    phase_ += step_;
    if (phase_ >= kTwoPi) phase_ -= kTwoPi;
    return value;
  }
  void setAmplitude(float amplitude) { amplitude_ = amplitude; }

 private:
  float step_;
  float phase_;
  float amplitude_;
};

// One I2S word as the INMP441 sends it: a 24-bit sample, left-aligned in a
// 32-bit slot.
inline int32_t toI2sWord(float x) {
  long value24 = lrintf(x * 8388607.0f);
  if (value24 > 8388607L) value24 = 8388607L;
  if (value24 < -8388608L) value24 = -8388608L;
  return static_cast<int32_t>(static_cast<uint32_t>(value24) << 8);
}

}  // namespace test

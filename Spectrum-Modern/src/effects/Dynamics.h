// Small time-based building blocks shared by the effects. All of them take
// the elapsed time in seconds, so the animation speed does not depend on the
// frame rate.
#pragma once

#include <stdint.h>

#include "../core/MathUtil.h"

namespace spectrum {

// First-order smoother with separate attack and release time constants.
class Follower {
 public:
  Follower() : value_(0.0f) {}
  float update(float target, float dt, float attackTau, float releaseTau) {
    const float tau = target > value_ ? attackTau : releaseTau;
    value_ += (target - value_) * smoothingFactor(dt, tau);
    return value_;
  }
  float value() const { return value_; }
  void reset(float value = 0.0f) { value_ = value; }

 private:
  float value_;
};

// Peak indicator of a level meter: jumps to new maxima, holds them for a
// moment and then falls with constant acceleration, like a ball.
class PeakHold {
 public:
  PeakHold() : peak_(0.0f), held_(0.0f), velocity_(0.0f) {}
  float update(float level, float dt, float holdSeconds = 0.35f, float gravity = 2.5f) {
    if (level >= peak_) {
      peak_ = level;
      held_ = 0.0f;
      velocity_ = 0.0f;
    } else {
      held_ += dt;
      if (held_ > holdSeconds) {
        velocity_ += gravity * dt;
        peak_ -= velocity_ * dt;
        if (peak_ < level) peak_ = level;
      }
    }
    return peak_;
  }
  float value() const { return peak_; }
  void reset() {
    peak_ = 0.0f;
    held_ = 0.0f;
    velocity_ = 0.0f;
  }

 private:
  float peak_;
  float held_;
  float velocity_;
};

// One channel of a classic colour organ. The light jumps to full brightness
// when the band level rises clearly above its own recent average and then
// fades out. `margin` is how far above the average (in the 0..1 units of the
// analyser) the level has to be; `fadeTau` sets how fast the light dies.
class FlashDetector {
 public:
  FlashDetector() : average_(0.0f), brightness_(0.0f), firing_(false), started_(false) {}
  float update(float level, float dt, float margin, float fadeTau) {
    const bool fire = level > 0.05f && level > average_ + margin;
    started_ = fire && !firing_;
    firing_ = fire;
    average_ += (level - average_) * smoothingFactor(dt, 0.4f);
    brightness_ *= decayFactor(dt, fadeTau);
    if (fire) brightness_ = 1.0f;
    return brightness_;
  }
  float value() const { return brightness_; }
  // True only in the update in which the level crossed the threshold.
  bool started() const { return started_; }
  void reset() {
    average_ = 0.0f;
    brightness_ = 0.0f;
    firing_ = false;
    started_ = false;
  }

 private:
  float average_;
  float brightness_;
  bool firing_;
  bool started_;
};

// Reports each new beat counted by the analyser exactly once.
class BeatTrigger {
 public:
  BeatTrigger() : last_(0), primed_(false) {}
  bool update(uint32_t beatCount) {
    if (!primed_) {
      primed_ = true;
      last_ = beatCount;
      return false;
    }
    const bool fired = beatCount != last_;
    last_ = beatCount;
    return fired;
  }
  void reset() { primed_ = false; }

 private:
  uint32_t last_;
  bool primed_;
};

// Shared parameter mappings, so "smooth" or "sens" feel the same everywhere.
// `value` is the user setting 1..10.
inline float smoothToReleaseTau(int value) { return mapGeometric(value, 1, 10, 0.05f, 0.8f); }
inline float sensToMargin(int value) { return mapLinear(value, 1, 10, 0.32f, 0.04f); }

}  // namespace spectrum

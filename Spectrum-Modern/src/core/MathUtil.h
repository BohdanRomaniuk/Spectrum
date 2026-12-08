// Small numeric helpers shared by the audio pipeline and the effects.
//
// Everything in this file is platform independent and C++11 compatible, so it
// compiles both with the Arduino-ESP32 toolchain (gnu++11 on core 2.x) and with
// the host compiler used by the unit tests.
#pragma once

#include <stdint.h>

namespace spectrum {

const float kPi = 3.14159265358979f;

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float clamp01(float x) { return clampf(x, 0.0f, 1.0f); }
inline int clampi(int x, int lo, int hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float maxf(float a, float b) { return a > b ? a : b; }
inline float minf(float a, float b) { return a < b ? a : b; }

// Portion of the remaining distance that a first-order (exponential) smoother
// covers in `dt` seconds when its time constant is `tau` seconds. Using it
// instead of a fixed per-frame coefficient keeps every animation independent of
// the frame rate. A non-positive tau means "jump immediately".
float smoothingFactor(float dt, float tau);

// Exponential decay multiplier for `dt` seconds with time constant `tau`.
float decayFactor(float dt, float tau);

// Map an integer user setting onto a physical range.
float mapLinear(int value, int inMin, int inMax, float outMin, float outMax);
// Geometric (log-scale) mapping; outMin and outMax must be positive. Useful
// for time constants and rates, where each step should feel equally large.
float mapGeometric(int value, int inMin, int inMax, float outMin, float outMax);

// Power ratio <-> decibel conversions with a floor that avoids log(0).
float powerToDb(float power);
float dbToAmplitude(float db);

// Deterministic xorshift32 generator: cheap, and reproducible in tests.
class Random {
 public:
  explicit Random(uint32_t seed = 0x9E3779B9u) : state_(seed != 0 ? seed : 1u) {}
  uint32_t next();
  // Uniform value in [0, 1).
  float uniform();
  // Uniform integer in [0, n). Returns 0 when n is 0.
  uint32_t below(uint32_t n);

 private:
  uint32_t state_;
};

}  // namespace spectrum

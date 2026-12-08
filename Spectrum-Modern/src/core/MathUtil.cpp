#include "MathUtil.h"

#include <cmath>

namespace spectrum {

float smoothingFactor(float dt, float tau) {
  if (tau <= 0.0f) return 1.0f;
  return 1.0f - std::exp(-dt / tau);
}

float decayFactor(float dt, float tau) {
  if (tau <= 0.0f) return 0.0f;
  return std::exp(-dt / tau);
}

float mapLinear(int value, int inMin, int inMax, float outMin, float outMax) {
  if (inMax == inMin) return outMin;
  const float t = clamp01(static_cast<float>(value - inMin) / static_cast<float>(inMax - inMin));
  return lerpf(outMin, outMax, t);
}

float mapGeometric(int value, int inMin, int inMax, float outMin, float outMax) {
  if (inMax == inMin || outMin <= 0.0f || outMax <= 0.0f) return outMin;
  const float t = clamp01(static_cast<float>(value - inMin) / static_cast<float>(inMax - inMin));
  return outMin * std::pow(outMax / outMin, t);
}

float powerToDb(float power) {
  const float kFloor = 1e-14f;  // -140 dB, far below anything a 24-bit microphone produces
  return 10.0f * std::log10(power > kFloor ? power : kFloor);
}

float dbToAmplitude(float db) { return std::pow(10.0f, db / 20.0f); }

uint32_t Random::next() {
  uint32_t x = state_;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  state_ = x;
  return x;
}

float Random::uniform() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }

uint32_t Random::below(uint32_t n) { return n == 0 ? 0 : next() % n; }

}  // namespace spectrum

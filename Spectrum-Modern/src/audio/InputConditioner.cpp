#include "InputConditioner.h"

#include <cmath>

#include "../core/MathUtil.h"

namespace spectrum {

namespace {

const float kWordScale = 1.0f / 2147483648.0f;  // 32-bit slot -> [-1, 1)
const float kDcCornerHz = 20.0f;
const float kEnergyTau = 0.4f;
// Auto mode: a slot joins the mix at -12 dB relative to the stronger slot and
// leaves it again below -15 dB (hysteresis against flapping).
const float kJoinRatio = 0.063f;
const float kLeaveRatio = 0.032f;
// Below this mean square (about -130 dBFS) a slot counts as silent.
const float kSilentEnergy = 1e-13f;
const float kDeadBusSeconds = 1.2f;

const uint8_t kSlotLeft = 1;
const uint8_t kSlotRight = 2;
const uint8_t kSlotBoth = 3;

}  // namespace

const char* micModeName(MicMode mode) {
  switch (mode) {
    case MicMode::Auto:
      return "auto";
    case MicMode::Left:
      return "left";
    case MicMode::Right:
      return "right";
    case MicMode::Stereo:
      return "stereo";
  }
  return "?";
}

InputConditioner::InputConditioner()
    : sampleRate_(0.0f),
      dcPole_(0.995f),
      mode_(MicMode::Auto),
      primed_(false),
      autoSlots_(kSlotLeft),
      constantSeconds_(0.0f),
      busActive_(true) {
  for (int c = 0; c < 2; ++c) {
    prevIn_[c] = 0.0f;
    prevOut_[c] = 0.0f;
    energy_[c] = 0.0f;
  }
}

void InputConditioner::begin(float sampleRate) {
  sampleRate_ = sampleRate;
  dcPole_ = sampleRate > 0.0f ? std::exp(-2.0f * kPi * kDcCornerHz / sampleRate) : 0.995f;
  primed_ = false;
  autoSlots_ = kSlotLeft;
  constantSeconds_ = 0.0f;
  busActive_ = true;
  for (int c = 0; c < 2; ++c) {
    prevIn_[c] = 0.0f;
    prevOut_[c] = 0.0f;
    energy_[c] = 0.0f;
  }
}

uint8_t InputConditioner::activeSlots() const {
  switch (mode_) {
    case MicMode::Left:
      return kSlotLeft;
    case MicMode::Right:
      return kSlotRight;
    case MicMode::Stereo:
      return kSlotBoth;
    case MicMode::Auto:
      break;
  }
  return autoSlots_;
}

float InputConditioner::slotLevelDb(int slot) const {
  if (slot < 0 || slot > 1) return -140.0f;
  return powerToDb(2.0f * energy_[slot]);
}

void InputConditioner::process(const int32_t* interleaved, size_t frames, float* mono, float& rmsLeft,
                               float& rmsRight) {
  rmsLeft = 0.0f;
  rmsRight = 0.0f;
  if (frames == 0) return;

  if (!primed_) {
    // Start the high-pass from the first sample to avoid a step response.
    for (int c = 0; c < 2; ++c) {
      prevIn_[c] = static_cast<float>(interleaved[c]) * kWordScale;
      prevOut_[c] = 0.0f;
    }
    primed_ = true;
  }

  const uint8_t slots = activeSlots();
  const int32_t firstWord[2] = {interleaved[0], interleaved[1]};
  bool varies[2] = {false, false};
  float sumSquares[2] = {0.0f, 0.0f};

  for (size_t i = 0; i < frames; ++i) {
    float y[2];
    for (int c = 0; c < 2; ++c) {
      const int32_t word = interleaved[2 * i + c];
      if (word != firstWord[c]) varies[c] = true;
      const float x = static_cast<float>(word) * kWordScale;
      y[c] = x - prevIn_[c] + dcPole_ * prevOut_[c];
      prevIn_[c] = x;
      prevOut_[c] = y[c];
      sumSquares[c] += y[c] * y[c];
    }
    if (slots == kSlotBoth) {
      mono[i] = 0.5f * (y[0] + y[1]);
    } else {
      mono[i] = slots == kSlotRight ? y[1] : y[0];
    }
  }

  const float seconds = sampleRate_ > 0.0f ? static_cast<float>(frames) / sampleRate_ : 0.0f;
  const float a = smoothingFactor(seconds, kEnergyTau);
  float meanSquare[2];
  for (int c = 0; c < 2; ++c) {
    meanSquare[c] = sumSquares[c] / static_cast<float>(frames);
    energy_[c] += (meanSquare[c] - energy_[c]) * a;
  }

  if (slots == kSlotBoth) {
    rmsLeft = std::sqrt(meanSquare[0]);
    rmsRight = std::sqrt(meanSquare[1]);
  } else {
    const float rms = std::sqrt(meanSquare[slots == kSlotRight ? 1 : 0]);
    rmsLeft = rms;
    rmsRight = rms;
  }

  // Bus watchdog over the slots that matter in the current mode.
  bool alive;
  if (mode_ == MicMode::Auto) {
    alive = varies[0] || varies[1];
  } else {
    alive = ((slots & kSlotLeft) != 0 && varies[0]) || ((slots & kSlotRight) != 0 && varies[1]);
  }
  constantSeconds_ = alive ? 0.0f : constantSeconds_ + seconds;
  busActive_ = constantSeconds_ < kDeadBusSeconds;

  // Auto slot selection, decided for the next block.
  const float strongest = maxf(energy_[0], energy_[1]);
  if (strongest > kSilentEnergy) {
    uint8_t next = 0;
    for (int c = 0; c < 2; ++c) {
      const uint8_t bit = static_cast<uint8_t>(1u << c);
      const float ratio = (autoSlots_ & bit) != 0 ? kLeaveRatio : kJoinRatio;
      if (energy_[c] >= strongest * ratio) next = static_cast<uint8_t>(next | bit);
    }
    autoSlots_ = next;
  }
}

}  // namespace spectrum

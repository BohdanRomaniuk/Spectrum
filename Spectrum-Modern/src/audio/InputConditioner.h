// First stage of the audio path: raw I2S words in, clean mono samples out.
//
// The INMP441 sends 24-bit two's-complement samples, MSB first, left-aligned
// in a 32-bit slot. A microphone answers in the left or in the right slot
// depending on its L/R pin, and some ESP32 driver versions swap the two
// slots. The conditioner therefore always receives both slots and, in Auto
// mode, uses whichever slot actually carries a signal; with two microphones
// (one per slot) it mixes them and reports their levels separately, which
// gives a stereo VU meter for free.
//
// Per slot it also removes the DC offset (first-order high-pass at 20 Hz) and
// watches for a dead bus: a microphone always produces some self-noise, so a
// slot that delivers the same word for over a second is not connected.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace spectrum {

enum class MicMode : uint8_t {
  Auto = 0,    // detect which slot(s) carry a signal
  Left = 1,    // L/R pin to GND
  Right = 2,   // L/R pin to 3V3
  Stereo = 3,  // two microphones, always mixed
};
const uint8_t kMicModeCount = 4;
const char* micModeName(MicMode mode);

class InputConditioner {
 public:
  InputConditioner();

  void begin(float sampleRate);
  void setMode(MicMode mode) { mode_ = mode; }
  MicMode mode() const { return mode_; }

  // `interleaved` holds `frames` pairs of 32-bit words (left slot, right
  // slot). Writes `frames` mono samples in [-1, 1] to `mono` and the RMS of
  // the left/right signal of this block to rmsLeft/rmsRight.
  void process(const int32_t* interleaved, size_t frames, float* mono, float& rmsLeft, float& rmsRight);

  // Slots feeding the output: bit 0 = left, bit 1 = right.
  uint8_t activeSlots() const;
  // False once the selected slots delivered constant words for over a second.
  bool busActive() const { return busActive_; }
  // Smoothed level of a slot in dBFS (sine-referenced), for diagnostics.
  float slotLevelDb(int slot) const;

 private:
  float sampleRate_;
  float dcPole_;
  MicMode mode_;
  bool primed_;
  float prevIn_[2];
  float prevOut_[2];
  float energy_[2];
  uint8_t autoSlots_;
  float constantSeconds_;
  bool busActive_;
};

}  // namespace spectrum

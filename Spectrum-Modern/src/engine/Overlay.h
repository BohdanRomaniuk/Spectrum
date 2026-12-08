// On-strip feedback for the remote control.
//
// The strip is the only display of the device, so every key press is
// answered on it:
//   * value bar  - a short bar at the start of the strip shows a parameter,
//                  the brightness or the glow level while it is changed;
//   * dots       - N dots show the number of the selected effect or variant;
//   * pulses     - the whole strip pulses green / orange / red to report the
//                  result of a calibration or of learning a remote;
//   * busy       - slow blue breathing while the room noise is measured;
//   * learning   - progress of remote learning (one pixel per learned key);
//   * markers    - last pixel breathes while the global settings layer is
//                  active; first pixel blinks red when the microphone fails.
#pragma once

#include <stdint.h>

#include "../core/Canvas.h"

namespace spectrum {

class Overlay {
 public:
  Overlay();

  void showValue(float fraction, Rgb color, uint32_t nowMs);
  void showDots(uint8_t count, Rgb color, uint32_t nowMs);
  void showPulses(Rgb color, uint8_t pulses, uint32_t nowMs);
  void setBusy(bool busy) { busy_ = busy; }
  void setLearning(bool active, uint8_t learned) {
    learning_ = active;
    learned_ = learned;
  }
  void setLayerMarker(bool on) { layerMarker_ = on; }
  void setMicFault(bool fault) { micFault_ = fault; }
  void clearIndicators() { indicatorUntilMs_ = 0; }

  // True while something covers the whole strip (busy, learning, pulses).
  bool coversStrip(uint32_t nowMs) const;
  void draw(Canvas& canvas, uint32_t nowMs) const;

 private:
  enum class Indicator : uint8_t { None, Value, Dots };

  Indicator indicator_;
  float fraction_;
  uint8_t dots_;
  Rgb indicatorColor_;
  uint32_t indicatorStartMs_;
  uint32_t indicatorUntilMs_;

  Rgb pulseColor_;
  uint8_t pulses_;
  uint32_t pulseStartMs_;

  bool busy_;
  bool learning_;
  uint8_t learned_;
  bool layerMarker_;
  bool micFault_;
};

}  // namespace spectrum

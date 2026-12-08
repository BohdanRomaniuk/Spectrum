// Owns one instance of every effect, in remote-key order (key 1 = index 0,
// key 0 = index 9).
#pragma once

#include <stdint.h>

#include "Effects.h"

namespace spectrum {

const uint8_t kEffectCount = 10;

class EffectList {
 public:
  EffectList();

  void begin(uint16_t length);
  uint8_t count() const { return kEffectCount; }
  Effect& at(uint8_t index) { return *list_[index < kEffectCount ? index : 0]; }
  const Effect& at(uint8_t index) const { return *list_[index < kEffectCount ? index : 0]; }
  // Index of the effect with this name, or -1.
  int find(const char* name) const;

 private:
  VuGradientEffect vu_;
  VuRainbowEffect vuRainbow_;
  FiveStripesEffect fiveStripes_;
  ThreeStripesEffect threeStripes_;
  ColorFlashEffect colorFlash_;
  StrobeEffect strobe_;
  AmbientEffect ambient_;
  RunningEffect running_;
  SpectrumEffect spectrum_;
  RipplesEffect ripples_;
  Effect* list_[kEffectCount];
};

}  // namespace spectrum

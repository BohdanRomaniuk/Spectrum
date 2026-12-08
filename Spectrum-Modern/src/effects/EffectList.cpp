#include "EffectList.h"

#include <string.h>

namespace spectrum {

EffectList::EffectList() {
  list_[0] = &vu_;
  list_[1] = &vuRainbow_;
  list_[2] = &fiveStripes_;
  list_[3] = &threeStripes_;
  list_[4] = &colorFlash_;
  list_[5] = &strobe_;
  list_[6] = &ambient_;
  list_[7] = &running_;
  list_[8] = &spectrum_;
  list_[9] = &ripples_;
}

void EffectList::begin(uint16_t length) {
  for (uint8_t i = 0; i < kEffectCount; ++i) {
    list_[i]->begin(length);
    list_[i]->reset();
  }
}

int EffectList::find(const char* name) const {
  if (name == nullptr) return -1;
  for (uint8_t i = 0; i < kEffectCount; ++i) {
    if (strcmp(list_[i]->name(), name) == 0) return i;
  }
  return -1;
}

}  // namespace spectrum

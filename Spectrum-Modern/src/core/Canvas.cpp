#include "Canvas.h"

#include <string.h>

namespace spectrum {

void Canvas::fill(Rgb color) {
  for (uint16_t i = 0; i < size_; ++i) pixels_[i] = color;
}

void Canvas::fillRange(int from, int to, Rgb color) {
  if (from < 0) from = 0;
  if (to > static_cast<int>(size_)) to = size_;
  for (int i = from; i < to; ++i) pixels_[i] = color;
}

void Canvas::scaleAll(float factor) {
  for (uint16_t i = 0; i < size_; ++i) pixels_[i] = scaledF(pixels_[i], factor);
}

void Canvas::copyFrom(const Rgb* source) {
  if (source != nullptr && size_ > 0) memcpy(pixels_, source, sizeof(Rgb) * size_);
}

void Canvas::blend(const Rgb* from, const Rgb* to, float t) {
  for (uint16_t i = 0; i < size_; ++i) pixels_[i] = mix(from[i], to[i], t);
}

}  // namespace spectrum

// A thin, bounds-checked view over a strip's pixel buffer.
#pragma once

#include <stdint.h>

#include "Color.h"

namespace spectrum {

class Canvas {
 public:
  Canvas() : pixels_(nullptr), size_(0) {}
  Canvas(Rgb* pixels, uint16_t size) : pixels_(pixels), size_(size) {}

  uint16_t size() const { return size_; }
  Rgb* pixels() { return pixels_; }
  const Rgb* pixels() const { return pixels_; }

  Rgb get(int index) const { return inRange(index) ? pixels_[index] : kBlack; }
  void set(int index, Rgb color) {
    if (inRange(index)) pixels_[index] = color;
  }
  // Saturating additive blend, so overlapping light sources add up.
  void add(int index, Rgb color) {
    if (inRange(index)) pixels_[index] = addSaturating(pixels_[index], color);
  }
  // Keeps whichever is brighter per channel (used for "light on top of glow").
  void lighten(int index, Rgb color) {
    if (inRange(index)) pixels_[index] = brightest(pixels_[index], color);
  }

  void fill(Rgb color);
  void fillRange(int from, int to, Rgb color);  // [from, to), clipped to the strip
  void clear() { fill(kBlack); }
  void scaleAll(float factor);

  // Copies a whole frame; `source` must have size() pixels.
  void copyFrom(const Rgb* source);
  // this = mix(from, to, t) for every pixel.
  void blend(const Rgb* from, const Rgb* to, float t);

 private:
  bool inRange(int index) const { return index >= 0 && index < static_cast<int>(size_); }

  Rgb* pixels_;
  uint16_t size_;
};

}  // namespace spectrum

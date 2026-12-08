// Geometry helpers shared by the effects: bars that grow from the centre,
// from the edges or from one end, and equal segments.
#pragma once

#include <stdint.h>

namespace spectrum {

enum BarLayout : uint8_t {
  kBarCenter = 0,  // two bars growing outwards from the middle
  kBarEdges = 1,   // two bars growing inwards from both ends
  kBarSingle = 2,  // one bar from the first pixel to the last
};

// Calls fn(pixel, step, barLength, channel) for every pixel of the layout,
// where `step` counts from the origin of its bar (0 = origin) and `channel`
// is 0 for the first bar and 1 for the second. With an odd strip length the
// middle pixel belongs to both bars, so callers should combine with a
// maximum rather than overwrite.
template <typename Fn>
void forEachBarPixel(int length, uint8_t layout, Fn fn) {
  if (length <= 0) return;
  if (layout == kBarSingle) {
    for (int i = 0; i < length; ++i) fn(i, i, length, 0);
    return;
  }
  const int half = (length + 1) / 2;
  for (int j = 0; j < half; ++j) {
    if (layout == kBarCenter) {
      fn(half - 1 - j, j, half, 0);
      fn(length - half + j, j, half, 1);
    } else {
      fn(j, j, half, 0);
      fn(length - 1 - j, j, half, 1);
    }
  }
}

// Pixel range [first, last) of segment `index` when the strip is split into
// `count` nearly equal segments.
inline void segmentRange(int length, int count, int index, int& first, int& last) {
  first = length * index / count;
  last = length * (index + 1) / count;
}

// Position of a pixel in a mirrored layout: 0 in the middle of the strip,
// 1 at both ends.
inline float mirroredPosition(int pixel, int length) {
  if (length <= 1) return 0.0f;
  const float middle = 0.5f * static_cast<float>(length - 1);
  const float distance = static_cast<float>(pixel) - middle;
  return (distance < 0.0f ? -distance : distance) / middle;
}

}  // namespace spectrum

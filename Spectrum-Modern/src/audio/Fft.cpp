#include "Fft.h"

#include <cmath>

#include "../core/MathUtil.h"

namespace spectrum {

bool Fft::begin(size_t size) {
  if (size < 2 || (size & (size - 1)) != 0 || size > 65536) return false;
  size_ = size;

  unsigned bits = 0;
  while ((static_cast<size_t>(1) << bits) < size) ++bits;

  bitReverse_.assign(size, 0);
  for (size_t i = 0; i < size; ++i) {
    size_t reversed = 0;
    for (unsigned b = 0; b < bits; ++b) {
      if (i & (static_cast<size_t>(1) << b)) reversed |= static_cast<size_t>(1) << (bits - 1 - b);
    }
    bitReverse_[i] = static_cast<uint16_t>(reversed);
  }

  cos_.assign(size / 2, 0.0f);
  sin_.assign(size / 2, 0.0f);
  for (size_t k = 0; k < size / 2; ++k) {
    const float angle = 2.0f * kPi * static_cast<float>(k) / static_cast<float>(size);
    cos_[k] = std::cos(angle);
    sin_[k] = std::sin(angle);
  }
  return true;
}

void Fft::forward(float* re, float* im) const {
  const size_t n = size_;
  for (size_t i = 0; i < n; ++i) {
    const size_t j = bitReverse_[i];
    if (j > i) {
      float t = re[i];
      re[i] = re[j];
      re[j] = t;
      t = im[i];
      im[i] = im[j];
      im[j] = t;
    }
  }

  for (size_t length = 2; length <= n; length <<= 1) {
    const size_t half = length >> 1;
    const size_t step = n / length;
    for (size_t start = 0; start < n; start += length) {
      size_t twiddle = 0;
      for (size_t k = 0; k < half; ++k, twiddle += step) {
        // w = exp(-2*pi*i*k/length)
        const float wr = cos_[twiddle];
        const float wi = -sin_[twiddle];
        const size_t a = start + k;
        const size_t b = a + half;
        const float tr = re[b] * wr - im[b] * wi;
        const float ti = re[b] * wi + im[b] * wr;
        re[b] = re[a] - tr;
        im[b] = im[a] - ti;
        re[a] += tr;
        im[a] += ti;
      }
    }
  }
}

}  // namespace spectrum

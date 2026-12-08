// In-place iterative radix-2 FFT (decimation in time) for power-of-two sizes.
//
// Twiddle factors and the bit-reversal permutation are computed once in
// begin(), so a forward transform needs only multiplications and additions.
// At 1024 points it takes well under a millisecond on a 240 MHz ESP32, which
// is a small fraction of the 11.6 ms between analysis frames.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <vector>

namespace spectrum {

class Fft {
 public:
  Fft() : size_(0) {}

  // `size` must be a power of two >= 2. Returns false otherwise.
  bool begin(size_t size);
  size_t size() const { return size_; }

  // Forward transform of `re` + i*`im` (each `size()` long), in place.
  void forward(float* re, float* im) const;

 private:
  size_t size_;
  std::vector<uint16_t> bitReverse_;
  std::vector<float> cos_;
  std::vector<float> sin_;
};

}  // namespace spectrum

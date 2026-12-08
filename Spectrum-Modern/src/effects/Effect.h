// Interface of a light effect.
//
// An effect describes itself with a static descriptor (name, variants and
// adjustable parameters) and draws one frame at a time from the latest audio
// analysis. Effects never talk to hardware and never allocate memory after
// begin(), so they run unchanged on the ESP32 and in the PC preview tool.
//
// Every effect exposes up to two parameters at a time on the remote's arrow
// keys: the horizontal pair (left/right) and the vertical pair (up/down). The
// descriptor maps each variant to the two parameters it uses, so a variant
// can reuse a parameter of another variant or have its own.
#pragma once

#include <stdint.h>

#include "../audio/AudioFrame.h"
#include "../core/Canvas.h"
#include "../core/MathUtil.h"

namespace spectrum {

const uint8_t kMaxParams = 6;
const uint8_t kMaxVariants = 5;

struct ParamSpec {
  const char* name;
  int16_t min;
  int16_t max;
  int16_t step;
  int16_t def;
  bool wraps;  // stepping past one end continues at the other (hues)
};

enum class Axis : uint8_t {
  Horizontal = 0,  // left / right keys
  Vertical = 1,    // up / down keys
};

struct EffectDescriptor {
  const char* name;
  uint8_t variantCount;
  const char* const* variantNames;
  uint8_t paramCount;
  const ParamSpec* params;
  // Two entries per variant: parameter index on the horizontal axis, then on
  // the vertical axis.
  const uint8_t* axes;
  bool soundReactive;
};

struct FrameContext {
  uint32_t nowMs;
  float dt;               // seconds since the previous frame
  uint8_t variant;
  const int16_t* params;  // descriptor().paramCount values, already in range
  float glow;             // brightness of the background for unlit pixels (0..1)
  Random* random;
};

class Effect {
 public:
  explicit Effect(const EffectDescriptor& descriptor) : descriptor_(descriptor), length_(0) {}
  virtual ~Effect() {}

  const EffectDescriptor& descriptor() const { return descriptor_; }
  const char* name() const { return descriptor_.name; }
  uint8_t variantCount() const { return descriptor_.variantCount; }
  const char* variantName(uint8_t variant) const {
    return variant < descriptor_.variantCount ? descriptor_.variantNames[variant] : "?";
  }
  uint8_t paramCount() const { return descriptor_.paramCount; }
  const ParamSpec& param(uint8_t index) const { return descriptor_.params[index]; }
  uint8_t axisParam(uint8_t variant, Axis axis) const {
    if (variant >= descriptor_.variantCount) variant = 0;
    return descriptor_.axes[variant * 2 + static_cast<uint8_t>(axis)];
  }

  // Called once at start-up with the strip length; allocates buffers.
  virtual void begin(uint16_t length) { length_ = length; }
  // Called whenever the effect becomes visible or its variant changes.
  virtual void reset() {}
  virtual void render(Canvas& canvas, const AudioFrame& audio, const FrameContext& context) = 0;

 protected:
  uint16_t length() const { return length_; }

 private:
  const EffectDescriptor& descriptor_;
  uint16_t length_;
};

}  // namespace spectrum

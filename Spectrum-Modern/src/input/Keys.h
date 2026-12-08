// Logical keys of the 17-key infrared remote and the events built from them.
//
// The enum order is also the order in which keys are taught in learn mode and
// the order of the code tables, so it must not change without bumping the
// keymap record version.
#pragma once

#include <stdint.h>

namespace spectrum {

enum class Key : uint8_t {
  None = 0,
  Up,
  Down,
  Left,
  Right,
  Ok,
  Num1,
  Num2,
  Num3,
  Num4,
  Num5,
  Num6,
  Num7,
  Num8,
  Num9,
  Num0,
  Star,
  Hash,
};

const uint8_t kKeyCount = 17;  // real keys, without Key::None

// Key at position `index` (0..kKeyCount-1) in learning order.
Key keyAt(uint8_t index);
// Position of a real key in learning order, or -1 for Key::None.
int keyIndex(Key key);
const char* keyName(Key key);
// Accepts the names printed by keyName() ("up", "ok", "1", "star", "*" ...).
bool keyFromName(const char* name, Key& out);
// 1..9 and 0 for the digit keys, -1 for every other key.
int keyDigit(Key key);

enum class KeyPhase : uint8_t {
  Press = 0,    // first frame of a key press
  Hold = 1,     // the key is still held (sent about nine times per second)
  Release = 2,  // the remote stopped repeating
};

struct KeyEvent {
  Key key;
  KeyPhase phase;
  uint32_t holdMs;  // time since the press
};

}  // namespace spectrum

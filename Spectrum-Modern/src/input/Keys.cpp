#include "Keys.h"

#include <string.h>

namespace spectrum {

namespace {

const char* const kNames[kKeyCount] = {
    "up", "down", "left", "right", "ok", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "star", "hash",
};

}  // namespace

Key keyAt(uint8_t index) { return index < kKeyCount ? static_cast<Key>(index + 1) : Key::None; }

int keyIndex(Key key) {
  const int value = static_cast<int>(key);
  return (value >= 1 && value <= kKeyCount) ? value - 1 : -1;
}

const char* keyName(Key key) {
  const int index = keyIndex(key);
  return index >= 0 ? kNames[index] : "none";
}

bool keyFromName(const char* name, Key& out) {
  if (name == nullptr) return false;
  if (strcmp(name, "*") == 0) {
    out = Key::Star;
    return true;
  }
  if (strcmp(name, "#") == 0) {
    out = Key::Hash;
    return true;
  }
  for (uint8_t i = 0; i < kKeyCount; ++i) {
    if (strcmp(name, kNames[i]) == 0) {
      out = keyAt(i);
      return true;
    }
  }
  return false;
}

int keyDigit(Key key) {
  if (key >= Key::Num1 && key <= Key::Num9) return static_cast<int>(key) - static_cast<int>(Key::Num1) + 1;
  if (key == Key::Num0) return 0;
  return -1;
}

}  // namespace spectrum

#include "NvsStorage.h"

#if defined(ARDUINO_ARCH_ESP32)

#include <Arduino.h>
#include <Preferences.h>

namespace spectrum {

namespace {

Preferences gPreferences;
bool gOpen = false;

}  // namespace

bool NvsStorage::begin(const char* name) {
  gOpen = gPreferences.begin(name, false);
  return gOpen;
}

size_t NvsStorage::read(const char* key, void* buffer, size_t capacity) {
  // isKey() avoids the error log that a missing key would print on first boot.
  if (!gOpen || !gPreferences.isKey(key)) return 0;
  const size_t length = gPreferences.getBytesLength(key);
  if (length == 0 || length > capacity) return 0;
  return gPreferences.getBytes(key, buffer, capacity);
}

bool NvsStorage::write(const char* key, const void* data, size_t length) {
  return gOpen && gPreferences.putBytes(key, data, length) == length;
}

bool NvsStorage::erase(const char* key) {
  if (!gOpen) return false;
  return !gPreferences.isKey(key) || gPreferences.remove(key);
}

}  // namespace spectrum

#endif  // ARDUINO_ARCH_ESP32

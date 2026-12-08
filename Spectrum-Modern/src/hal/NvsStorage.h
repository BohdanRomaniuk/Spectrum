// Key/value storage in the ESP32's NVS flash partition (via Preferences).
// NVS spreads writes over the partition, so saving the settings a few times
// a day does not wear the flash out in any realistic lifetime.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../core/Persist.h"

namespace spectrum {

class NvsStorage : public KeyValueStore {
 public:
  bool begin(const char* name);
  size_t read(const char* key, void* buffer, size_t capacity) override;
  bool write(const char* key, const void* data, size_t length) override;
  bool erase(const char* key) override;
};

}  // namespace spectrum

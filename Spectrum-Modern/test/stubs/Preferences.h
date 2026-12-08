#pragma once
#include <stddef.h>
#include <stdint.h>
class Preferences {
 public:
  bool begin(const char* name, bool readOnly = false, const char* partitionLabel = NULL);
  void end();
  bool remove(const char* key);
  bool isKey(const char* key);
  size_t putBytes(const char* key, const void* value, size_t length);
  size_t getBytesLength(const char* key);
  size_t getBytes(const char* key, void* buffer, size_t maxLength);
};

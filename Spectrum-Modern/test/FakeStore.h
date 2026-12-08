// In-memory KeyValueStore for the tests (the firmware uses NVS).
#pragma once

#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "../src/core/Persist.h"

namespace test {

class FakeStore : public spectrum::KeyValueStore {
 public:
  FakeStore() : writes(0), failWrites(false) {}

  size_t read(const char* key, void* buffer, size_t capacity) override {
    std::map<std::string, std::vector<uint8_t> >::const_iterator it = data_.find(key);
    if (it == data_.end() || it->second.size() > capacity) return 0;
    if (!it->second.empty()) memcpy(buffer, it->second.data(), it->second.size());
    return it->second.size();
  }
  bool write(const char* key, const void* data, size_t length) override {
    ++writes;
    if (failWrites) return false;
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    data_[key] = std::vector<uint8_t>(bytes, bytes + length);
    return true;
  }
  bool erase(const char* key) override { return data_.erase(key) > 0; }

  size_t size(const char* key) const {
    std::map<std::string, std::vector<uint8_t> >::const_iterator it = data_.find(key);
    return it == data_.end() ? 0 : it->second.size();
  }
  std::vector<uint8_t> raw(const char* key) const {
    std::map<std::string, std::vector<uint8_t> >::const_iterator it = data_.find(key);
    return it == data_.end() ? std::vector<uint8_t>() : it->second;
  }
  void setRaw(const char* key, const std::vector<uint8_t>& bytes) { data_[key] = bytes; }

  int writes;
  bool failWrites;

 private:
  std::map<std::string, std::vector<uint8_t> > data_;
};

}  // namespace test

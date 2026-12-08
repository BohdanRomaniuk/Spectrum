#include "RemoteKeymap.h"

#include <string.h>

namespace spectrum {

namespace {

const uint16_t kBuiltInAddress = 0x00;

// Command bytes in learning order: up, down, left, right, ok, 1-9, 0, *, #.
const uint8_t kWavgatCommands[kKeyCount] = {
    0x18, 0x52, 0x08, 0x5A, 0x1C, 0x45, 0x46, 0x47, 0x44, 0x40, 0x43, 0x07, 0x15, 0x09, 0x19, 0x16, 0x0D,
};
const uint8_t kKeyesCommands[kKeyCount] = {
    0x46, 0x15, 0x44, 0x43, 0x40, 0x16, 0x19, 0x0D, 0x0C, 0x18, 0x5E, 0x08, 0x1C, 0x5A, 0x52, 0x42, 0x4A,
};

const char* const kLayoutNames[kRemoteLayoutCount] = {"wavgat", "keyes", "learned"};

}  // namespace

const char* remoteLayoutName(RemoteLayout layout) {
  const uint8_t index = static_cast<uint8_t>(layout);
  return index < kRemoteLayoutCount ? kLayoutNames[index] : "?";
}

bool remoteLayoutFromName(const char* name, RemoteLayout& out) {
  if (name == nullptr) return false;
  for (uint8_t i = 0; i < kRemoteLayoutCount; ++i) {
    if (strcmp(name, kLayoutNames[i]) == 0) {
      out = static_cast<RemoteLayout>(i);
      return true;
    }
  }
  return false;
}

RemoteKeymap::RemoteKeymap() : learning_(false), learnIndex_(0) {
  memset(&data_, 0, sizeof(data_));
  memset(pending_, 0, sizeof(pending_));
  data_.layout = static_cast<uint8_t>(RemoteLayout::Wavgat);
}

void RemoteKeymap::setLayout(RemoteLayout layout) {
  if (layout == RemoteLayout::Learned && !learnedComplete()) return;
  if (static_cast<uint8_t>(layout) >= kRemoteLayoutCount) return;
  data_.layout = static_cast<uint8_t>(layout);
}

Key RemoteKeymap::lookup(uint16_t address, uint8_t command) const {
  switch (layout()) {
    case RemoteLayout::Wavgat:
    case RemoteLayout::Keyes: {
      if (address != kBuiltInAddress) return Key::None;
      const uint8_t* table = layout() == RemoteLayout::Wavgat ? kWavgatCommands : kKeyesCommands;
      for (uint8_t i = 0; i < kKeyCount; ++i) {
        if (table[i] == command) return keyAt(i);
      }
      return Key::None;
    }
    case RemoteLayout::Learned: {
      const uint32_t code = encode(address, command);
      for (uint8_t i = 0; i < kKeyCount && i < data_.learned; ++i) {
        if (data_.codes[i] == code) return keyAt(i);
      }
      return Key::None;
    }
  }
  return Key::None;
}

void RemoteKeymap::startLearning() {
  learning_ = true;
  learnIndex_ = 0;
  memset(pending_, 0, sizeof(pending_));
}

LearnResult RemoteKeymap::learn(uint16_t address, uint8_t command, bool repeat) {
  if (!learning_ || repeat) return LearnResult::Ignored;
  const uint32_t code = encode(address, command);
  for (uint8_t i = 0; i < learnIndex_; ++i) {
    if (pending_[i] == code) return LearnResult::Duplicate;
  }
  pending_[learnIndex_++] = code;
  if (learnIndex_ < kKeyCount) return LearnResult::Accepted;

  memcpy(data_.codes, pending_, sizeof(data_.codes));
  data_.learned = kKeyCount;
  data_.layout = static_cast<uint8_t>(RemoteLayout::Learned);
  learning_ = false;
  return LearnResult::Finished;
}

void RemoteKeymap::clearLearned() {
  memset(data_.codes, 0, sizeof(data_.codes));
  data_.learned = 0;
  if (layout() == RemoteLayout::Learned) data_.layout = static_cast<uint8_t>(RemoteLayout::Wavgat);
}

void RemoteKeymap::setData(const RemoteKeymapData& data) {
  data_ = data;
  if (data_.learned > kKeyCount) data_.learned = 0;
  if (data_.layout >= kRemoteLayoutCount) data_.layout = static_cast<uint8_t>(RemoteLayout::Wavgat);
  if (layout() == RemoteLayout::Learned && !learnedComplete()) {
    data_.layout = static_cast<uint8_t>(RemoteLayout::Wavgat);
  }
}

}  // namespace spectrum

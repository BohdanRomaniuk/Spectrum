// Translation of NEC codes into logical keys.
//
// Two common 17-key remotes are built in. Both send NEC address 0x00 but
// place the commands differently:
//
//   key    WAVGAT  KEYES          key    WAVGAT  KEYES
//   up      0x18   0x46           5       0x40   0x18
//   down    0x52   0x15           6       0x43   0x5E
//   left    0x08   0x44           7       0x07   0x08
//   right   0x5A   0x43           8       0x15   0x1C
//   ok      0x1C   0x40           9       0x09   0x5A
//   1       0x45   0x16           0       0x19   0x52
//   2       0x46   0x19           *       0x16   0x42
//   3       0x47   0x0D           #       0x0D   0x4A
//   4       0x44   0x0C
//
// Any other NEC remote can be taught: in learn mode the user presses the 17
// keys in the order of the Key enum and the codes are stored in flash.
#pragma once

#include <stdint.h>

#include "Keys.h"

namespace spectrum {

enum class RemoteLayout : uint8_t {
  Wavgat = 0,
  Keyes = 1,
  Learned = 2,
};
const uint8_t kRemoteLayoutCount = 3;
const char* remoteLayoutName(RemoteLayout layout);
bool remoteLayoutFromName(const char* name, RemoteLayout& out);

// Persisted part of the keymap (stored as a versioned record).
struct RemoteKeymapData {
  uint8_t layout;   // RemoteLayout
  uint8_t learned;  // number of valid entries in `codes` (kKeyCount when complete)
  uint8_t reserved[2];
  uint32_t codes[kKeyCount];  // (address << 8 | command) + 1, 0 = empty
};

enum class LearnResult : uint8_t {
  Ignored = 0,    // not learning, or a repeat code
  Accepted = 1,   // code stored, waiting for the next key
  Duplicate = 2,  // this code is already used by an earlier key
  Finished = 3,   // last key stored; the learned layout is now active
};

class RemoteKeymap {
 public:
  RemoteKeymap();

  void setLayout(RemoteLayout layout);
  RemoteLayout layout() const { return static_cast<RemoteLayout>(data_.layout); }
  bool learnedComplete() const { return data_.learned >= kKeyCount; }

  // Key for a received code, Key::None if unknown.
  Key lookup(uint16_t address, uint8_t command) const;

  void startLearning();
  void cancelLearning() { learning_ = false; }
  bool learning() const { return learning_; }
  // Key that learn mode expects next (Key::None when not learning).
  Key expectedKey() const { return learning_ ? keyAt(learnIndex_) : Key::None; }
  uint8_t learnIndex() const { return learnIndex_; }
  LearnResult learn(uint16_t address, uint8_t command, bool repeat);
  void clearLearned();

  const RemoteKeymapData& data() const { return data_; }
  // Loads persisted data; invalid content falls back to the WAVGAT layout.
  void setData(const RemoteKeymapData& data);

 private:
  static uint32_t encode(uint16_t address, uint8_t command) {
    return ((static_cast<uint32_t>(address) << 8) | command) + 1u;
  }

  RemoteKeymapData data_;
  bool learning_;
  uint8_t learnIndex_;
  uint32_t pending_[kKeyCount];
};

}  // namespace spectrum

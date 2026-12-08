// Versioned, checksummed records on top of a simple key/value store.
//
// Every persisted structure (settings, IR codes, noise calibration) is stored
// as: magic (4 bytes) | version (2) | payload length (2) | payload | CRC-32 (4).
// A record that fails any check is ignored and the caller falls back to
// defaults, so a firmware update that changes a structure can never load
// garbage into the device.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace spectrum {

uint32_t crc32(const void* data, size_t length, uint32_t seed = 0);

// Abstract key/value storage. On the ESP32 it is backed by NVS (Preferences),
// in the host tests by an in-memory map.
class KeyValueStore {
 public:
  virtual ~KeyValueStore() {}
  // Reads at most `capacity` bytes; returns the number of bytes read (0 = missing).
  virtual size_t read(const char* key, void* buffer, size_t capacity) = 0;
  virtual bool write(const char* key, const void* data, size_t length) = 0;
  virtual bool erase(const char* key) = 0;
};

const size_t kRecordOverhead = 12;
const size_t kMaxRecordPayload = 512;

bool saveRecord(KeyValueStore& store, const char* key, uint32_t magic, uint16_t version, const void* payload,
                size_t length);
// Returns true only if the record exists, matches magic/version/length and the CRC.
bool loadRecord(KeyValueStore& store, const char* key, uint32_t magic, uint16_t version, void* payload,
                size_t length);

}  // namespace spectrum

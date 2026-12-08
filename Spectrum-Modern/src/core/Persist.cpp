#include "Persist.h"

#include <string.h>

namespace spectrum {

uint32_t crc32(const void* data, size_t length, uint32_t seed) {
  // Bitwise CRC-32 (IEEE 802.3, reflected). Records are tiny and written
  // rarely, so a table-free implementation is the better trade-off here.
  const uint8_t* bytes = static_cast<const uint8_t*>(data);
  uint32_t crc = ~seed;
  for (size_t i = 0; i < length; ++i) {
    crc ^= bytes[i];
    for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

namespace {

void putU16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v);
  p[1] = static_cast<uint8_t>(v >> 8);
}

void putU32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
}

uint16_t getU16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }

uint32_t getU32(const uint8_t* p) {
  uint32_t v = 0;
  for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(p[i]) << (8 * i);
  return v;
}

}  // namespace

bool saveRecord(KeyValueStore& store, const char* key, uint32_t magic, uint16_t version, const void* payload,
                size_t length) {
  if (length > kMaxRecordPayload) return false;
  uint8_t buffer[kMaxRecordPayload + kRecordOverhead];
  putU32(buffer, magic);
  putU16(buffer + 4, version);
  putU16(buffer + 6, static_cast<uint16_t>(length));
  memcpy(buffer + 8, payload, length);
  putU32(buffer + 8 + length, crc32(buffer, 8 + length));
  return store.write(key, buffer, length + kRecordOverhead);
}

bool loadRecord(KeyValueStore& store, const char* key, uint32_t magic, uint16_t version, void* payload,
                size_t length) {
  if (length > kMaxRecordPayload) return false;
  uint8_t buffer[kMaxRecordPayload + kRecordOverhead];
  const size_t got = store.read(key, buffer, sizeof(buffer));
  if (got != length + kRecordOverhead) return false;
  if (getU32(buffer) != magic || getU16(buffer + 4) != version || getU16(buffer + 6) != length) return false;
  if (getU32(buffer + 8 + length) != crc32(buffer, 8 + length)) return false;
  memcpy(payload, buffer + 8, length);
  return true;
}

}  // namespace spectrum

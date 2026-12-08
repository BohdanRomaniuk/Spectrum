// Minimal PNG writer for the preview tool: 8-bit RGB, no compression
// (zlib "stored" blocks), so it needs no library. The files are larger
// than necessary but open in every image viewer.
#pragma once

#include <stdint.h>
#include <stdio.h>

#include <vector>

#include "../../src/core/Persist.h"

namespace preview {

class Image {
 public:
  Image(int width, int height) : width_(width), height_(height), rgb_(static_cast<size_t>(width * height * 3), 0) {}
  int width() const { return width_; }
  int height() const { return height_; }
  void set(int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
    uint8_t* p = &rgb_[static_cast<size_t>((y * width_ + x) * 3)];
    p[0] = r;
    p[1] = g;
    p[2] = b;
  }
  void get(int x, int y, uint8_t& r, uint8_t& g, uint8_t& b) const {
    r = g = b = 0;
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
    const uint8_t* p = &rgb_[static_cast<size_t>((y * width_ + x) * 3)];
    r = p[0];
    g = p[1];
    b = p[2];
  }
  void fillRect(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    for (int j = y; j < y + h; ++j) {
      for (int i = x; i < x + w; ++i) set(i, j, r, g, b);
    }
  }
  bool writePng(const char* path) const;

 private:
  int width_;
  int height_;
  std::vector<uint8_t> rgb_;
};

namespace detail {

inline void putBe32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(static_cast<uint8_t>(v >> 24));
  out.push_back(static_cast<uint8_t>(v >> 16));
  out.push_back(static_cast<uint8_t>(v >> 8));
  out.push_back(static_cast<uint8_t>(v));
}

inline void writeChunk(FILE* file, const char* type, const std::vector<uint8_t>& data) {
  std::vector<uint8_t> chunk;
  putBe32(chunk, static_cast<uint32_t>(data.size()));
  for (int i = 0; i < 4; ++i) chunk.push_back(static_cast<uint8_t>(type[i]));
  chunk.insert(chunk.end(), data.begin(), data.end());
  // The CRC covers the type and the data; PNG uses the same CRC-32 as the
  // firmware's records.
  putBe32(chunk, spectrum::crc32(&chunk[4], chunk.size() - 4));
  fwrite(chunk.data(), 1, chunk.size(), file);
}

}  // namespace detail

inline bool Image::writePng(const char* path) const {
  FILE* file = fopen(path, "wb");
  if (file == nullptr) return false;
  static const uint8_t kSignature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  fwrite(kSignature, 1, sizeof(kSignature), file);

  std::vector<uint8_t> header;
  detail::putBe32(header, static_cast<uint32_t>(width_));
  detail::putBe32(header, static_cast<uint32_t>(height_));
  header.push_back(8);  // bits per channel
  header.push_back(2);  // colour type: RGB
  header.push_back(0);  // compression: deflate
  header.push_back(0);  // filter method
  header.push_back(0);  // no interlace
  detail::writeChunk(file, "IHDR", header);

  // Scanlines, each preceded by filter type 0.
  std::vector<uint8_t> raw;
  raw.reserve(static_cast<size_t>(height_) * (static_cast<size_t>(width_) * 3 + 1));
  for (int y = 0; y < height_; ++y) {
    raw.push_back(0);
    const uint8_t* row = &rgb_[static_cast<size_t>(y * width_ * 3)];
    raw.insert(raw.end(), row, row + width_ * 3);
  }

  // zlib stream of stored blocks.
  std::vector<uint8_t> z;
  z.push_back(0x78);
  z.push_back(0x01);
  size_t offset = 0;
  do {
    const size_t length = raw.size() - offset > 65535 ? 65535 : raw.size() - offset;
    const bool last = offset + length == raw.size();
    z.push_back(last ? 1 : 0);
    z.push_back(static_cast<uint8_t>(length));
    z.push_back(static_cast<uint8_t>(length >> 8));
    z.push_back(static_cast<uint8_t>(~length));
    z.push_back(static_cast<uint8_t>(~length >> 8));
    z.insert(z.end(), raw.begin() + static_cast<long>(offset), raw.begin() + static_cast<long>(offset + length));
    offset += length;
  } while (offset < raw.size());
  uint32_t a = 1;
  uint32_t b = 0;
  for (size_t i = 0; i < raw.size(); ++i) {
    a = (a + raw[i]) % 65521u;
    b = (b + a) % 65521u;
  }
  detail::putBe32(z, (b << 16) | a);
  detail::writeChunk(file, "IDAT", z);
  detail::writeChunk(file, "IEND", std::vector<uint8_t>());
  return fclose(file) == 0;
}

}  // namespace preview

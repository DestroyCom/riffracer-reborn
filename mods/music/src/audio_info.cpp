#include "audio_info.h"

namespace mod::audio {

namespace {

unsigned byteAt(const std::string& s, size_t i) { return static_cast<unsigned char>(s[i]); }

uint32_t le32(const std::string& s, size_t i) {
  return byteAt(s, i) | byteAt(s, i + 1) << 8 | byteAt(s, i + 2) << 16 | static_cast<uint32_t>(byteAt(s, i + 3)) << 24;
}

Format flacFormat(const Reader& read, uint64_t at) {
  // "fLaC", then the first metadata block, which is always STREAMINFO (type 0): sample rate
  // in its bits 80..99, channel count minus one in bits 100..102.
  const std::string s = read(at, 8 + 13);
  if (s.size() < 8 + 13 || s.compare(0, 4, "fLaC") != 0 || (byteAt(s, 4) & 0x7f) != 0) return {};
  return {byteAt(s, 8 + 10) << 12 | byteAt(s, 8 + 11) << 4 | byteAt(s, 8 + 12) >> 4,
          ((byteAt(s, 8 + 12) >> 1) & 7) + 1};
}

Format wavFormat(const Reader& read) {
  const std::string head = read(0, 12);
  if (head.size() < 12 || head.compare(0, 4, "RIFF") != 0 || head.compare(8, 4, "WAVE") != 0) return {};
  uint64_t at = 12;
  for (int chunks = 0; chunks < 1000; ++chunks) {  // a WAV file has a handful of chunks
    const std::string chunk = read(at, 8 + 16);
    if (chunk.size() < 8) return {};
    const uint32_t size = le32(chunk, 4);
    if (chunk.compare(0, 4, "fmt ") == 0) {
      if (size < 16 || chunk.size() < 8 + 16) return {};
      return {le32(chunk, 8 + 4), byteAt(chunk, 8 + 2) | byteAt(chunk, 8 + 3) << 8};
    }
    at += 8 + static_cast<uint64_t>(size) + (size & 1);  // 64-bit: no wrap; chunks are padded to an even size
  }
  return {};
}

}  // namespace

Format format(const Reader& read) {
  const std::string s = read(0, 10);
  if (s.size() >= 10 && s.compare(0, 3, "ID3") == 0) {
    // ID3v2 tag: 10-byte header, syncsafe size, plus a 10-byte footer when flagged.
    const uint64_t size = (byteAt(s, 6) & 0x7f) << 21 | (byteAt(s, 7) & 0x7f) << 14 | (byteAt(s, 8) & 0x7f) << 7 |
                          (byteAt(s, 9) & 0x7f);
    return flacFormat(read, 10 + size + ((byteAt(s, 5) & 0x10) ? 10 : 0));
  }
  if (s.compare(0, 4, "fLaC") == 0) return flacFormat(read, 0);
  return wavFormat(read);
}

Format format(const std::string& bytes) {
  return format([&](uint64_t offset, size_t size) {
    return offset >= bytes.size() ? std::string() : bytes.substr(static_cast<size_t>(offset), size);
  });
}

}  // namespace mod::audio

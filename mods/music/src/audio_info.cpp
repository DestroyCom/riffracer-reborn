#include "audio_info.h"

namespace mod::audio {

namespace {

unsigned byteAt(const std::string& s, size_t i) { return static_cast<unsigned char>(s[i]); }

unsigned le32(const std::string& s, size_t i) {
  return byteAt(s, i) | byteAt(s, i + 1) << 8 | byteAt(s, i + 2) << 16 | byteAt(s, i + 3) << 24;
}

unsigned flacRate(const std::string& s, size_t at) {
  // "fLaC", then the first metadata block, which is always STREAMINFO (type 0).
  if (s.compare(at, 4, "fLaC") != 0 || s.size() < at + 8 + 13 || (byteAt(s, at + 4) & 0x7f) != 0) return 0;
  const size_t info = at + 8;
  return byteAt(s, info + 10) << 12 | byteAt(s, info + 11) << 4 | byteAt(s, info + 12) >> 4;
}

unsigned wavRate(const std::string& s) {
  if (s.size() < 12 || s.compare(0, 4, "RIFF") != 0 || s.compare(8, 4, "WAVE") != 0) return 0;
  size_t at = 12;
  while (at + 8 <= s.size()) {
    const unsigned size = le32(s, at + 4);
    if (s.compare(at, 4, "fmt ") == 0) return size >= 16 && at + 16 <= s.size() ? le32(s, at + 12) : 0;
    at += 8 + static_cast<size_t>(size) + (size & 1);  // chunks are padded to an even size
  }
  return 0;
}

}  // namespace

unsigned sampleRate(const std::string& s) {
  if (s.size() >= 10 && s.compare(0, 3, "ID3") == 0) {
    // ID3v2 tag: 10-byte header, syncsafe size, plus a 10-byte footer when flagged.
    const size_t size = (byteAt(s, 6) & 0x7f) << 21 | (byteAt(s, 7) & 0x7f) << 14 | (byteAt(s, 8) & 0x7f) << 7 |
                        (byteAt(s, 9) & 0x7f);
    const size_t at = 10 + size + ((byteAt(s, 5) & 0x10) ? 10 : 0);
    return at < s.size() ? flacRate(s, at) : 0;
  }
  if (s.compare(0, 4, "fLaC") == 0) return flacRate(s, 0);
  return wavRate(s);
}

}  // namespace mod::audio

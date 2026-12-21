// Sample rate and channel count of FLAC and WAV files from their headers (portable,
// unit-tested natively). The game cannot read mono songs: the mod hands it a stereo copy
// (see resample.h).
#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace mod::audio {

// Reads up to `size` bytes at `offset` of a file (fewer at its end, empty on error).
using Reader = std::function<std::string(uint64_t offset, size_t size)>;

struct Format {
  unsigned rate = 0;      // Hz
  unsigned channels = 0;  // 1: mono
};

// Format of a FLAC (STREAMINFO, after an optional ID3v2 tag) or WAV (fmt chunk, after any
// other chunks) file; zeros when unknown (other formats, truncated or invalid data).
Format format(const Reader& read);
// Same, from the first bytes of a file held in memory.
Format format(const std::string& firstBytes);

}  // namespace mod::audio

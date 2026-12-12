// Sample rate of FLAC and WAV files from their headers (portable, unit-tested natively).
// The game mis-analyses songs above 44.1 kHz: the mod hands it a resampled copy (see resample.h).
#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace mod::audio {

// Reads up to `size` bytes at `offset` of a file (fewer at its end, empty on error).
using Reader = std::function<std::string(uint64_t offset, size_t size)>;

// Sample rate in Hz of a FLAC (STREAMINFO, after an optional ID3v2 tag) or WAV (fmt chunk,
// after any other chunks) file; 0 when unknown (other formats, truncated or invalid data).
unsigned sampleRate(const Reader& read);
// Same, from the first bytes of a file held in memory.
unsigned sampleRate(const std::string& firstBytes);

}  // namespace mod::audio

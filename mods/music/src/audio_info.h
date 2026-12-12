// Sample rate of FLAC and WAV files from their first bytes (portable, unit-tested natively).
// The game mis-analyses songs above 44.1 kHz: the mod hands it a resampled copy (see resample.h).
#pragma once

#include <string>

namespace mod::audio {

// Sample rate in Hz of a FLAC (STREAMINFO, after an optional ID3v2 tag) or WAV (fmt chunk)
// file, from its first bytes; 0 when unknown (other formats, truncated or invalid data).
unsigned sampleRate(const std::string& firstBytes);

}  // namespace mod::audio

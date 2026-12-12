// Songs above 44.1 kHz, resampled for the game (it mis-analyses them, see ReRiff's issue #2).
// Opt-in: [audio] resample=1, set on the settings page, which also installs ffmpeg.
#pragma once

#include <optional>
#include <string>

namespace mod::audio {

// For a FLAC or WAV file above 44.1 kHz, when resampling is on and ffmpeg is installed: a
// 44.1 kHz copy in the cache (riffracer-reborn-cache\resampled-<key>.<ext>, made once per file
// version with "ffmpeg -i <in> -ar 44100 <out>"). Nothing for any other file, or when the
// conversion fails (logged): the game then opens the original. Blocks while converting.
std::optional<std::wstring> resampled(const std::wstring& path);

// True for names ending in .flac or .wav (the formats that carry high sample rates).
bool mayNeedResampling(const wchar_t* name);

}  // namespace mod::audio

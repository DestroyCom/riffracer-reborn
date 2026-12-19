// Mono songs, handed to the game as stereo copies: the game cannot read mono files ("Failed
// to convert file to PCM samples", any sample rate; checked in game, Dec 2026).
// Opt-in: [audio] mono_to_stereo=1, set on the settings page, which also installs ffmpeg.
#pragma once

#include <optional>
#include <string>

namespace mod::audio {

// For a mono FLAC or WAV file, when the option is on and ffmpeg is installed: a stereo copy
// in the cache (riffracer-reborn-cache\stereo-<key>.<ext>, made once per file version, whatever
// name the file is opened by, with "ffmpeg -i <in> -ac 2 <out>", same sample rate). Nothing for
// any other file, or when the conversion fails (logged): the game then opens the original.
// Blocks while converting.
std::optional<std::wstring> stereoCopy(const std::wstring& path);

// True for names ending in .flac or .wav (the formats whose channel count the mod reads).
bool mayBeMono(const wchar_t* name);

}  // namespace mod::audio

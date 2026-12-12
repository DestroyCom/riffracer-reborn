// Tools of the YouTube source, kept next to the game in riffracer-reborn-tools\:
// yt-dlp.exe (fetches the songs) and ffmpeg.exe (converts them to MP3).
#pragma once

#include <functional>
#include <string>

namespace mod::youtube::tools {

std::wstring ytdlp();   // <toolsDir>yt-dlp.exe
std::wstring ffmpeg();  // <toolsDir>ffmpeg.exe
// Both tools are present.
bool installed();
// Runs "yt-dlp -U" when it was not run today (YouTube changes often: an old yt-dlp stops
// working). The date of the last update is kept in <toolsDir>last-update.txt.
void updateIfDue();
// Runs "yt-dlp -U" now (the "Update tools" button). Returns false if yt-dlp cannot run.
bool update();
// Version printed by "yt-dlp --version", empty when it cannot run.
std::wstring version();

// Downloads the missing tools, checks them against the SHA-256 published with the release
// and extracts ffmpeg.exe with Windows' tar.exe. From GitHub (yt-dlp releases, yt-dlp's
// FFmpeg builds), or from [youtube] tools_url when set. `progress` receives short status
// lines. One installation at a time; on failure nothing is left in the tools folder.
bool install(const std::function<void(const std::wstring&)>& progress, std::string& error);
// Same, ffmpeg alone (resampling of songs above 44.1 kHz, without YouTube).
bool installFfmpeg(const std::function<void(const std::wstring&)>& progress, std::string& error);

}  // namespace mod::youtube::tools

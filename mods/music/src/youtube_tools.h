// Tools of the YouTube source, kept next to the game in riffracer-reborn-tools\:
// yt-dlp.exe (fetches the songs) and ffmpeg.exe (converts them to MP3).
#pragma once

#include <string>

namespace mod::youtube::tools {

std::wstring ytdlp();   // <toolsDir>yt-dlp.exe
std::wstring ffmpeg();  // <toolsDir>ffmpeg.exe
// Both tools are present.
bool installed();
// Runs "yt-dlp -U" when it was not run today (YouTube changes often: an old yt-dlp stops
// working). The date of the last update is kept in <toolsDir>last-update.txt.
void updateIfDue();
// Version printed by "yt-dlp --version", empty when it cannot run.
std::wstring version();

}  // namespace mod::youtube::tools

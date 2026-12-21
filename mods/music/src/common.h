// Shared helpers for the music mod.
#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "network_config.h"

namespace mod {

// Music sources configured in riffracer-reborn.ini. They can be changed while the
// game runs (settings page): read them with sourceSettings(), which returns a copy.
struct SourceSettings {
  // [jellyfin]: Jellyfin server of the player.
  std::wstring jellyfinUrl;       // e.g. http://192.168.1.20:8096
  std::wstring jellyfinUser;
  std::wstring jellyfinPassword;  // used when no API key is set (may be empty)
  std::wstring jellyfinApiKey;
  // [server]: music shared by a Riff Racer Reborn server (optional).
  std::wstring serverUrl;  // e.g. http://riff.example.com
  std::wstring token;      // MUSIC_TOKEN of the server
  // [youtube]: YouTube search and playlists, fetched with yt-dlp on this PC (off by default).
  bool youtubeEnabled = false;
  std::vector<std::wstring> youtubeSearches;   // saved queries (search1, search2...), in order
  std::vector<std::wstring> youtubePlaylists;  // playlist URLs (playlist1, playlist2...), in order

  bool jellyfinEnabled() const { return !jellyfinUrl.empty() && !jellyfinUser.empty(); }
  bool serverEnabled() const { return !serverUrl.empty() && !token.empty(); }
};

// Fixed part of the configuration, read once when the game starts.
struct Config {
  wchar_t driveLetter = L'R';
  uint64_t cacheMaxBytes = 2048ull * 1024 * 1024;
  std::wstring modDir;     // directory of the DLL, with trailing backslash
  std::wstring cacheDir;   // with trailing backslash
  std::wstring iniPath;    // riffracer-reborn.ini next to the DLL
  std::wstring youtubeDir;  // songs fetched from YouTube, never trimmed (trailing backslash)
  std::wstring toolsDir;    // yt-dlp.exe and ffmpeg.exe (trailing backslash)
  std::wstring toolsUrl;    // [youtube] tools_url: where the tools are downloaded from (empty: GitHub)
  unsigned youtubePrefetch = 3;  // [youtube] prefetch: first songs of a listing fetched in advance (0 to 20)
  unsigned webPort = 5145;       // [web] port of the settings page (the next free one up to +9)
  bool webBrowser = true;        // [web] browser: open the settings page in the web browser
  // [network] as read at launch: the game's server requests go through the relay of the mod
  // (port: the next free one up to +9; servers: default the Riff Racer Reborn server).
  network::NetworkSettings network;
};

const Config& config();
void loadConfig(HMODULE self);

SourceSettings sourceSettings();
// Writes the settings to riffracer-reborn.ini and applies them. Returns false if the file cannot be written.
bool saveSourceSettings(const SourceSettings& settings);

// [network] as saved in riffracer-reborn.ini (applied at the next launch).
network::NetworkSettings savedNetworkSettings();
bool saveNetworkSettings(const network::NetworkSettings& settings);

// [audio] mono_to_stereo: mono songs handed to the game as stereo copies (see resample.h).
// Can change while the game runs (settings page).
bool monoToStereoEnabled();
bool saveMonoToStereo(bool enabled);

void log(const wchar_t* format, ...);

// Small RAII lock on a CRITICAL_SECTION (no dependency on the C++ thread library).
class Lock {
 public:
  explicit Lock(CRITICAL_SECTION& cs) : cs_(cs) { EnterCriticalSection(&cs_); }
  ~Lock() { LeaveCriticalSection(&cs_); }
  Lock(const Lock&) = delete;
  Lock& operator=(const Lock&) = delete;

 private:
  CRITICAL_SECTION& cs_;
};

std::string toUtf8(const std::wstring& s);
std::wstring fromUtf8(const std::string& s);
std::wstring fromAnsi(const char* s);
std::wstring lower(std::wstring s);

// SHA-256 of a file, lowercase hex; empty on error. Opened through the original functions
// only when called under a ReentryGuard.
std::string sha256File(const std::wstring& path);

// Set while the mod itself runs code that may call hooked functions,
// so that those calls go straight to the original functions.
struct ReentryGuard {
  ReentryGuard();
  ~ReentryGuard();
  static bool active();

 private:
  bool previous_;
};

}  // namespace mod

// Music sources shown on the drive:
// - JellyfinSource: the Jellyfin server of the player ([jellyfin] in the ini), queried directly;
// - ServerSource: music shared by a Riff Racer Reborn server ([server] in the ini, optional);
// - YoutubeSource: YouTube search and playlists fetched with yt-dlp ([youtube], off by default).
#pragma once

#include <windows.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "common.h"
#include "http.h"
#include "youtube_data.h"

namespace mod::sources {

struct Item {
  std::wstring name;  // display name, files with their extension
  bool directory = false;
  uint64_t size = 0;  // exact or estimated
  std::string key;    // opaque, passed back to list (folders) or download (files)
};

class Source {
 public:
  virtual ~Source() = default;
  // Lists a folder; "" is the root of the source. On failure returns false and sets `error`.
  virtual bool list(const std::string& key, std::vector<Item>& items, std::string& error) = 0;
  // Downloads a file returned by list.
  virtual http::Result download(const std::string& key, const std::wstring& file) = 0;
  // Where the file of `key` is kept for good, outside the cache trimmed by [cache]
  // max_size_mb; nullopt to use that cache. Never downloaded again once present.
  virtual std::optional<std::wstring> permanentFile(const std::string& /*key*/) { return std::nullopt; }
  // A permanent file already present can be used as it is (false: fetched again).
  virtual bool permanentFileUsable(const std::string& /*key*/, const std::wstring& /*file*/) { return true; }
  // False for a folder whose listing the drive must not keep (a folder that opens a window).
  virtual bool cacheable(const std::string& /*key*/) { return true; }
  // Lists a folder the game opened (not a folder looked up on the way to a file). Only
  // called for folders that are not cacheable; returns true if the settings changed.
  virtual bool open(const std::string& key, std::vector<Item>& items, std::string& error, bool& settingsChanged) {
    settingsChanged = false;
    return list(key, items, error);
  }
};

// YouTube results of a search ("s/q/<query>") or playlist ("p/<url>") for the settings
// page: fetched in the background when missing or more than a day old.
struct YoutubeResults {
  enum class State { Pending, Failed, Ready } state = State::Pending;
  std::string error;  // when Failed
  std::string title;  // playlist title
  std::vector<youtube::Video> videos;
  std::vector<bool> fetched;  // per video: kept in riffracer-reborn-youtube
};
YoutubeResults youtubeResults(const std::string& key);

// Sources for the given settings (null when that source is not configured).
// A source keeps its own copy of the settings: new settings mean new sources.
std::shared_ptr<Source> createJellyfin(const SourceSettings& settings);
std::shared_ptr<Source> createServer(const SourceSettings& settings);
std::shared_ptr<Source> createYoutube(const SourceSettings& settings);

}  // namespace mod::sources

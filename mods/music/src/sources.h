// Music sources shown on the drive:
// - JellyfinSource: the Jellyfin server of the player ([jellyfin] in the ini), queried directly;
// - ServerSource: music shared by a Riff Racer Reborn server ([server] in the ini, optional).
#pragma once

#include <windows.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "common.h"
#include "http.h"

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
};

// Sources for the given settings (null when that source is not configured).
// A source keeps its own copy of the settings: new settings mean new sources.
std::shared_ptr<Source> createJellyfin(const SourceSettings& settings);
std::shared_ptr<Source> createServer(const SourceSettings& settings);

}  // namespace mod::sources

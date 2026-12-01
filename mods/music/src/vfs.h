// Virtual drive: the music sources (Jellyfin of the player, server library) as one tree.
#pragma once

#include <windows.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mod::vfs {

struct Entry {
  std::wstring name;
  bool directory = false;
  uint64_t size = 0;
};

void init();

// Creates the sources again from the current settings (after the settings window saved them).
void reload();

// If `path` is on the virtual drive, returns its path on the drive ("" for the root,
// "Jellyfin/Albums/..." otherwise). Accepts "R:\x", "R:/x", "\\?\R:\x".
std::optional<std::wstring> toServerPath(const std::wstring& path);

// Lists a virtual folder. Returns false if it does not exist or its source cannot be reached.
bool list(const std::wstring& serverPath, std::vector<Entry>& entries);

// Looks up a virtual file or folder.
std::optional<Entry> stat(const std::wstring& serverPath);

// Downloads a virtual file into the local cache if needed and returns the local path.
std::optional<std::wstring> localCopy(const std::wstring& serverPath);

}  // namespace mod::vfs

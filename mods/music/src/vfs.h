// Virtual drive backed by the /music routes of the server.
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

// If `path` is on the virtual drive, returns the server path ("" for the drive root,
// "Jellyfin/Albums/..." otherwise). Accepts "R:\x", "R:/x", "\\?\R:\x".
std::optional<std::wstring> toServerPath(const std::wstring& path);

// Lists a virtual folder. Returns false if it does not exist or the server cannot be reached.
bool list(const std::wstring& serverPath, std::vector<Entry>& entries);

// Looks up a virtual file or folder.
std::optional<Entry> stat(const std::wstring& serverPath);

// Downloads a virtual file into the local cache if needed and returns the local path.
std::optional<std::wstring> localCopy(const std::wstring& serverPath);

}  // namespace mod::vfs

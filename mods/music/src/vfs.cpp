#include "vfs.h"

#include <algorithm>
#include <map>
#include <memory>
#include <utility>

#include "common.h"
#include "names.h"
#include "sources.h"

namespace mod::vfs {

namespace {

constexpr DWORD kListingTtlMs = 60 * 1000;

// A folder or file of the drive, with the source that serves it.
struct Node {
  Entry entry;
  sources::Source* source = nullptr;  // null for the drive root
  std::string key;                    // key of the entry in its source
};

struct Listing {
  DWORD at = 0;
  std::vector<Node> children;
};

CRITICAL_SECTION g_lock;          // protects g_listings
CRITICAL_SECTION g_downloadLock;  // one download at a time
std::map<std::pair<sources::Source*, std::string>, Listing> g_listings;
std::unique_ptr<sources::Source> g_jellyfin;
std::unique_ptr<sources::Source> g_server;

uint64_t fnv1a(const std::wstring& s) {
  uint64_t h = 1469598103934665603ull;
  for (wchar_t c : s) {
    h ^= static_cast<uint64_t>(c);
    h *= 1099511628211ull;
  }
  return h;
}

// Children of a folder of the drive. The root holds "Jellyfin" (the player's server)
// and the folders shared by the Riff Racer Reborn server; a server folder whose name
// is already taken gets " (server)" appended.
bool children(const Node& parent, std::vector<Node>& out, const std::wstring& path) {
  const auto cacheKey = std::make_pair(parent.source, parent.key);
  {
    Lock lock(g_lock);
    auto it = g_listings.find(cacheKey);
    if (it != g_listings.end() && GetTickCount() - it->second.at < kListingTtlMs) {
      out = it->second.children;
      return true;
    }
  }

  out.clear();
  std::string error;
  if (!parent.source) {
    if (g_jellyfin) out.push_back({Entry{L"Jellyfin", true, 0}, g_jellyfin.get(), ""});
    std::vector<sources::Item> items;
    if (g_server && !g_server->list("", items, error)) {
      log(L"server music unavailable: %hs", error.c_str());
    }
    for (auto& item : items) {
      std::wstring name = item.name;
      auto taken = [&](const std::wstring& n) {
        return std::any_of(out.begin(), out.end(), [&](const Node& c) { return lower(c.entry.name) == lower(n); });
      };
      if (taken(name)) name += L" (server)";
      if (taken(name)) continue;
      out.push_back({Entry{name, item.directory, item.size}, g_server.get(), item.key});
    }
  } else {
    std::vector<sources::Item> items;
    if (!parent.source->list(parent.key, items, error)) {
      log(L"list \"%ls\" failed: %hs", path.c_str(), error.c_str());
      return false;
    }
    std::vector<std::wstring> display;
    std::vector<bool> files;
    for (const auto& item : items) {
      display.push_back(item.name);
      files.push_back(!item.directory);
    }
    names::makeUnique(display, files);
    for (size_t i = 0; i < items.size(); ++i) {
      out.push_back({Entry{display[i], items[i].directory, items[i].size}, parent.source, items[i].key});
    }
  }
  log(L"list \"%ls\": %u entries", path.c_str(), static_cast<unsigned>(out.size()));

  Lock lock(g_lock);
  g_listings[cacheKey] = {GetTickCount(), out};
  return true;
}

// Finds the node of a drive path ("" is the root).
std::optional<Node> resolve(const std::wstring& path) {
  Node node{Entry{L"", true, 0}, nullptr, ""};
  std::wstring current;
  size_t start = 0;
  while (start < path.size()) {
    size_t end = path.find(L'/', start);
    if (end == std::wstring::npos) end = path.size();
    std::wstring part = lower(path.substr(start, end - start));
    start = end + 1;
    if (part.empty()) continue;
    if (!node.entry.directory) return std::nullopt;

    std::vector<Node> list;
    if (!children(node, list, current)) return std::nullopt;
    auto it = std::find_if(list.begin(), list.end(), [&](const Node& c) { return lower(c.entry.name) == part; });
    if (it == list.end()) return std::nullopt;
    node = *it;
    current += (current.empty() ? L"" : L"/") + node.entry.name;
  }
  return node;
}

// Removes the oldest cached files until the cache fits in the configured size.
// `keep` (the file about to be opened) is never removed.
void trimCache(const std::wstring& keep = L"") {
  ReentryGuard guard;
  struct File {
    std::wstring path;
    uint64_t size;
    FILETIME written;
  };
  std::vector<File> files;
  uint64_t total = 0;

  WIN32_FIND_DATAW data;
  HANDLE find = FindFirstFileW((config().cacheDir + L"*").c_str(), &data);
  if (find == INVALID_HANDLE_VALUE) return;
  do {
    if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
    uint64_t size = (static_cast<uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
    files.push_back({config().cacheDir + data.cFileName, size, data.ftLastWriteTime});
    total += size;
  } while (FindNextFileW(find, &data));
  FindClose(find);

  if (total <= config().cacheMaxBytes) return;
  std::sort(files.begin(), files.end(),
            [](const File& a, const File& b) { return CompareFileTime(&a.written, &b.written) < 0; });
  for (const File& f : files) {
    if (total <= config().cacheMaxBytes) break;
    if (lower(f.path) == lower(keep)) continue;
    if (DeleteFileW(f.path.c_str())) total -= f.size;
  }
  log(L"cache trimmed to %llu MB", total / (1024 * 1024));
}

}  // namespace

void init() {
  g_jellyfin = sources::createJellyfin();
  g_server = sources::createServer();
  InitializeCriticalSection(&g_lock);
  InitializeCriticalSection(&g_downloadLock);
  ReentryGuard guard;
  CreateDirectoryW(config().cacheDir.c_str(), nullptr);
  trimCache();
}

std::optional<std::wstring> toServerPath(const std::wstring& input) {
  std::wstring path = input;
  if (path.rfind(L"\\\\?\\", 0) == 0 || path.rfind(L"//?/", 0) == 0) path = path.substr(4);
  if (path.size() < 2 || path[1] != L':' || towupper(path[0]) != config().driveLetter) return std::nullopt;

  std::wstring result;
  bool separator = true;
  for (size_t i = 2; i < path.size(); ++i) {
    wchar_t c = path[i] == L'\\' ? L'/' : path[i];
    if (c == L'/') {
      separator = true;
      continue;
    }
    if (separator && !result.empty()) result += L'/';
    separator = false;
    result += c;
  }
  // Drop "." segments; ".." goes up one level.
  std::vector<std::wstring> parts;
  size_t start = 0;
  while (start <= result.size() && !result.empty()) {
    size_t end = result.find(L'/', start);
    if (end == std::wstring::npos) end = result.size();
    std::wstring part = result.substr(start, end - start);
    if (part == L"..") {
      if (!parts.empty()) parts.pop_back();
    } else if (part != L"." && !part.empty()) {
      parts.push_back(part);
    }
    start = end + 1;
  }
  std::wstring normalized;
  for (const auto& p : parts) normalized += (normalized.empty() ? L"" : L"/") + p;
  return normalized;
}

bool list(const std::wstring& serverPath, std::vector<Entry>& entries) {
  std::optional<Node> node = resolve(serverPath);
  if (!node || !node->entry.directory) return false;
  std::vector<Node> list;
  if (!children(*node, list, serverPath)) return false;
  entries.clear();
  for (const Node& c : list) entries.push_back(c.entry);
  return true;
}

std::optional<Entry> stat(const std::wstring& serverPath) {
  std::optional<Node> node = resolve(serverPath);
  if (!node) return std::nullopt;
  return node->entry;
}

std::optional<std::wstring> localCopy(const std::wstring& serverPath) {
  std::optional<Node> node = resolve(serverPath);
  if (!node || node->entry.directory || !node->source) return std::nullopt;
  const Entry* entry = &node->entry;

  std::wstring ext;
  size_t dot = entry->name.rfind(L'.');
  if (dot != std::wstring::npos) ext = lower(entry->name.substr(dot));
  wchar_t hash[17];
  _snwprintf(hash, 17, L"%016llx", static_cast<unsigned long long>(fnv1a(lower(serverPath))));
  const std::wstring local = config().cacheDir + hash + ext;

  ReentryGuard guard;
  Lock lock(g_downloadLock);
  WIN32_FILE_ATTRIBUTE_DATA data;
  if (GetFileAttributesExW(local.c_str(), GetFileExInfoStandard, &data) &&
      (data.nFileSizeLow != 0 || data.nFileSizeHigh != 0)) {
    // Refresh the date so that recently played songs stay in the cache.
    HANDLE f = CreateFileW(local.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
      FILETIME now;
      GetSystemTimeAsFileTime(&now);
      SetFileTime(f, nullptr, nullptr, &now);
      CloseHandle(f);
    }
    return local;
  }

  log(L"downloading \"%ls\"", serverPath.c_str());
  const std::wstring part = local + L".part";
  http::Result r = node->source->download(node->key, part);
  if (!r.ok) {
    log(L"download \"%ls\" failed: %hs", serverPath.c_str(), r.error.c_str());
    return std::nullopt;
  }
  if (!MoveFileExW(part.c_str(), local.c_str(), MOVEFILE_REPLACE_EXISTING)) {
    log(L"cannot move \"%ls\" into the cache (error %lu)", part.c_str(), GetLastError());
    DeleteFileW(part.c_str());
    return std::nullopt;
  }
  log(L"downloaded \"%ls\"", serverPath.c_str());
  trimCache(local);
  return local;
}

}  // namespace mod::vfs

#include "vfs.h"

#include <algorithm>
#include <map>
#include <memory>
#include <utility>

#include "common.h"
#include "names.h"
#include "web.h"
#include "sources.h"

namespace mod::vfs {

namespace {

constexpr DWORD kListingTtlMs = 60 * 1000;

// A folder or file of the drive, with the source that serves it.
struct Node {
  Entry entry;
  std::shared_ptr<sources::Source> source;  // null for the drive root and the settings folder
  std::string key;                          // key of the entry in its source
};

// Key of the settings folder: listing it in the game opens the settings page.
const char* const kSettingsKey = "@settings";
const wchar_t* const kSettingsName = L"Settings";

bool isSettings(const Node& n) { return !n.source && n.key == kSettingsKey; }

struct Listing {
  DWORD at = 0;
  std::vector<Node> children;
};

CRITICAL_SECTION g_lock;          // protects g_listings, g_jellyfin, g_server, g_youtube, g_generation
CRITICAL_SECTION g_downloadLock;  // one download at a time
std::map<std::pair<sources::Source*, std::string>, Listing> g_listings;
std::shared_ptr<sources::Source> g_jellyfin;
std::shared_ptr<sources::Source> g_server;
std::shared_ptr<sources::Source> g_youtube;
unsigned g_generation = 0;  // incremented when the sources change

uint64_t fnv1a(const std::wstring& s) {
  uint64_t h = 1469598103934665603ull;
  for (wchar_t c : s) {
    h ^= static_cast<uint64_t>(c);
    h *= 1099511628211ull;
  }
  return h;
}

// Children of a folder of the drive. The root holds "Jellyfin" (the player's server),
// "YouTube" and the folders shared by the Riff Racer Reborn server; a server folder whose
// name is already taken gets " (server)" appended.
// `opened`: the game lists this folder itself (not on the way to a file); a folder whose
// listing is not cacheable is then asked with Source::open, and `settingsChanged` tells
// whether that changed the settings.
bool children(const Node& parent, std::vector<Node>& out, const std::wstring& path, bool opened = false,
              bool* settingsChanged = nullptr) {
  out.clear();
  if (isSettings(parent)) return true;

  const auto cacheKey = std::make_pair(parent.source.get(), parent.key);
  const bool cacheable = !parent.source || parent.source->cacheable(parent.key);
  std::shared_ptr<sources::Source> jellyfin, server, youtube;
  unsigned generation;
  {
    Lock lock(g_lock);
    auto it = g_listings.find(cacheKey);
    if (cacheable && it != g_listings.end() && GetTickCount() - it->second.at < kListingTtlMs) {
      out = it->second.children;
      return true;
    }
    jellyfin = g_jellyfin;
    server = g_server;
    youtube = g_youtube;
    generation = g_generation;
  }

  std::string error;
  if (!parent.source) {
    if (jellyfin) out.push_back({Entry{L"Jellyfin", true, 0}, jellyfin, ""});
    if (youtube) out.push_back({Entry{L"YouTube", true, 0}, youtube, ""});
    std::vector<sources::Item> items;
    if (server && !server->list("", items, error)) {
      log(L"server music unavailable: %hs", error.c_str());
    }
    for (auto& item : items) {
      std::wstring name = item.name;
      auto taken = [&](const std::wstring& n) {
        return lower(n) == lower(kSettingsName) ||
               std::any_of(out.begin(), out.end(), [&](const Node& c) { return lower(c.entry.name) == lower(n); });
      };
      if (taken(name)) name += L" (server)";
      if (taken(name)) continue;
      out.push_back({Entry{name, item.directory, item.size}, server, item.key});
    }
    out.push_back({Entry{kSettingsName, true, 0}, nullptr, kSettingsKey});
  } else {
    std::vector<sources::Item> items;
    bool changed = false;
    bool listed = opened && !cacheable ? parent.source->open(parent.key, items, error, changed)
                                       : parent.source->list(parent.key, items, error);
    if (settingsChanged) *settingsChanged = changed;
    if (!listed) {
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
  // Listings made with sources replaced in the meantime are not kept.
  if (cacheable && generation == g_generation) g_listings[cacheKey] = {GetTickCount(), out};
  return true;
}

// Logs the configured sources. Credentials (password, API key, token) are never written to the log.
void logSources(const SourceSettings& s) {
  if (s.jellyfinEnabled()) {
    log(L"Jellyfin: %ls, user \"%ls\", %ls", s.jellyfinUrl.c_str(), s.jellyfinUser.c_str(),
        s.jellyfinApiKey.empty() ? L"password" : L"API key");
  }
  if (s.serverEnabled()) log(L"server music: %ls", s.serverUrl.c_str());
  if (s.youtubeEnabled) {
    log(L"YouTube: %u saved searches, %u playlists", static_cast<unsigned>(s.youtubeSearches.size()),
        static_cast<unsigned>(s.youtubePlaylists.size()));
  }
  if (!s.jellyfinEnabled() && !s.serverEnabled() && !s.youtubeEnabled) {
    log(L"no music source yet: open %lc:\\%ls in the game, or fill riffracer-reborn.ini", config().driveLetter,
        kSettingsName);
  }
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
void trimCache(const std::wstring& keep = L"", const std::wstring& alsoKeep = L"") {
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
    if (lower(f.path) == lower(keep) || (!alsoKeep.empty() && lower(f.path) == lower(alsoKeep))) continue;
    if (DeleteFileW(f.path.c_str())) total -= f.size;
  }
  log(L"cache trimmed to %llu MB", total / (1024 * 1024));
}

}  // namespace

void init() {
  const SourceSettings settings = sourceSettings();
  logSources(settings);
  g_jellyfin = sources::createJellyfin(settings);
  g_server = sources::createServer(settings);
  g_youtube = sources::createYoutube(settings);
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

void reload() {
  const SourceSettings settings = sourceSettings();
  logSources(settings);
  auto jellyfin = sources::createJellyfin(settings);
  auto server = sources::createServer(settings);
  auto youtube = sources::createYoutube(settings);
  Lock lock(g_lock);
  g_jellyfin = std::move(jellyfin);
  g_server = std::move(server);
  g_youtube = std::move(youtube);
  ++g_generation;
  g_listings.clear();
}

bool list(const std::wstring& serverPath, std::vector<Entry>& entries) {
  std::optional<Node> node = resolve(serverPath);
  if (!node || !node->entry.directory) return false;
  if (isSettings(*node)) {
    // An empty folder: the settings are changed in the web browser while the game goes on.
    entries.clear();
    web::openPage(web::Page::Settings);
    return true;
  }
  std::vector<Node> list;
  bool settingsChanged = false;
  if (!children(*node, list, serverPath, true, &settingsChanged)) return false;
  // A new YouTube search was saved: the saved searches folder shows it.
  if (settingsChanged) reload();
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

  // Files kept for good by their source (YouTube songs): outside the trimmed cache.
  if (std::optional<std::wstring> permanent = node->source->permanentFile(node->key)) {
    ReentryGuard guard;
    Lock lock(g_downloadLock);
    WIN32_FILE_ATTRIBUTE_DATA data;
    const bool present = GetFileAttributesExW(permanent->c_str(), GetFileExInfoStandard, &data) &&
                         (data.nFileSizeLow != 0 || data.nFileSizeHigh != 0);
    if (present && node->source->permanentFileUsable(node->key, *permanent)) return permanent;
    log(present ? L"fetching \"%ls\" again (outdated copy)" : L"fetching \"%ls\"", serverPath.c_str());
    http::Result r = node->source->download(node->key, *permanent);
    if (!r.ok) {
      log(L"fetching \"%ls\" failed: %hs", serverPath.c_str(), r.error.c_str());
      return std::nullopt;
    }
    log(L"fetched \"%ls\"", serverPath.c_str());
    return permanent;
  }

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

void trimCacheKeeping(const std::wstring& keep, const std::wstring& alsoKeep) { trimCache(keep, alsoKeep); }

}  // namespace mod::vfs

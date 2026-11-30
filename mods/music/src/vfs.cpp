#include "vfs.h"

#include <algorithm>
#include <map>

#include "common.h"
#include "http.h"

namespace mod::vfs {

namespace {

constexpr DWORD kListingTtlMs = 60 * 1000;

struct Listing {
  DWORD at = 0;
  std::vector<Entry> entries;
};

CRITICAL_SECTION g_lock;        // protects g_listings
CRITICAL_SECTION g_downloadLock;  // one download at a time
std::map<std::wstring, Listing> g_listings;  // key: lower-case server path

uint64_t fnv1a(const std::wstring& s) {
  uint64_t h = 1469598103934665603ull;
  for (wchar_t c : s) {
    h ^= static_cast<uint64_t>(c);
    h *= 1099511628211ull;
  }
  return h;
}

std::vector<Entry> parseListing(const std::string& body) {
  std::vector<Entry> entries;
  size_t start = 0;
  while (start < body.size()) {
    size_t end = body.find('\n', start);
    if (end == std::string::npos) end = body.size();
    std::string line = body.substr(start, end - start);
    start = end + 1;
    if (line.size() < 3 || line[1] != '\t') continue;

    Entry e;
    e.directory = line[0] == 'D';
    std::string rest = line.substr(2);
    if (!e.directory) {
      size_t tab = rest.rfind('\t');
      if (tab != std::string::npos) {
        e.size = strtoull(rest.c_str() + tab + 1, nullptr, 10);
        rest.resize(tab);
      }
    }
    e.name = fromUtf8(rest);
    if (!e.name.empty()) entries.push_back(std::move(e));
  }
  return entries;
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
  const std::wstring key = lower(serverPath);
  {
    Lock lock(g_lock);
    auto it = g_listings.find(key);
    if (it != g_listings.end() && GetTickCount() - it->second.at < kListingTtlMs) {
      entries = it->second.entries;
      return true;
    }
  }

  std::string body;
  http::Result r = http::get(L"list", serverPath, body);
  if (!r.ok) {
    log(L"list \"%ls\" failed: %hs", serverPath.c_str(), r.error.c_str());
    return false;
  }
  entries = parseListing(body);
  log(L"list \"%ls\": %u entries", serverPath.c_str(), static_cast<unsigned>(entries.size()));

  Lock lock(g_lock);
  g_listings[key] = {GetTickCount(), entries};
  return true;
}

std::optional<Entry> stat(const std::wstring& serverPath) {
  if (serverPath.empty()) return Entry{L"", true, 0};

  size_t slash = serverPath.rfind(L'/');
  std::wstring parent = slash == std::wstring::npos ? L"" : serverPath.substr(0, slash);
  std::wstring name = lower(slash == std::wstring::npos ? serverPath : serverPath.substr(slash + 1));

  std::vector<Entry> entries;
  if (!list(parent, entries)) return std::nullopt;
  for (const Entry& e : entries) {
    if (lower(e.name) == name) return e;
  }
  return std::nullopt;
}

std::optional<std::wstring> localCopy(const std::wstring& serverPath) {
  std::optional<Entry> entry = stat(serverPath);
  if (!entry || entry->directory) return std::nullopt;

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
  http::Result r = http::download(L"file", serverPath, part);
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

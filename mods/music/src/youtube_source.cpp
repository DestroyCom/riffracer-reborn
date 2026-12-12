// YouTube search and playlists ([youtube] in the ini, off by default), fetched on this PC
// with yt-dlp and ffmpeg (riffracer-reborn-tools\). Songs are kept for good in
// riffracer-reborn-youtube\<id>.mp3 and listed in index.tsv.
//
// Keys: "" root, "s" saved searches, "s/new" new search (opens the search window),
// "s/q/<query>" a search, "p" playlists, "p/<url>" a playlist, "d" fetched songs,
// "v/<id>" a song. Queries and URLs are UTF-8.

#include <windows.h>

#include <cstdio>
#include <map>
#include <memory>

#include "common.h"
#include "names.h"
#include "process.h"
#include "search_dialog.h"
#include "sources.h"
#include "youtube_data.h"
#include "youtube_tools.h"

namespace mod::sources {

namespace {

using youtube::Video;

constexpr int64_t kRefreshSeconds = 24 * 60 * 60;
constexpr DWORD kListTimeoutMs = 60 * 1000;
constexpr DWORD kFetchTimeoutMs = 10 * 60 * 1000;
constexpr DWORD kReopenDelayMs = 5000;

// Shared by every instance (a new instance is made each time the settings change).
SRWLOCK g_lock = SRWLOCK_INIT;
std::map<std::string, Video> g_known;  // videos seen in listings, by id (names for index.tsv)
struct LastSearch {
  bool has = false;
  DWORD closedAt = 0;
  std::vector<Video> videos;
} g_last;
LONG g_updateStarted = 0;
// Last failed installation of the tools: not tried again for a few minutes (the game lists
// folders over and over; each try downloads again).
bool g_installFailed = false;
DWORD g_installFailedAt = 0;
constexpr DWORD kInstallRetryMs = 5 * 60 * 1000;

class Locked {
 public:
  Locked() { AcquireSRWLockExclusive(&g_lock); }
  ~Locked() { ReleaseSRWLockExclusive(&g_lock); }
  Locked(const Locked&) = delete;
  Locked& operator=(const Locked&) = delete;
};

int64_t nowUnix() {
  FILETIME ft;
  GetSystemTimeAsFileTime(&ft);
  ULARGE_INTEGER t;
  t.LowPart = ft.dwLowDateTime;
  t.HighPart = ft.dwHighDateTime;
  return static_cast<int64_t>(t.QuadPart / 10000000ull) - 11644473600ll;
}

bool fileExists(const std::wstring& path) {
  DWORD attributes = GetFileAttributesW(path.c_str());
  return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

uint64_t fileSize(const std::wstring& path) {
  WIN32_FILE_ATTRIBUTE_DATA data;
  if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return 0;
  return (static_cast<uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
}

std::string readFile(const std::wstring& path) {
  std::string out;
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return out;
  char buffer[8192];
  DWORD got = 0;
  while (ReadFile(f, buffer, sizeof buffer, &got, nullptr) && got > 0) out.append(buffer, got);
  CloseHandle(f);
  return out;
}

// Written next to the target then moved over it: a reader never sees half a file.
bool writeFile(const std::wstring& path, const std::string& text) {
  const std::wstring part = path + L".part";
  HANDLE f = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  DWORD written = 0;
  bool ok = WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) && written == text.size();
  CloseHandle(f);
  if (ok && MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
  DeleteFileW(part.c_str());
  return false;
}

void appendFile(const std::wstring& path, const std::string& text) {
  HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                         nullptr);
  if (f == INVALID_HANDLE_VALUE) return;
  DWORD written;
  WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
  CloseHandle(f);
}

std::wstring dirPath(const wchar_t* sub = L"") {
  std::wstring path = config().youtubeDir + sub;
  CreateDirectoryW(config().youtubeDir.c_str(), nullptr);
  if (*sub) CreateDirectoryW(path.c_str(), nullptr);
  return path;
}

std::wstring songPath(const std::string& id) { return config().youtubeDir + fromUtf8(id) + L".mp3"; }

// Stored results of a search or playlist: results\<fnv1a of the key>.txt.
std::wstring resultsPath(const std::string& key) {
  uint64_t h = 1469598103934665603ull;
  for (unsigned char c : key) {
    h ^= c;
    h *= 1099511628211ull;
  }
  wchar_t name[24];
  _snwprintf(name, 24, L"%016llx.txt", static_cast<unsigned long long>(h));
  return dirPath(L"results\\") + name;
}

void remember(const std::vector<Video>& videos) {
  Locked lock;
  for (const Video& v : videos) g_known[v.id] = v;
}

// Deletes what yt-dlp left in tmp\ for a video (partial download, other formats).
void cleanTemp(const std::string& id) {
  const std::wstring dir = config().youtubeDir + L"tmp\\";
  WIN32_FIND_DATAW data;
  HANDLE find = FindFirstFileW((dir + fromUtf8(id) + L".*").c_str(), &data);
  if (find == INVALID_HANDLE_VALUE) return;
  do {
    DeleteFileW((dir + data.cFileName).c_str());
  } while (FindNextFileW(find, &data));
  FindClose(find);
}

// yt-dlp and ffmpeg present, installed now when missing.
bool toolsReady(std::string& error) {
  if (youtube::tools::installed()) return true;
  {
    Locked lock;
    if (g_installFailed && GetTickCount() - g_installFailedAt < kInstallRetryMs) {
      error = "YouTube tools not installed (last try failed, see the log)";
      return false;
    }
  }
  std::string failure;
  if (youtube::tools::install([](const std::wstring&) {}, failure)) return true;
  log(L"YouTube tools installation failed: %hs", failure.c_str());
  Locked lock;
  g_installFailed = true;
  g_installFailedAt = GetTickCount();
  error = "YouTube tools installation failed: " + failure;
  return false;
}

// Results of a search ("ytsearch20:<query>") or playlist (its URL): stored results less
// than a day old, else yt-dlp; stored results again when yt-dlp fails.
bool fetchListing(const std::string& key, const std::string& target, youtube::Listing& out, std::string& error) {
  ReentryGuard guard;
  const std::wstring stored = resultsPath(key);
  youtube::Listing previous;
  int64_t storedAt = 0;
  const bool hasStored = youtube::parseStoredVideos(readFile(stored), storedAt, previous.title, previous.videos);
  if (hasStored && nowUnix() - storedAt < kRefreshSeconds && nowUnix() >= storedAt) {
    out = previous;
    remember(out.videos);
    return true;
  }

  std::string failure;
  if (toolsReady(failure)) {
    const std::wstring command = youtube::quoteArg(youtube::tools::ytdlp()) +
                                 L" --encoding utf-8 --no-warnings --flat-playlist -J -- " +
                                 youtube::quoteArg(fromUtf8(target));
    process::Result r = process::run(command, kListTimeoutMs);
    if (!r.started) {
      failure = "yt-dlp cannot start";
    } else if (r.timedOut) {
      failure = "yt-dlp timed out";
    } else if (r.exitCode != 0) {
      failure = "yt-dlp failed (exit code " + std::to_string(r.exitCode) + ")";
    } else if (youtube::parseListing(r.out, out, failure)) {
      if (!writeFile(stored, youtube::serializeVideos(nowUnix(), out.title, out.videos))) {
        log(L"cannot store the YouTube results of \"%hs\"", key.c_str());
      }
      remember(out.videos);
      return true;
    }
  }
  if (hasStored) {
    log(L"YouTube \"%hs\": %hs, stored results used", key.c_str(), failure.c_str());
    out = previous;
    remember(out.videos);
    return true;
  }
  error = failure;
  return false;
}

Item folder(const std::wstring& name, const std::string& key) {
  Item item;
  item.name = name;
  item.directory = true;
  item.key = key;
  return item;
}

Item song(const Video& v, const std::wstring& name) {
  Item item;
  item.name = name;
  const std::wstring local = songPath(v.id);
  item.size = fileExists(local) ? fileSize(local) : youtube::estimatedSize(v);
  item.key = "v/" + v.id;
  return item;
}

std::vector<Item> songs(const std::vector<Video>& videos) {
  std::vector<Item> items;
  for (const Video& v : videos) items.push_back(song(v, youtube::fileName(v)));
  return items;
}

bool sameText(const std::wstring& a, const std::wstring& b) { return lower(a) == lower(b); }

class YoutubeSource : public Source {
 public:
  explicit YoutubeSource(const SourceSettings& settings) : settings_(settings) {}

  bool list(const std::string& key, std::vector<Item>& items, std::string& error) override {
    items.clear();
    startUpdate();
    if (key.empty()) {
      items = {folder(L"Search", "s"), folder(L"Playlists", "p"), folder(L"Downloaded", "d")};
      return true;
    }
    if (key == "s") {
      items.push_back(folder(L"New search", "s/new"));
      for (const std::wstring& query : settings_.youtubeSearches) {
        items.push_back(folder(query, "s/q/" + toUtf8(query)));
      }
      return true;
    }
    if (key == "p") {
      // Folders named by the playlist title: known once the playlist was listed (stored for a day).
      for (const std::wstring& url : settings_.youtubePlaylists) {
        const std::string playlistKey = "p/" + toUtf8(url);
        youtube::Listing listing;
        std::string failure;
        bool listed = fetchListing(playlistKey, toUtf8(url), listing, failure);
        if (!listed) log(L"YouTube playlist %ls: %hs", url.c_str(), failure.c_str());
        items.push_back(folder(listed && !listing.title.empty() ? fromUtf8(listing.title) : url, playlistKey));
      }
      return true;
    }
    if (key == "d") {
      ReentryGuard guard;
      std::vector<Video> index = youtube::parseIndex(readFile(config().youtubeDir + L"index.tsv"));
      std::vector<Video> present;
      for (const Video& v : index) {
        if (fileExists(songPath(v.id))) present.push_back(v);
      }
      remember(present);
      items = songs(present);
      return true;
    }
    if (key == "s/new") {
      // Looked up on the way to a file of the last search: no window.
      Locked lock;
      items = songs(g_last.videos);
      return true;
    }
    youtube::Listing listing;
    if (key.rfind("s/q/", 0) == 0) {
      if (!fetchListing(key, "ytsearch20:" + key.substr(4), listing, error)) return false;
      items = songs(listing.videos);
      return true;
    }
    if (key.rfind("p/", 0) == 0) {
      if (!fetchListing(key, key.substr(2), listing, error)) return false;
      for (size_t i = 0; i < listing.videos.size(); ++i) {
        const Video& v = listing.videos[i];
        items.push_back(song(v, youtube::playlistFileName(v, i, listing.videos.size())));
      }
      return true;
    }
    error = "unknown YouTube folder";
    return false;
  }

  bool open(const std::string& key, std::vector<Item>& items, std::string& error, bool& settingsChanged) override {
    settingsChanged = false;
    if (key != "s/new") return list(key, items, error);
    {
      // The game lists a folder several times in a row: the window opens once.
      Locked lock;
      if (g_last.has && GetTickCount() - g_last.closedAt < kReopenDelayMs) {
        items = songs(g_last.videos);
        return true;
      }
    }
    auto found = std::make_shared<std::vector<Video>>();
    std::optional<std::wstring> query = search::show([found](const std::wstring& q, std::wstring& message) {
      youtube::Listing listing;
      std::string failure;
      const std::string utf8 = toUtf8(q);
      if (!fetchListing("s/q/" + utf8, "ytsearch20:" + utf8, listing, failure)) {
        log(L"YouTube search failed: %hs", failure.c_str());
        message = fromUtf8(failure);
        return false;
      }
      *found = listing.videos;
      return true;
    });
    std::vector<Video> videos = query ? *found : std::vector<Video>{};
    {
      Locked lock;
      g_last.has = true;
      g_last.closedAt = GetTickCount();
      g_last.videos = videos;
    }
    items = songs(videos);
    if (query) {
      SourceSettings updated = sourceSettings();
      bool known = false;
      for (const std::wstring& saved : updated.youtubeSearches) known = known || sameText(saved, *query);
      if (!known) {
        updated.youtubeSearches.push_back(*query);
        if (saveSourceSettings(updated)) {
          settingsChanged = true;
        } else {
          log(L"cannot save the YouTube search in riffracer-reborn.ini");
        }
      }
    }
    return true;
  }

  bool cacheable(const std::string& key) override { return key != "s/new"; }

  std::optional<std::wstring> permanentFile(const std::string& key) override {
    if (key.rfind("v/", 0) != 0 || !youtube::validId(key.substr(2))) return std::nullopt;
    dirPath();
    return songPath(key.substr(2));
  }

  http::Result download(const std::string& key, const std::wstring& file) override {
    ReentryGuard guard;
    http::Result result;
    const std::string id = key.size() > 2 ? key.substr(2) : "";
    if (key.rfind("v/", 0) != 0 || !youtube::validId(id)) {
      result.error = "unknown YouTube song";
      return result;
    }
    if (fileExists(file)) {
      result.ok = true;
      result.status = 200;
      return result;
    }
    if (!toolsReady(result.error)) return result;
    const std::wstring tmp = dirPath(L"tmp\\");
    std::wstring tools = config().toolsDir;
    if (!tools.empty() && tools.back() == L'\\') tools.pop_back();
    const std::wstring command =
        youtube::quoteArg(youtube::tools::ytdlp()) +
        L" --encoding utf-8 --no-warnings --no-playlist -f bestaudio/best -x --audio-format mp3"
        L" --audio-quality 192K --ffmpeg-location " +
        youtube::quoteArg(tools) + L" -o " + youtube::quoteArg(tmp + L"%(id)s.%(ext)s") + L" -- " +
        youtube::quoteArg(fromUtf8(youtube::watchUrl(id)));
    process::Result r = process::run(command, kFetchTimeoutMs);
    const std::wstring fetched = tmp + fromUtf8(id) + L".mp3";
    if (!r.started) {
      result.error = "yt-dlp cannot start";
    } else if (r.timedOut) {
      result.error = "yt-dlp timed out";
    } else if (r.exitCode != 0) {
      result.error = "yt-dlp failed (exit code " + std::to_string(r.exitCode) + ")";
    } else if (!fileExists(fetched) || fileSize(fetched) == 0) {
      result.error = "yt-dlp produced no MP3 file";
    } else if (!MoveFileExW(fetched.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) {
      result.error = "cannot move the song into riffracer-reborn-youtube (error " + std::to_string(GetLastError()) + ")";
    } else {
      Video v{id, id, "", 1};
      {
        Locked lock;
        auto known = g_known.find(id);
        if (known != g_known.end()) v = known->second;
      }
      appendFile(config().youtubeDir + L"index.tsv", youtube::indexLine(v));
      result.ok = true;
      result.status = 200;
    }
    cleanTemp(id);
    return result;
  }

 private:
  const SourceSettings settings_;

  // yt-dlp is updated once a day, in the background, from the first YouTube listing.
  static void startUpdate() {
    if (InterlockedCompareExchange(&g_updateStarted, 1, 0) != 0) return;
    HANDLE thread = CreateThread(nullptr, 0, updateThread, nullptr, 0, nullptr);
    if (thread) CloseHandle(thread);
  }

  static DWORD WINAPI updateThread(void*) {
    youtube::tools::updateIfDue();
    return 0;
  }
};

}  // namespace

std::shared_ptr<Source> createYoutube(const SourceSettings& settings) {
  if (!settings.youtubeEnabled) return nullptr;
  return std::make_shared<YoutubeSource>(settings);
}

}  // namespace mod::sources

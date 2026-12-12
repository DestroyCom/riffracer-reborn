// YouTube search and playlists ([youtube] in the ini, off by default), fetched on this PC
// with yt-dlp and ffmpeg (riffracer-reborn-tools\). Songs are kept for good in
// riffracer-reborn-youtube\<id>.mp3 and listed in index.tsv.
//
// The game waits for every file call it makes (its image and sound stop): listings never
// wait for YouTube. Results are fetched by a background worker, which also installs the
// tools, refreshes the saved searches and playlists when the game starts, and fetches in
// advance the first songs of a listing (riffracer-reborn-youtube\prefetch\). A listing
// without results yet shows a "Searching" folder; the game lists the folder again when the
// player comes back to it.
//
// Keys: "" root, "s" saved searches, "s/new" new search (opens the settings page),
// "s/q/<query>" a search, "p" playlists, "p/<url>" a playlist, "d" fetched songs,
// "v/<id>" a song, "x" a placeholder folder. Queries and URLs are UTF-8.

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <deque>
#include <map>
#include <memory>
#include <set>

#include "common.h"
#include "names.h"
#include "process.h"
#include "sources.h"
#include "web.h"
#include "youtube_data.h"
#include "youtube_tools.h"

namespace mod::sources {

namespace {

using youtube::Video;

constexpr int64_t kRefreshSeconds = 24 * 60 * 60;
constexpr DWORD kListTimeoutMs = 60 * 1000;
constexpr DWORD kFetchTimeoutMs = 10 * 60 * 1000;
constexpr DWORD kRetryMs = 30 * 1000;                         // a failed listing is tried again after this
constexpr int64_t kPrefetchKeepSeconds = 7 * 24 * 60 * 60;    // songs fetched in advance and never opened
constexpr size_t kTagBytes = 64 * 1024;                       // start of a song read to find its tags

// Background work, done one job at a time by the worker thread.
struct Job {
  enum Kind { Warmup, Listing, Song } kind;
  std::string key;     // Listing: key of the listing; Song: video id
  std::string target;  // Listing: "ytsearch20:<query>" or playlist URL
};

std::string jobId(const Job& job) {
  switch (job.kind) {
    case Job::Warmup:
      return "warmup";
    case Job::Listing:
      return "l:" + job.key;
    case Job::Song:
      return "v:" + job.key;
  }
  return "";
}

// Shared by every instance (a new instance is made each time the settings change).
SRWLOCK g_lock = SRWLOCK_INIT;
std::map<std::string, Video> g_known;  // videos seen in listings, by id (names for index.tsv)
std::deque<Job> g_jobs;               // waiting jobs: warm-up and listings first, then songs
std::set<std::string> g_pending;      // jobIds waiting or running, and songs being fetched for the game
struct Failure {
  DWORD at = 0;  // tick
  std::string error;
};
std::map<std::string, Failure> g_failed;  // listing key -> its last failure
std::set<std::string> g_prefetchFailed;   // not fetched in advance again in this session
bool g_workerRunning = false;
// Last failed installation of the tools: not tried again for a few minutes (each try downloads again).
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

bool french() { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH; }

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

std::string readFile(const std::wstring& path, size_t limit = SIZE_MAX) {
  std::string out;
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return out;
  char buffer[8192];
  DWORD got = 0;
  while (out.size() < limit && ReadFile(f, buffer, sizeof buffer, &got, nullptr) && got > 0) out.append(buffer, got);
  CloseHandle(f);
  if (out.size() > limit) out.resize(limit);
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

// Adds a fetched song to index.tsv (R:\\YouTube\\Downloaded) unless it is there already.
// The whole index is rewritten through writeFile(), so a failed write leaves the old file
// intact; an unterminated last line (hand edit, older append) is closed first so the new
// record never merges with it. A failure is logged; the next open of the song tries again.
SRWLOCK g_indexLock = SRWLOCK_INIT;

void indexSong(const std::string& id) {
  const std::wstring index = config().youtubeDir + L"index.tsv";
  AcquireSRWLockExclusive(&g_indexLock);
  std::string text = readFile(index);
  // A read that came up short (file locked, I/O error) must not be written back as the index.
  bool skip = text.size() != fileSize(index);
  if (skip) log(L"YouTube: cannot read index.tsv, %hs not added this time", id.c_str());
  for (const Video& v : youtube::parseIndex(text)) {
    if (v.id == id) skip = true;
  }
  if (!skip) {
    Video v{id, id, "", 1};
    {
      Locked lock;
      auto known = g_known.find(id);
      if (known != g_known.end()) v = known->second;
    }
    if (!text.empty() && text.back() != '\n') text += '\n';
    if (!writeFile(index, text + youtube::indexLine(v))) {
      log(L"YouTube: cannot add %hs to index.tsv (error %lu)", id.c_str(), GetLastError());
    }
  }
  ReleaseSRWLockExclusive(&g_indexLock);
}

std::wstring dirPath(const wchar_t* sub = L"") {
  std::wstring path = config().youtubeDir + sub;
  CreateDirectoryW(config().youtubeDir.c_str(), nullptr);
  if (*sub) CreateDirectoryW(path.c_str(), nullptr);
  return path;
}

std::wstring songPath(const std::string& id) { return config().youtubeDir + fromUtf8(id) + L".mp3"; }
std::wstring prefetchPath(const std::string& id) { return dirPath(L"prefetch\\") + fromUtf8(id) + L".mp3"; }

// A song file present, with its tags (songs fetched by older versions have none).
bool songUsable(const std::wstring& path) {
  return fileSize(path) > 0 && youtube::hasArtistTag(readFile(path, kTagBytes));
}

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

bool loadStored(const std::string& key, youtube::Listing& out, int64_t& storedAt) {
  storedAt = 0;
  if (!youtube::parseStoredVideos(readFile(resultsPath(key)), storedAt, out.title, out.videos)) return false;
  remember(out.videos);
  return true;
}

bool fresh(int64_t storedAt) { return nowUnix() >= storedAt && nowUnix() - storedAt < kRefreshSeconds; }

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

// Songs fetched in advance a week ago and never opened.
void cleanPrefetch() {
  const std::wstring dir = dirPath(L"prefetch\\");
  WIN32_FIND_DATAW data;
  HANDLE find = FindFirstFileW((dir + L"*").c_str(), &data);
  if (find == INVALID_HANDLE_VALUE) return;
  FILETIME now;
  GetSystemTimeAsFileTime(&now);
  const uint64_t nowTicks = (static_cast<uint64_t>(now.dwHighDateTime) << 32) | now.dwLowDateTime;
  do {
    if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
    const uint64_t written =
        (static_cast<uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
    if (nowTicks > written && (nowTicks - written) / 10000000ull > static_cast<uint64_t>(kPrefetchKeepSeconds)) {
      DeleteFileW((dir + data.cFileName).c_str());
    }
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

// Results of a search ("ytsearch20:<query>") or playlist (its URL) from YouTube, stored.
bool fetchFromYoutube(const std::string& key, const std::string& target, youtube::Listing& out, std::string& error) {
  ReentryGuard guard;
  if (!toolsReady(error)) return false;
  const std::wstring command = youtube::quoteArg(youtube::tools::ytdlp()) +
                               L" --encoding utf-8 --no-warnings --flat-playlist -J -- " +
                               youtube::quoteArg(fromUtf8(target));
  process::Result r = process::run(command, kListTimeoutMs);
  if (!r.started) {
    error = "yt-dlp cannot start";
  } else if (r.timedOut) {
    error = "yt-dlp timed out";
  } else if (r.exitCode != 0) {
    error = "yt-dlp failed (exit code " + std::to_string(r.exitCode) + ")";
  } else if (youtube::parseListing(r.out, out, error)) {
    remember(out.videos);
    // The pages and the drive read the stored results only: without them the listing failed.
    if (!writeFile(resultsPath(key), youtube::serializeVideos(nowUnix(), out.title, out.videos))) {
      error = "cannot store the results in riffracer-reborn-youtube (error " + std::to_string(GetLastError()) + ")";
      return false;
    }
    return true;
  }
  return false;
}

// Fetches a song as a tagged MP3 into `dest`.
bool fetchSong(const std::string& id, const std::wstring& dest, std::string& error) {
  ReentryGuard guard;
  if (!toolsReady(error)) return false;
  const std::wstring tmp = dirPath(L"tmp\\");
  std::wstring tools = config().toolsDir;
  if (!tools.empty() && tools.back() == L'\\') tools.pop_back();
  process::Result r = process::run(
      youtube::fetchCommand(youtube::tools::ytdlp(), tools, tmp + L"%(id)s.%(ext)s", id), kFetchTimeoutMs);
  const std::wstring fetched = tmp + fromUtf8(id) + L".mp3";
  bool ok = false;
  if (!r.started) {
    error = "yt-dlp cannot start";
  } else if (r.timedOut) {
    error = "yt-dlp timed out";
  } else if (r.exitCode != 0) {
    error = "yt-dlp failed (exit code " + std::to_string(r.exitCode) + ")";
  } else if (!fileExists(fetched) || fileSize(fetched) == 0) {
    error = "yt-dlp produced no MP3 file";
  } else if (!MoveFileExW(fetched.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
    error = "cannot move the song into riffracer-reborn-youtube (error " + std::to_string(GetLastError()) + ")";
  } else {
    ok = true;
  }
  cleanTemp(id);
  return ok;
}

// --- Worker -------------------------------------------------------------------

DWORD WINAPI workerThread(void*);

void enqueue(const Job& job) {
  bool start = false;
  {
    Locked lock;
    if (!g_pending.insert(jobId(job)).second) return;
    if (job.kind == Job::Song) {
      g_jobs.push_back(job);
    } else {
      // Before the songs: listings are what the player is waiting for.
      auto firstSong = std::find_if(g_jobs.begin(), g_jobs.end(), [](const Job& j) { return j.kind == Job::Song; });
      g_jobs.insert(job.kind == Job::Warmup ? g_jobs.begin() : firstSong, job);
    }
    if (!g_workerRunning) g_workerRunning = start = true;
  }
  if (!start) return;
  HANDLE thread = CreateThread(nullptr, 0, workerThread, nullptr, 0, nullptr);
  if (thread) {
    CloseHandle(thread);
    return;
  }
  log(L"YouTube: cannot start the background worker (error %lu)", GetLastError());
  Locked lock;
  for (const Job& j : g_jobs) g_pending.erase(jobId(j));
  g_jobs.clear();
  g_workerRunning = false;
}

// Asks for the results of a listing, unless its last try failed a moment ago (returns false
// then: the listing shows its stored results, or the failure folder).
bool requestListing(const std::string& key, const std::string& target) {
  {
    Locked lock;
    auto failed = g_failed.find(key);
    if (failed != g_failed.end() && GetTickCount() - failed->second.at < kRetryMs) return false;
  }
  enqueue(Job{Job::Listing, key, target});
  return true;
}

// The first songs of a listing, fetched in advance: opening them does not wait for YouTube.
void prefetch(const std::vector<Video>& videos) {
  const size_t count = std::min<size_t>(config().youtubePrefetch, videos.size());
  for (size_t i = 0; i < count; ++i) {
    const std::string& id = videos[i].id;
    {
      Locked lock;
      if (g_prefetchFailed.count(id)) continue;
    }
    if (fileExists(songPath(id)) || fileExists(prefetchPath(id))) continue;
    enqueue(Job{Job::Song, id, ""});
  }
}

// What yt-dlp lists for a key: a search, the address of a video saved as a search, or a playlist.
std::string listingTarget(const std::string& key) {
  if (key.rfind("s/q/", 0) == 0) {
    const std::string id = youtube::videoIdFromUrl(key.substr(4));
    return id.empty() ? "ytsearch20:" + key.substr(4) : youtube::videoUrl(id);
  }
  if (key.rfind("p/", 0) == 0) return key.substr(2);
  return "";
}

void runListing(const Job& job) {
  if (!sourceSettings().youtubeEnabled) return;  // disabled since it was queued
  youtube::Listing listing;
  std::string error;
  if (fetchFromYoutube(job.key, job.target, listing, error)) {
    log(L"YouTube \"%hs\": %u results", job.key.c_str(), static_cast<unsigned>(listing.videos.size()));
    Locked lock;
    g_failed.erase(job.key);
    return;
  }
  const bool stored = fileExists(resultsPath(job.key));
  log(L"YouTube \"%hs\": %hs%ls", job.key.c_str(), error.c_str(), stored ? L", stored results used" : L"");
  Locked lock;
  g_failed[job.key] = Failure{GetTickCount(), error};
}

void runSong(const std::string& id) {
  if (!sourceSettings().youtubeEnabled) return;  // disabled since it was queued
  if (fileExists(songPath(id)) || fileExists(prefetchPath(id))) return;
  std::string error;
  if (fetchSong(id, prefetchPath(id), error)) {
    log(L"YouTube: %hs fetched in advance", id.c_str());
    return;
  }
  log(L"YouTube: fetching %hs in advance failed: %hs", id.c_str(), error.c_str());
  Locked lock;
  g_prefetchFailed.insert(id);
}

// Tools installed and updated, saved searches and playlists refreshed.
void runWarmup() {
  cleanPrefetch();
  if (!sourceSettings().youtubeEnabled) return;  // disabled since it was queued
  std::string error;
  if (!toolsReady(error)) return;
  youtube::tools::updateIfDue();
  const SourceSettings settings = sourceSettings();
  if (!settings.youtubeEnabled) return;
  std::vector<std::string> keys;
  for (const std::wstring& q : settings.youtubeSearches) keys.push_back("s/q/" + toUtf8(q));
  for (const std::wstring& url : settings.youtubePlaylists) keys.push_back("p/" + toUtf8(url));
  for (const std::string& key : keys) {
    youtube::Listing listing;
    int64_t storedAt = 0;
    if (!loadStored(key, listing, storedAt) || !fresh(storedAt)) requestListing(key, listingTarget(key));
  }
}

DWORD WINAPI workerThread(void*) {
  ReentryGuard guard;
  for (;;) {
    Job job;
    {
      Locked lock;
      if (g_jobs.empty()) {
        g_workerRunning = false;
        return 0;
      }
      job = g_jobs.front();
      g_jobs.pop_front();
    }
    switch (job.kind) {
      case Job::Warmup:
        runWarmup();
        break;
      case Job::Listing:
        runListing(job);
        break;
      case Job::Song:
        runSong(job.key);
        break;
    }
    Locked lock;
    g_pending.erase(jobId(job));
  }
}

// Takes the fetching of a song for the game: a song waiting in the queue is taken from it;
// a song being fetched in advance is waited for. False after `timeoutMs`.
bool claimSong(const std::string& id, DWORD timeoutMs) {
  const std::string pending = "v:" + id;
  const DWORD start = GetTickCount();
  bool waited = false;
  for (;;) {
    {
      Locked lock;
      auto queued = std::find_if(g_jobs.begin(), g_jobs.end(),
                                 [&](const Job& j) { return j.kind == Job::Song && j.key == id; });
      if (queued != g_jobs.end()) {
        g_jobs.erase(queued);  // its g_pending entry now belongs to the caller
        return true;
      }
      if (g_pending.insert(pending).second) return true;
    }
    if (!waited) {
      log(L"YouTube: waiting for %hs, being fetched in advance", id.c_str());
      waited = true;
    }
    if (GetTickCount() - start > timeoutMs) return false;
    Sleep(100);
  }
}

void releaseSong(const std::string& id) {
  Locked lock;
  g_pending.erase("v:" + id);
}

// --- Listing items ----------------------------------------------------------------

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
  const std::wstring early = config().youtubeDir + L"prefetch\\" + fromUtf8(v.id) + L".mp3";
  item.size = fileExists(local) ? fileSize(local) : fileExists(early) ? fileSize(early) : youtube::estimatedSize(v);
  item.key = "v/" + v.id;
  return item;
}

std::vector<Item> songs(const std::vector<Video>& videos) {
  std::vector<Item> items;
  for (const Video& v : videos) items.push_back(song(v, youtube::fileName(v)));
  return items;
}

// Folder shown while the results of a listing are fetched, or after a failure.
Item placeholder(bool failed) {
  return folder(failed ? youtube::failedFolderName(french()) : youtube::pendingFolderName(french()), "x");
}

class YoutubeSource : public Source {
 public:
  explicit YoutubeSource(const SourceSettings& settings) : settings_(settings) {
    // In the background from the start: tools, then the saved searches and playlists.
    enqueue(Job{Job::Warmup, "", ""});
  }

  bool list(const std::string& key, std::vector<Item>& items, std::string& error) override {
    items.clear();
    if (key.empty()) {
      items = {folder(L"Search", "s"), folder(L"Playlists", "p"), folder(L"Downloaded", "d")};
      return true;
    }
    if (key == "x") return true;
    if (key == "s") {
      items.push_back(folder(L"New search", "s/new"));
      for (const std::wstring& query : settings_.youtubeSearches) {
        const std::string searchKey = "s/q/" + toUtf8(query);
        const std::string id = youtube::videoIdFromUrl(toUtf8(query));
        if (id.empty()) {
          items.push_back(folder(query, searchKey));
          continue;
        }
        // Address of a video: the folder takes the title of the video once fetched.
        youtube::Listing listing;
        int64_t storedAt = 0;
        const bool stored = loadStored(searchKey, listing, storedAt);
        if (!stored || !fresh(storedAt)) requestListing(searchKey, listingTarget(searchKey));
        items.push_back(folder(stored && !listing.title.empty() ? fromUtf8(listing.title) : L"Video " + fromUtf8(id),
                               searchKey));
      }
      return true;
    }
    if (key == "p") {
      // Folders named by the playlist title, once the playlist was fetched; its URL until then.
      for (const std::wstring& url : settings_.youtubePlaylists) {
        const std::string playlistKey = "p/" + toUtf8(url);
        youtube::Listing listing;
        int64_t storedAt = 0;
        const bool stored = loadStored(playlistKey, listing, storedAt);
        if (!stored || !fresh(storedAt)) requestListing(playlistKey, toUtf8(url));
        items.push_back(folder(stored && !listing.title.empty() ? fromUtf8(listing.title) : url, playlistKey));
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
      items.push_back(folder(youtube::browserFolderName(french()), "x"));
      return true;
    }
    if (key.rfind("s/q/", 0) == 0 || key.rfind("p/", 0) == 0) {
      ReentryGuard guard;
      youtube::Listing listing;
      int64_t storedAt = 0;
      if (!loadStored(key, listing, storedAt)) {
        items.push_back(placeholder(!requestListing(key, listingTarget(key))));
        return true;
      }
      if (!fresh(storedAt)) requestListing(key, listingTarget(key));
      if (key[0] == 's') {
        items = songs(listing.videos);
      } else {
        for (size_t i = 0; i < listing.videos.size(); ++i) {
          const Video& v = listing.videos[i];
          items.push_back(song(v, youtube::playlistFileName(v, i, listing.videos.size())));
        }
      }
      prefetch(listing.videos);
      return true;
    }
    error = "unknown YouTube folder";
    return false;
  }

  bool open(const std::string& key, std::vector<Item>& items, std::string& error, bool& settingsChanged) override {
    settingsChanged = false;
    // The search is typed in the settings page: the game goes on meanwhile, and the search
    // shows up as a folder of YouTube\Search.
    if (key == "s/new") web::openPage(web::Page::Search);
    return list(key, items, error);
  }

  // Listings without results yet are not kept by the drive: they change as soon as the
  // results arrive.
  bool cacheable(const std::string& key) override {
    if (key == "s/new" || key == "x") return false;
    ReentryGuard guard;
    if (key.rfind("s/q/", 0) == 0 || key.rfind("p/", 0) == 0) return fileExists(resultsPath(key));
    if (key == "p") {
      for (const std::wstring& url : settings_.youtubePlaylists) {
        if (!fileExists(resultsPath("p/" + toUtf8(url)))) return false;
      }
    }
    return true;
  }

  std::optional<std::wstring> permanentFile(const std::string& key) override {
    if (key.rfind("v/", 0) != 0 || !youtube::validId(key.substr(2))) return std::nullopt;
    dirPath();
    return songPath(key.substr(2));
  }

  bool permanentFileUsable(const std::string& key, const std::wstring& file) override {
    ReentryGuard guard;
    if (!songUsable(file)) return false;
    // A song opened again: repairs an index line that could not be written before.
    if (key.rfind("v/", 0) == 0) indexSong(key.substr(2));
    return true;
  }

  http::Result download(const std::string& key, const std::wstring& file) override {
    ReentryGuard guard;
    http::Result result;
    const std::string id = key.size() > 2 ? key.substr(2) : "";
    if (key.rfind("v/", 0) != 0 || !youtube::validId(id)) {
      result.error = "unknown YouTube song";
      return result;
    }
    if (songUsable(file)) {
      indexSong(id);  // repairs an index line that could not be written before
      result.ok = true;
      result.status = 200;
      return result;
    }
    if (!claimSong(id, kFetchTimeoutMs)) {
      result.error = "the song is still being fetched in advance";
      return result;
    }
    bool ok = songUsable(file);
    const std::wstring early = prefetchPath(id);
    if (!ok && songUsable(early)) {
      ok = MoveFileExW(early.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) != 0;
      if (!ok) {
        result.error =
            "cannot move the song into riffracer-reborn-youtube (error " + std::to_string(GetLastError()) + ")";
      }
    } else if (!ok) {
      DeleteFileW(early.c_str());
      ok = fetchSong(id, file, result.error);
    }
    releaseSong(id);
    if (!ok) return result;
    indexSong(id);
    result.ok = true;
    result.status = 200;
    return result;
  }

 private:
  const SourceSettings settings_;
};

}  // namespace

YoutubeResults youtubeResults(const std::string& key) {
  ReentryGuard guard;
  YoutubeResults out;
  const std::string target = listingTarget(key);
  if (target.empty()) {
    out.state = YoutubeResults::State::Failed;
    out.error = "unknown YouTube listing";
    return out;
  }
  youtube::Listing listing;
  int64_t storedAt = 0;
  if (loadStored(key, listing, storedAt)) {
    if (!fresh(storedAt)) requestListing(key, target);
    out.state = YoutubeResults::State::Ready;
    out.title = listing.title;
    out.videos = listing.videos;
    for (const Video& v : listing.videos) out.fetched.push_back(fileExists(songPath(v.id)));
    return out;
  }
  if (requestListing(key, target)) return out;
  out.state = YoutubeResults::State::Failed;
  Locked lock;
  auto failed = g_failed.find(key);
  if (failed != g_failed.end()) out.error = failed->second.error;
  return out;
}

std::shared_ptr<Source> createYoutube(const SourceSettings& settings) {
  if (!settings.youtubeEnabled) return nullptr;
  return std::make_shared<YoutubeSource>(settings);
}

}  // namespace mod::sources

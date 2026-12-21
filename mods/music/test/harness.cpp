// Test program for the music mod, run under Wine (see run-wine-test.sh).
// Loads xinput1_3.dll the way the game does, then calls the same Windows and
// C runtime functions as the game's file browser and audio decoders.
// Expects the fake servers of fake-server.mts and the ini written by the CI.

#include <winsock2.h>

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../src/youtube_data.h"

static int g_failures = 0;
// On GitHub Actions, failed checks are summarised in a single annotation.
static const bool g_ci = getenv("GITHUB_ACTIONS") != nullptr;
static std::string g_failed;

#define CHECK(cond, ...)                          \
  do {                                            \
    if (cond) {                                   \
      printf("ok   - ");                          \
    } else {                                      \
      printf("FAIL - ");                          \
      ++g_failures;                               \
      char msg_[256];                             \
      snprintf(msg_, sizeof(msg_), __VA_ARGS__);  \
      g_failed += std::string("%0A- ") + msg_;    \
    }                                             \
    printf(__VA_ARGS__);                          \
    printf("\n");                                 \
  } while (0)

static std::vector<std::wstring> listDir(const wchar_t* pattern) {
  std::vector<std::wstring> names;
  WIN32_FIND_DATAW data;
  HANDLE h = FindFirstFileW(pattern, &data);
  if (h == INVALID_HANDLE_VALUE) return names;
  do {
    names.push_back(data.cFileName);
  } while (FindNextFileW(h, &data));
  FindClose(h);
  return names;
}

static bool contains(const std::vector<std::wstring>& v, const wchar_t* s) {
  for (const auto& x : v)
    if (x == s) return true;
  return false;
}

static std::string readAll(FILE* f) {
  std::string out;
  char buffer[4096];
  size_t n;
  while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0) out.append(buffer, n);
  return out;
}

static std::string readFile(const std::wstring& path) {
  FILE* f = _wfopen(path.c_str(), L"rb");
  if (!f) return "";
  std::string content = readAll(f);
  fclose(f);
  return content;
}

static bool fileExists(const std::wstring& path) {
  DWORD a = GetFileAttributesW(path.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static size_t countOf(const std::string& text, const std::string& part) {
  size_t n = 0;
  for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) ++n;
  return n;
}

// Entries of a folder without "." and "..".
static std::vector<std::wstring> entries(const wchar_t* pattern) {
  std::vector<std::wstring> out;
  for (const auto& n : listDir(pattern))
    if (n != L"." && n != L"..") out.push_back(n);
  return out;
}

// YouTube results are fetched in the background: until they arrive, a search or playlist
// shows a placeholder folder. Lists the folder again until `ready` (at most 30 seconds).
template <typename Ready>
static std::vector<std::wstring> entriesWhen(const wchar_t* pattern, Ready ready) {
  std::vector<std::wstring> found;
  for (int i = 0; i < 150; ++i) {
    found = entries(pattern);
    if (ready(found)) break;
    Sleep(200);
  }
  return found;
}

static bool frenchUi() { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH; }

static bool placeholderOnly(const std::vector<std::wstring>& found) {
  return found.size() == 1 && (found[0] == mod::youtube::pendingFolderName(frenchUi()) ||
                               found[0] == mod::youtube::failedFolderName(frenchUi()));
}

// Entries of a search or playlist once its results are there.
static std::vector<std::wstring> results(const wchar_t* pattern) {
  return entriesWhen(pattern, [](const std::vector<std::wstring>& found) { return !placeholderOnly(found); });
}

// --- Settings page: HTTP on 127.0.0.1, port from [web] in the ini ---------------------

static unsigned g_webPort = 0;

struct HttpReply {
  int status = 0;
  std::string body;
};

// One request to the settings page. `changeHeader`: the X-Riff-Reborn header that every
// change needs; `host` replaces the Host header (checks against other sites).
static HttpReply httpTo(unsigned port, const char* method, const std::string& path, const std::string& body,
                        bool changeHeader, const std::string& host);

static HttpReply http(const char* method, const std::string& path, const std::string& body = "",
                      bool changeHeader = true, const std::string& host = "") {
  return httpTo(g_webPort, method, path, body, changeHeader, host);
}

static HttpReply httpTo(unsigned port, const char* method, const std::string& path, const std::string& body,
                        bool changeHeader, const std::string& host) {
  HttpReply reply;
  SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s == INVALID_SOCKET) return reply;
  DWORD timeout = 60000;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout);
  sockaddr_in address = {};
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<u_short>(port));
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (connect(s, reinterpret_cast<sockaddr*>(&address), sizeof address) != 0) {
    closesocket(s);
    return reply;
  }
  std::string request = std::string(method) + " " + path + " HTTP/1.1\r\nHost: " +
                        (host.empty() ? "127.0.0.1:" + std::to_string(port) : host) + "\r\nConnection: close\r\n";
  if (changeHeader) request += "X-Riff-Reborn: 1\r\n";
  if (!body.empty()) request += "Content-Type: application/json\r\n";
  request += "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
  send(s, request.data(), static_cast<int>(request.size()), 0);
  std::string data;
  char buffer[4096];
  int n;
  while ((n = recv(s, buffer, sizeof buffer, 0)) > 0) data.append(buffer, static_cast<size_t>(n));
  closesocket(s);
  if (data.rfind("HTTP/1.1 ", 0) == 0) reply.status = atoi(data.c_str() + 9);
  size_t end = data.find("\r\n\r\n");
  if (end != std::string::npos) reply.body = data.substr(end + 4);
  return reply;
}

static bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

// The YouTube folder. The tools (fake-ytdlp.cpp as yt-dlp.exe, an archive holding it as
// ffmpeg.exe) were installed from the fake tools server by the mod.
static void youtubeDrive(const std::wstring& dir) {
  const std::wstring songs = dir + L"riffracer-reborn-youtube\\";
  const std::wstring tools = dir + L"riffracer-reborn-tools\\";
  const std::wstring ini = dir + L"riffracer-reborn.ini";

  auto yt = entries(L"R:\\YouTube\\*");
  CHECK(yt.size() == 3 && contains(yt, L"Search") && contains(yt, L"Playlists") && contains(yt, L"Downloaded"),
        "R:\\YouTube contains Search, Playlists and Downloaded (got %u entries)", static_cast<unsigned>(yt.size()));

  auto searches = entries(L"R:\\YouTube\\Search\\*");
  CHECK(searches.size() == 2 && contains(searches, L"New search") && contains(searches, L"Canalla"),
        "R:\\YouTube\\Search lists New search and the saved search (got %u entries)",
        static_cast<unsigned>(searches.size()));

  const wchar_t* result = L"R:\\YouTube\\Search\\Canalla\\Fake Channel - Canalla.mp3";
  auto canalla = results(L"R:\\YouTube\\Search\\Canalla\\*");
  CHECK(canalla.size() == 1 && canalla[0] == L"Fake Channel - Canalla.mp3",
        "saved search: one result, the live stream dropped (got %u entries)", static_cast<unsigned>(canalla.size()));
  WIN32_FIND_DATAW data;
  HANDLE h = FindFirstFileW(result, &data);
  CHECK(h != INVALID_HANDLE_VALUE && data.nFileSizeLow == 200 * 24000, "result size estimated from its duration");
  if (h != INVALID_HANDLE_VALUE) FindClose(h);

  // The fake yt-dlp names every playlist "Road trip": the second one is numbered.
  // Named by their URL until fetched.
  auto playlists = entriesWhen(L"R:\\YouTube\\Playlists\\*", [](const std::vector<std::wstring>& found) {
    return contains(found, L"Road trip") && contains(found, L"Road trip (2)");
  });
  CHECK(playlists.size() == 2 && contains(playlists, L"Road trip") && contains(playlists, L"Road trip (2)"),
        "playlist folders named by their title (got %u entries)", static_cast<unsigned>(playlists.size()));
  auto trip = results(L"R:\\YouTube\\Playlists\\Road trip\\*");
  CHECK(trip.size() == 3 && contains(trip, L"01 - Band - First.mp3") && contains(trip, L"03 - Band - Broken.mp3"),
        "playlist songs numbered in order (got %u entries)", static_cast<unsigned>(trip.size()));

  // New search: the folder points to the settings page at once; the search typed there is
  // saved, fetched in the background and listed in Search.
  DWORD before = GetTickCount();
  auto newSearch = entries(L"R:\\YouTube\\Search\\New search\\*");
  CHECK(newSearch.size() == 1 && newSearch[0] == mod::youtube::browserFolderName(frenchUi()) &&
            GetTickCount() - before < 2000,
        "New search: one entry pointing to the web browser, at once");
  HttpReply searched = http("POST", "/api/youtube/search", R"({"query":"  say \"hi\" & bye "})");
  CHECK(searched.status == 200 && has(searched.body, "\"key\":\"s/q/say \\\"hi\\\" & bye\""),
        "search sent from the settings page (%s)", searched.body.c_str());
  HttpReply ready;
  for (int i = 0; i < 150; ++i) {
    ready = http("GET", "/api/youtube/results?key=s%2Fq%2Fsay%20%22hi%22%20%26%20bye");
    if (has(ready.body, "\"state\":\"ready\"")) break;
    Sleep(200);
  }
  CHECK(has(ready.body, "\"state\":\"ready\"") && has(ready.body, "\"channel\":\"Fake Channel\""),
        "search results shown on the settings page (%s)", ready.body.c_str());
  wchar_t saved[256] = {};
  GetPrivateProfileStringW(L"youtube", L"search2", L"", saved, 256, ini.c_str());
  CHECK(std::wstring(saved) == L"say \"hi\" & bye", "query saved as search2");
  auto withNew = entries(L"R:\\YouTube\\Search\\*");
  CHECK(withNew.size() == 3 && contains(withNew, L"say _hi_ & bye"), "the new search is in Search");
  auto found = results(L"R:\\YouTube\\Search\\say _hi_ & bye\\*");
  CHECK(found.size() == 1 && found[0] == L"Fake Channel - say _hi_ & bye.mp3", "new search results listed in the game");

  // YouTube links typed in the search: a video becomes a search of its address, a playlist
  // is added to the playlists, another site is refused.
  HttpReply linked = http("POST", "/api/youtube/search", R"({"query":"https://youtu.be/LinkVid01?si=share"})");
  CHECK(linked.status == 200 && has(linked.body, "\"key\":\"s/q/https://www.youtube.com/watch?v=LinkVid01\""),
        "video link sent from the settings page (%s)", linked.body.c_str());
  for (int i = 0; i < 150 && !has(linked.body, "\"state\":\"ready\""); ++i) {
    Sleep(200);
    linked = http("GET", "/api/youtube/results?key=s%2Fq%2Fhttps%3A%2F%2Fwww.youtube.com%2Fwatch%3Fv%3DLinkVid01");
  }
  CHECK(has(linked.body, "\"state\":\"ready\"") && has(linked.body, "\"title\":\"Linked song\""),
        "video link fetched (%s)", linked.body.c_str());
  GetPrivateProfileStringW(L"youtube", L"search3", L"", saved, 256, ini.c_str());
  CHECK(std::wstring(saved) == L"https://www.youtube.com/watch?v=LinkVid01", "video link saved as search3");
  CHECK(contains(entries(L"R:\\YouTube\\Search\\*"), L"Linked song"), "video link folder named after the video");
  auto linkedSongs = results(L"R:\\YouTube\\Search\\Linked song\\*");
  CHECK(linkedSongs.size() == 1 && linkedSongs[0] == L"Linker - Linked song.mp3", "video link song listed in the game");
  HttpReply playlistLink =
      http("POST", "/api/youtube/search", R"({"query":"https://www.youtube.com/playlist?list=PLlinked"})");
  CHECK(playlistLink.status == 200 && has(playlistLink.body, "\"key\":\"p/https://www.youtube.com/playlist?list=PLlinked\""),
        "playlist link sent from the search (%s)", playlistLink.body.c_str());
  bool playlistSaved = false;
  for (int i = 1; i <= 9 && !playlistSaved; ++i) {
    GetPrivateProfileStringW(L"youtube", (L"playlist" + std::to_wstring(i)).c_str(), L"", saved, 256, ini.c_str());
    playlistSaved = std::wstring(saved) == L"https://www.youtube.com/playlist?list=PLlinked";
  }
  CHECK(playlistSaved, "playlist link added to the playlists");
  CHECK(http("POST", "/api/youtube/search", R"({"query":"https://example.com/watch?v=abc"})").status == 400,
        "link of another site refused");

  // Fetching a song: kept in riffracer-reborn-youtube, listed in Downloaded, fetched once.
  FILE* f = _wfopen(result, L"rb");
  CHECK(f != nullptr, "_wfopen on a YouTube result");
  std::string content = f ? readAll(f) : "";
  if (f) fclose(f);
  CHECK(content.rfind("ID3TPE1fake-s", 0) == 0, "song fetched by yt-dlp, with its tags (\"%s\")", content.c_str());
  const std::string id = content.size() > 12 ? content.substr(12) : "?";
  CHECK(readFile(tools + L"fake-ytdlp.log").find("[--embed-metadata] [--parse-metadata] [title:(?P<artist>.+?) - "
                                                 "(?P<title>.+)]") != std::string::npos,
        "yt-dlp asked for the tags (artist and title from the video title)");
  const std::wstring kept = songs + std::wstring(id.begin(), id.end()) + L".mp3";
  CHECK(fileExists(kept), "song kept in riffracer-reborn-youtube");
  CHECK(readFile(songs + L"index.tsv").find(id + "\tFake Channel\tCanalla\t") != std::string::npos,
        "song listed in index.tsv");
  auto downloaded = entries(L"R:\\YouTube\\Downloaded\\*");
  CHECK(downloaded.size() == 1 && downloaded[0] == L"Fake Channel - Canalla.mp3", "song listed in Downloaded");
  const std::string watch = "watch?v=" + id;
  const size_t fetches = countOf(readFile(tools + L"fake-ytdlp.log"), watch);
  f = _wfopen(L"R:\\YouTube\\Downloaded\\Fake Channel - Canalla.mp3", L"rb");
  CHECK(f && readAll(f) == content, "song opened again from Downloaded");
  if (f) fclose(f);
  CHECK(countOf(readFile(tools + L"fake-ytdlp.log"), watch) == fetches, "song not fetched twice");

  // A song fetched by an older version, without tags: fetched again when opened.
  f = _wfopen(kept.c_str(), L"wb");
  if (f) {
    fputs("ID3old", f);
    fclose(f);
  }
  f = _wfopen(L"R:\\YouTube\\Downloaded\\Fake Channel - Canalla.mp3", L"rb");
  const std::string retagged = f ? readAll(f) : "";
  if (f) fclose(f);
  CHECK(retagged == content && countOf(readFile(tools + L"fake-ytdlp.log"), watch) == fetches + 1,
        "song without tags fetched again (\"%s\")", retagged.c_str());

  // The first songs of a listing are fetched in advance: opening one does not call yt-dlp.
  const std::wstring early = songs + L"prefetch\\pl1.mp3";
  for (int i = 0; i < 150 && !fileExists(early); ++i) Sleep(200);
  CHECK(fileExists(early), "first playlist song fetched in advance");
  const size_t pl1 = countOf(readFile(tools + L"fake-ytdlp.log"), "watch?v=pl1");
  f = _wfopen(L"R:\\YouTube\\Playlists\\Road trip\\01 - Band - First.mp3", L"rb");
  const std::string first = f ? readAll(f) : "";
  if (f) fclose(f);
  CHECK(first == "ID3TPE1fake-pl1" && countOf(readFile(tools + L"fake-ytdlp.log"), "watch?v=pl1") == pl1,
        "song fetched in advance opened without yt-dlp (\"%s\")", first.c_str());
  CHECK(fileExists(songs + L"pl1.mp3") && !fileExists(early) &&
            readFile(songs + L"index.tsv").find("pl1\tBand\tFirst\t") != std::string::npos,
        "song fetched in advance moved into riffracer-reborn-youtube and listed in index.tsv");

  // A failed fetch leaves nothing behind.
  HANDLE broken = CreateFileW(L"R:\\YouTube\\Playlists\\Road trip\\03 - Band - Broken.mp3", GENERIC_READ,
                              FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  CHECK(broken == INVALID_HANDLE_VALUE, "failed fetch: the song cannot be opened");
  if (broken != INVALID_HANDLE_VALUE) CloseHandle(broken);
  CHECK(!fileExists(songs + L"fail.mp3") && !fileExists(songs + L"tmp\\fail.webm") &&
            readFile(songs + L"index.tsv").find("fail\t") == std::string::npos,
        "failed fetch: no file, no temporary file, no index line");

  // YouTube unreachable (yt-dlp fails) and stored results out of date: the stored results are listed.
  WIN32_FIND_DATAW stored;
  HANDLE find = FindFirstFileW((songs + L"results\\*.txt").c_str(), &stored);
  if (find != INVALID_HANDLE_VALUE) {
    do {
      std::wstring path = songs + L"results\\" + stored.cFileName;
      std::string text = readFile(path);
      size_t tab = text.find('\t');
      if (tab == std::string::npos) continue;
      FILE* w = _wfopen(path.c_str(), L"wb");
      if (!w) continue;
      std::string old = "#0" + text.substr(tab);
      fwrite(old.data(), 1, old.size(), w);
      fclose(w);
    } while (FindNextFileW(find, &stored));
    FindClose(find);
  }
  // The folder was listed above: saving the settings again empties the listings cache, so
  // that the listing below asks YouTube again (state of the page as body: same settings).
  auto relist = [&] {
    HttpReply current = http("GET", "/api/state");
    return current.status == 200 && http("POST", "/api/sources", current.body).status == 200;
  };
  CHECK(relist(), "settings saved again (listings cache emptied)");
  SetEnvironmentVariableW(L"FAKE_YTDLP_FAIL", L"1");
  const std::wstring logPath = dir + L"riffracer-reborn.log";
  const size_t logBefore = readFile(logPath).size();
  const std::wstring storedSong = L"Fake Channel - say _hi_ & bye.mp3";
  auto offline = entries(L"R:\\YouTube\\Search\\say _hi_ & bye\\*");
  CHECK(offline.size() == 1 && offline[0] == storedSong, "yt-dlp failing: stored results listed (got %u entries)",
        static_cast<unsigned>(offline.size()));
  bool refreshFailed = false;
  for (int i = 0; i < 150 && !refreshFailed; ++i) {
    std::string log = readFile(logPath);
    refreshFailed = log.size() > logBefore &&
                    log.find("yt-dlp failed (exit code 1), stored results used", logBefore) != std::string::npos;
    if (!refreshFailed) Sleep(100);
  }
  CHECK(refreshFailed, "yt-dlp failing: the refresh of the stored results failed (logged)");
  CHECK(relist(), "settings saved again after the failed refresh");
  offline = entries(L"R:\\YouTube\\Search\\say _hi_ & bye\\*");
  CHECK(offline.size() == 1 && offline[0] == storedSong,
        "yt-dlp failing: stored results still listed after the failed refresh (got %u entries)",
        static_cast<unsigned>(offline.size()));
  CHECK(contains(entries(L"R:\\Jellyfin\\*"), L"Albums"), "yt-dlp failing: Jellyfin still listed");
  SetEnvironmentVariableW(L"FAKE_YTDLP_FAIL", nullptr);

  // Values that start and end with a quote, double or single, are read back with it.
  CHECK(http("POST", "/api/youtube/search", R"({"query":"'single'"})").status == 200, "search between single quotes");
  bool quoted = false;
  for (int i = 1; i <= 9 && !quoted; ++i) {
    GetPrivateProfileStringW(L"youtube", (L"search" + std::to_wstring(i)).c_str(), L"", saved, 256, ini.c_str());
    quoted = std::wstring(saved) == L"'single'";
  }
  CHECK(quoted, "single quotes kept in riffracer-reborn.ini");

  CHECK(!fileExists(dir + L"riffracer-reborn-cache\\" + std::wstring(id.begin(), id.end()) + L".mp3"),
        "YouTube songs are not in the trimmed cache");
}

// --- Relay -------------------------------------------------------------------------------
// ParseOctane.dll written next to the harness before the mod is loaded: the address slot
// between its neighbouring strings, as in the game's file (see src/parse_octane.cpp).
static std::string fakeParseOctane() {
  std::string slot = "https://parseapi.back4app.com";
  slot.resize(32, '\0');
  return std::string("MZ fake ParseOctane ", 20) + std::string("system\0\0", 8) + slot + std::string("User\0", 5) +
         "end of the fake file";
}

static std::string readThrough(const std::wstring& path) {
  HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) return "";
  std::string out(4096, '\0');
  DWORD read = 0;
  ReadFile(h, &out[0], static_cast<DWORD>(out.size()), &read, nullptr);
  CloseHandle(h);
  out.resize(read);
  return out;
}

// Same, opened with ntdll's NtOpenFile (as the .NET runtime or the loader may do).
static std::string readThroughNt(const std::wstring& path) {
  struct Unicode {
    USHORT Length, MaximumLength;
    PWSTR Buffer;
  };
  struct Attributes {
    ULONG Length;
    HANDLE RootDirectory;
    Unicode* ObjectName;
    ULONG Attributes;
    PVOID SecurityDescriptor, SecurityQualityOfService;
  };
  struct IoStatus {
    union {
      LONG Status;
      PVOID Pointer;
    };
    ULONG_PTR Information;
  };
  using NtOpenFileFn = LONG(WINAPI*)(PHANDLE, ACCESS_MASK, Attributes*, IoStatus*, ULONG, ULONG);
  auto open = reinterpret_cast<NtOpenFileFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtOpenFile"));
  if (!open) return "";
  std::wstring nt = L"\\??\\" + path;
  Unicode name{static_cast<USHORT>(nt.size() * 2), static_cast<USHORT>(nt.size() * 2), &nt[0]};
  Attributes attributes{sizeof(Attributes), nullptr, &name, 0x40 /* OBJ_CASE_INSENSITIVE */, nullptr, nullptr};
  IoStatus io{};
  HANDLE h = nullptr;
  if (open(&h, GENERIC_READ | SYNCHRONIZE, &attributes, &io, FILE_SHARE_READ,
           0x20 /* FILE_SYNCHRONOUS_IO_NONALERT */ | 0x40 /* FILE_NON_DIRECTORY_FILE */) < 0) {
    return "";
  }
  std::string out(4096, '\0');
  DWORD read = 0;
  ReadFile(h, &out[0], static_cast<DWORD>(out.size()), &read, nullptr);
  CloseHandle(h);
  out.resize(read);
  return out;
}

static std::string slotOf(const std::string& dll) {
  size_t at = dll.find(std::string("system\0\0", 8));
  if (at == std::string::npos) return "";
  return std::string(dll.c_str() + at + 8);
}

static void relayChecks(const std::wstring& dir) {
  const unsigned relayPort = 5146;
  wchar_t cwd[MAX_PATH];
  GetCurrentDirectoryW(MAX_PATH, cwd);
  SetCurrentDirectoryW(dir.c_str());
  const std::string relative = slotOf(readThrough(L"ParseOctane.dll"));
  SetCurrentDirectoryW(cwd);
  CHECK(relative == "http://127.0.0.1:5146", "ParseOctane.dll (relative path) points to the relay (\"%s\")",
        relative.c_str());
  CHECK(slotOf(readThrough(dir + L"PARSEOCTANE.DLL")) == "http://127.0.0.1:5146",
        "ParseOctane.dll (other case) points to the relay");
  CHECK(slotOf(readThrough(L"\\\\?\\" + dir + L"ParseOctane.dll")) == "http://127.0.0.1:5146",
        "ParseOctane.dll (\\\\?\\ path) points to the relay");
  const std::string viaNt = slotOf(readThroughNt(dir + L"ParseOctane.dll"));
  CHECK(viaNt == "http://127.0.0.1:5146", "ParseOctane.dll (NtOpenFile) points to the relay (\"%s\")", viaNt.c_str());
  wchar_t shortName[MAX_PATH];
  const DWORD shortLength = GetShortPathNameW((dir + L"ParseOctane.dll").c_str(), shortName, MAX_PATH);
  if (shortLength > 0 && shortLength < MAX_PATH && wcsstr(shortName, L"~")) {
    CHECK(slotOf(readThrough(shortName)) == "http://127.0.0.1:5146", "ParseOctane.dll (8.3 name) points to the relay");
  } else {
    printf("ok   - ParseOctane.dll (8.3 name): no short names on this volume, skipped\n");
  }
  {
    HANDLE h = CreateFileW((dir + L"ParseOctane.dll").c_str(), FILE_READ_DATA | FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ,
                           nullptr, OPEN_EXISTING, 0, nullptr);
    std::string data(4096, '\0');
    DWORD read = 0;
    if (h != INVALID_HANDLE_VALUE) {
      ReadFile(h, &data[0], static_cast<DWORD>(data.size()), &read, nullptr);
      CloseHandle(h);
    }
    data.resize(read);
    CHECK(slotOf(data) == "https://parseapi.back4app.com",
          "ParseOctane.dll opened to change its attributes is the original (\"%s\")", slotOf(data).c_str());
  }
  CHECK(has(readFile(dir + L"riffracer-reborn.log"), "the relay's copy is used"),
        "the log says when the game gets the relay's copy of ParseOctane.dll");
  CreateDirectoryW((dir + L"sub").c_str(), nullptr);
  FILE* f = _wfopen((dir + L"sub\\ParseOctane.dll").c_str(), L"wb");
  if (f) {
    const std::string fake = fakeParseOctane();
    fwrite(fake.data(), 1, fake.size(), f);
    fclose(f);
  }
  CHECK(slotOf(readThrough(dir + L"sub\\ParseOctane.dll")) == "https://parseapi.back4app.com",
        "another ParseOctane.dll is not redirected");

  HttpReply version = httpTo(relayPort, "GET", "/classes/Version", "", false, "");
  CHECK(version.status == 200 && has(version.body, "\"Ver\":100"), "relay: Version from the server (%d)",
        version.status);
  HttpReply missing = httpTo(relayPort, "PUT", "/classes/Track/nope", "{\"Plays\":1}", false, "");
  CHECK(missing.status == 404 && has(missing.body, "\"code\":101"),
        "relay: Parse errors reach the game unchanged (%d %s)", missing.status, missing.body.c_str());

  // Files (ghosts, track analysis): uploaded, then fetched through the URL the relay gives back.
  HttpReply upload = httpTo(relayPort, "POST", "/files/run.ghost", "GHOST-DATA-123", false, "");
  const std::string prefix = "\"url\":\"http://127.0.0.1:5146/_file?u=";
  const size_t at = upload.body.find(prefix);
  CHECK(upload.status == 201 && at != std::string::npos, "relay: uploaded file URL points to the relay (%s)",
        upload.body.c_str());
  if (at != std::string::npos) {
    const size_t start = at + 7 + std::string("http://127.0.0.1:5146").size();
    const std::string path = upload.body.substr(start, upload.body.find('"', start) - start);
    HttpReply file = httpTo(relayPort, "GET", path, "", false, "");
    CHECK(file.status == 200 && file.body == "GHOST-DATA-123", "relay: file fetched through the relay (%d)",
          file.status);
  }
  // Tracks carry the SHA-256 of the last song the game opened: a player's file, outside the
  // game folder; the game's own sounds (menu music reopened back in the menu) do not count.
  wchar_t temp[MAX_PATH];
  GetTempPathW(MAX_PATH, temp);
  const std::wstring music = std::wstring(temp) + L"rr-player-music\\";
  CreateDirectoryW(music.c_str(), nullptr);
  if (FILE* song = _wfopen((music + L"Untagged.flac").c_str(), L"wb")) {
    fputs("RIFF-FAKE-FLAC-AUDIO", song);
    fclose(song);
  }
  if (FILE* menu = _wfopen((dir + L"titletheme.ogg").c_str(), L"wb")) {
    fputs("OggS-GAME-MENU-MUSIC", menu);
    fclose(menu);
  }
  CloseHandle(CreateFileW((music + L"Untagged.flac").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                          0, nullptr));
  CloseHandle(CreateFileW((dir + L"titletheme.ogg").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0,
                          nullptr));
  const std::string songSha = "654266d4648fd153e59f90d50512eb7a99d5d25d65881d16868363c8cd8e34e0";
  HttpReply track = httpTo(relayPort, "POST", "/classes/Track",
                           R"({"Artist":"","Title":"Untagged","TitleStripped":"untagged","Plays":1})", false, "");
  const size_t idAt = track.body.find("\"objectId\":\"");
  const std::string trackId = idAt == std::string::npos ? "" : track.body.substr(idAt + 12, 10);
  HttpReply stored = httpTo(5199, "GET", "/classes/Track/" + trackId, "", false, "");
  CHECK(track.status == 201 && has(stored.body, "\"AudioSha256\":\"" + songSha + "\""),
        "relay: created track carries the SHA-256 of its audio file (%s)", stored.body.c_str());
  HttpReply lookup = httpTo(relayPort, "GET",
                            "/classes/Track?where=%7B%22Artist%22%3A%22%22%2C%22TitleStripped%22%3A%22untagged%22%7D",
                            "", false, "");
  CHECK(has(lookup.body, trackId) && !trackId.empty(), "relay: untagged track found again with its hash (%s)",
        lookup.body.c_str());
}

// Fourth run of the CI: no server answers, the mod's offline server answers the game.
static void offlineChecks(const std::wstring& dir) {
  const unsigned relayPort = 5146;
  CHECK(slotOf(readThrough(dir + L"ParseOctane.dll")) == "http://127.0.0.1:5146",
        "offline: ParseOctane.dll points to the relay");
  HttpReply version = httpTo(relayPort, "GET", "/classes/Version", "", false, "");
  CHECK(version.status == 200 && has(version.body, "\"Ver\":100"), "offline: Version answered (%d)", version.status);
  HttpReply created = httpTo(relayPort, "POST", "/classes/Track", "{\"Title\":\"Offline song\",\"Plays\":1}", false, "");
  CHECK(created.status == 201 && has(created.body, "\"objectId\""), "offline: track created (%d %s)", created.status,
        created.body.c_str());
  HttpReply found = httpTo(relayPort, "GET", "/classes/Track?where=%7B%22Title%22%3A%22Offline%20song%22%7D", "", false, "");
  CHECK(found.status == 200 && has(found.body, "Offline song"), "offline: track found by a query (%s)", found.body.c_str());
  HttpReply upload = httpTo(relayPort, "POST", "/files/run.ghost", "GHOST-OFFLINE", false, "");
  const std::string prefix = "\"url\":\"http://127.0.0.1:5146/files/data/";
  const size_t at = upload.body.find(prefix);
  CHECK(upload.status == 201 && at != std::string::npos, "offline: ghost stored (%s)", upload.body.c_str());
  if (at != std::string::npos) {
    const size_t start = at + 7 + std::string("http://127.0.0.1:5146").size();
    const std::string path = upload.body.substr(start, upload.body.find('"', start) - start);
    HttpReply file = httpTo(relayPort, "GET", path, "", false, "");
    CHECK(file.status == 200 && file.body == "GHOST-OFFLINE", "offline: ghost read back (%d)", file.status);
  }
  wchar_t local[MAX_PATH] = L"";
  GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
  CHECK(has(readFile(std::wstring(local) + L"\\RiffRacerReborn\\offline\\Track.json"), "Offline song"),
        "offline: tracks saved on this PC");
}

// A 96 kHz FLAC file (STREAMINFO only, then fake frames), for the mono checks.
static std::wstring writeFlac(const std::wstring& dir, const wchar_t* name, unsigned channels) {
  std::string flac = std::string("fLaC\x00\x00\x00\x22", 8);
  std::string info(34, '\0');
  info[10] = static_cast<char>(96000 >> 12);
  info[11] = static_cast<char>((96000 >> 4) & 0xff);
  info[12] = static_cast<char>((96000 & 15) << 4 | (channels - 1) << 1);
  flac += info + "FRAMES";
  const std::wstring path = dir + name;
  if (FILE* f = _wfopen(path.c_str(), L"wb")) {
    fwrite(flac.data(), 1, flac.size(), f);
    fclose(f);
  }
  return path;
}

static std::string firstBytesOf(const std::wstring& path) {
  FILE* f = _wfopen(path.c_str(), L"rb");
  if (!f) return "";
  char buffer[64];
  size_t n = fread(buffer, 1, sizeof buffer, f);
  fclose(f);
  return std::string(buffer, n);
}

int main(int argc, char** argv) {
  WSADATA wsa;
  WSAStartup(MAKEWORD(2, 2), &wsa);
  wchar_t exe[MAX_PATH];
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  std::wstring dir(exe);
  dir.erase(dir.find_last_of(L"\\/") + 1);

  // --loaded: ParseOctane.dll (fake-parseoctane.dll, put in place by the CI) is loaded before
  // the mod, as in the game; the mod replaces its server address in memory.
  if (argc > 1 && std::string(argv[1]) == "--loaded") {
    HMODULE parse = LoadLibraryW((dir + L"ParseOctane.dll").c_str());
    using AddressFn = const char*(__cdecl*)();
    auto address = parse ? reinterpret_cast<AddressFn>(reinterpret_cast<void*>(GetProcAddress(parse, "ServerAddress")))
                         : nullptr;
    CHECK(address && std::string(address()) == "https://parseapi.back4app.com",
          "loaded first: ParseOctane.dll loaded with its own address");
    HMODULE mod = LoadLibraryW((dir + L"xinput1_3.dll").c_str());
    CHECK(mod != nullptr, "loaded first: mod DLL loaded");
    const std::string now = address ? address() : "";
    CHECK(now == "http://127.0.0.1:5146", "loaded first: ParseOctane.dll in memory points to the relay (\"%s\")",
          now.c_str());
    HttpReply version;
    for (int i = 0; i < 50 && version.status != 200; ++i) {
      version = httpTo(5146, "GET", "/classes/Version", "", false, "");
      if (version.status != 200) Sleep(100);
    }
    CHECK(version.status == 200, "loaded first: the relay answers (%d)", version.status);
    // A DNS-rebinding web page reaches the relay under its own domain name: refused.
    const int rebound = httpTo(5146, "GET", "/classes/Version", "", false, "rebind.example:5146").status;
    CHECK(rebound == 403, "relay: request for another host name refused (%d)", rebound);
    CHECK(has(readFile(dir + L"riffracer-reborn.log"), "replaced in memory"), "loaded first: said in the log");
    printf("%d failure(s)\n", g_failures);
    if (g_ci && g_failures) printf("::error title=%d failed check(s)::%s\n", g_failures, g_failed.c_str() + 3);
    return g_failures == 0 ? 0 : 1;
  }

  // Before the mod: it prepares its copy of ParseOctane.dll when it starts.
  if (FILE* po = _wfopen((dir + L"ParseOctane.dll").c_str(), L"wb")) {
    const std::string fake = fakeParseOctane();
    fwrite(fake.data(), 1, fake.size(), po);
    fclose(po);
  }

  HMODULE mod = LoadLibraryW((dir + L"xinput1_3.dll").c_str());
  CHECK(mod != nullptr, "mod DLL loaded");
  if (!mod) return 1;

  // XInput forwarding, by ordinal as the game does.
  typedef DWORD(WINAPI * GetState)(DWORD, void*);
  auto getState = reinterpret_cast<GetState>(reinterpret_cast<void*>(GetProcAddress(mod, MAKEINTRESOURCEA(2))));
  BYTE state[16] = {};
  DWORD xr = getState ? getState(0, state) : 0xFFFFFFFF;
  CHECK(xr == ERROR_SUCCESS || xr == ERROR_DEVICE_NOT_CONNECTED, "XInputGetState forwarded (result %lu)", xr);

  if (argc > 1 && std::string(argv[1]) == "--offline") {
    offlineChecks(dir);
    printf("%d failure(s)\n", g_failures);
    if (g_ci && g_failures) printf("::error title=%d failed check(s)::%s\n", g_failures, g_failed.c_str() + 3);
    return g_failures == 0 ? 0 : 1;
  }
  relayChecks(dir);
  {
    // Opened for writing, the file is never redirected: this is the file on disk.
    HANDLE h = CreateFileW((dir + L"ParseOctane.dll").c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    std::string disk(4096, '\0');
    DWORD read = 0;
    if (h != INVALID_HANDLE_VALUE) {
      ReadFile(h, &disk[0], static_cast<DWORD>(disk.size()), &read, nullptr);
      CloseHandle(h);
    }
    disk.resize(read);
    CHECK(disk == fakeParseOctane(), "ParseOctane.dll on disk unchanged");
  }

  // Drive list.
  CHECK(GetLogicalDrives() & (1u << ('R' - 'A')), "drive R: listed by GetLogicalDrives");

  // Third run of the CI: tools served with a wrong checksum are rejected.
  if (argc > 1 && std::string(argv[1]) == "--tools-bad") {
    const std::wstring tools = dir + L"riffracer-reborn-tools\\";
    // The listing does not wait: a placeholder, then the failure folder once the installation failed.
    const std::wstring failure = mod::youtube::failedFolderName(frenchUi());
    auto failed = entriesWhen(L"R:\\YouTube\\Search\\Canalla\\*", [&](const std::vector<std::wstring>& found) {
      return found.size() == 1 && found[0] == failure;
    });
    CHECK(failed.size() == 1 && failed[0] == failure, "bad checksum: the search shows the failure folder (got %u entries)",
          static_cast<unsigned>(failed.size()));
    CHECK(!fileExists(tools + L"yt-dlp.exe") && !fileExists(tools + L"yt-dlp.exe.part"),
          "bad checksum: no yt-dlp.exe left");
    printf("%d failure(s)\n", g_failures);
    if (g_ci && g_failures) printf("::error title=%d failed check(s)::%s\n", g_failures, g_failed.c_str() + 3);
    return g_failures == 0 ? 0 : 1;
  }

  // Second run of the CI, with [youtube] enabled=0: no YouTube folder.
  if (argc > 1 && std::string(argv[1]) == "--youtube-off") {
    auto root = listDir(L"R:\\*");
    CHECK(!root.empty() && !contains(root, L"YouTube"), "YouTube disabled: no YouTube folder");
    // Nor from the settings page: a saved listing or a search asks nothing from YouTube.
    g_webPort = GetPrivateProfileIntW(L"web", L"port", 5145, (dir + L"riffracer-reborn.ini").c_str());
    HttpReply state;
    for (int i = 0; i < 50 && state.status != 200; ++i) {
      state = http("GET", "/api/state");
      if (state.status != 200) Sleep(100);
    }
    CHECK(state.status == 200, "YouTube disabled: settings page served (status %d)", state.status);
    CHECK(http("GET", "/api/youtube/results?key=s%2Fq%2FCanalla").status == 409, "YouTube disabled: no results asked");
    CHECK(http("POST", "/api/youtube/search", R"({"query":"Canalla"})").status == 409,
          "YouTube disabled: no search sent");
    // [audio] mono_to_stereo is off by default: a mono song is opened as is.
    CHECK(firstBytesOf(writeFlac(dir, L"Mono.flac", 1)).rfind("fLaC", 0) == 0, "mono to stereo off: mono FLAC opened as is");
    printf("%d failure(s)\n", g_failures);
    if (g_ci && g_failures) printf("::error title=%d failed check(s)::%s\n", g_failures, g_failed.c_str() + 3);
    return g_failures == 0 ? 0 : 1;
  }

  // Before any Jellyfin setting: YouTube, the folder shared by the server, then Settings.
  auto initial = listDir(L"R:\\*");
  CHECK(initial.size() == 3 && contains(initial, L"YouTube") && contains(initial, L"Jellyfin") &&
            contains(initial, L"Settings"),
        "R:\\ contains YouTube, the server's Jellyfin and Settings (got %u entries)",
        static_cast<unsigned>(initial.size()));

  // Settings page. R:\Settings is an empty folder that opens it (browser=0 here: logged only).
  const std::wstring ini = dir + L"riffracer-reborn.ini";
  g_webPort = GetPrivateProfileIntW(L"web", L"port", 5145, ini.c_str());
  HttpReply pageState;
  for (int i = 0; i < 50 && pageState.status != 200; ++i) {
    pageState = http("GET", "/api/state");
    if (pageState.status != 200) Sleep(100);
  }
  // A link or a navigation from another site cannot carry the header: the passwords are not read.
  CHECK(http("GET", "/api/state", "", false).status == 403, "settings not read without the X-Riff-Reborn header");
  CHECK(pageState.status == 200 && has(pageState.body, "\"searches\":[\"Canalla\"]") &&
            has(pageState.body, "\"youtube\":{\"enabled\":true"),
        "settings page: saved search and YouTube on (status %d)", pageState.status);

  // Game servers: [network] server1 is closed, server2 is the fake server.
  HttpReply net = http("GET", "/api/network");
  CHECK(has(net.body, "\"mode\":\"server\",\"active\":\"http://127.0.0.1:5199\"") &&
            has(net.body, "{\"server\":\"http://127.0.0.1:1\",\"result\":\"unreachable\"}"),
        "servers: the first one that answers is used (%s)", net.body.c_str());
  net = http("POST", "/api/network", "{\"servers\":[\"http://127.0.0.1:5199/\"],\"offline\":true,\"offlineOnly\":false}");
  wchar_t second[256];
  GetPrivateProfileStringW(L"network", L"server2", L"none", second, 256, ini.c_str());
  wchar_t first[256];
  GetPrivateProfileStringW(L"network", L"server1", L"", first, 256, ini.c_str());
  CHECK(net.status == 200 && std::wstring(first) == L"http://127.0.0.1:5199" && std::wstring(second) == L"none",
        "servers: list saved from the settings page (%d)", net.status);
  net = http("POST", "/api/network", "{\"servers\":[\"ftp://x\"]}");
  CHECK(net.status == 400, "servers: invalid address refused (%d)", net.status);
  DWORD before = GetTickCount();
  auto settingsDir = listDir(L"R:\\Settings\\*");
  CHECK(settingsDir.size() == 2 && GetTickCount() - before < 2000, "R:\\Settings is an empty folder, listed at once");
  CHECK(has(readFile(ini.substr(0, ini.size() - 3) + L"log"),
            "settings page: http://127.0.0.1:" + std::to_string(g_webPort) + "/ (browser=0"),
        "R:\\Settings opens the settings page (logged, browser=0)");
  HttpReply page = http("GET", "/", "", false);
  CHECK(page.status == 200 && has(page.body, "<title>Riff Racer Reborn"), "settings page served");
  CHECK(http("GET", "/api/state", "", false, "evil.example").status == 403, "other host names refused");
  const std::string sources =
      R"({"jellyfin":{"url":"http://127.0.0.1:5200/","user":"Player","password":"s3cret \"quoted\""},)"
      R"("server":{"url":"http://127.0.0.1:5199","token":"test-token"}})";
  CHECK(http("POST", "/api/test", sources, false).status == 403, "changes without the X-Riff-Reborn header refused");
  HttpReply test = http("POST", "/api/test", sources);
  CHECK(test.status == 200 && has(test.body, "{\"name\":\"Jellyfin\",\"ok\":true"), "Test reaches Jellyfin (%s)",
        test.body.c_str());
  CHECK(http("POST", "/api/sources", sources).status == 200, "sources saved from the settings page");

  wchar_t saved[256] = {};
  GetPrivateProfileStringW(L"jellyfin", L"user", L"", saved, 256, ini.c_str());
  CHECK(std::wstring(saved) == L"Player", "settings written to riffracer-reborn.ini");
  GetPrivateProfileStringW(L"jellyfin", L"url", L"", saved, 256, ini.c_str());
  CHECK(std::wstring(saved) == L"http://127.0.0.1:5200", "trailing slash of the address removed");
  GetPrivateProfileStringW(L"youtube", L"search1", L"", saved, 256, ini.c_str());
  CHECK(std::wstring(saved) == L"Canalla", "the settings page keeps the saved searches");
  CHECK(http("POST", "/api/youtube",
             R"({"enabled":true,"searches":["Canalla"],"playlists":["https://www.youtube.com/playlist?list=PLtest",)"
             R"("https://example.com/not-a-playlist"]})")
                .status == 400,
        "an address without list= is refused");
  CHECK(http("POST", "/api/youtube",
             R"({"enabled":true,"searches":["Canalla"],"playlists":["https://example.com/playlist?list=abc"]})")
                .status == 400,
        "a playlist address of another site is refused");
  CHECK(http("GET", "/api/youtube/results?key=s%2Fq%2FCanalla", "", false).status == 403,
        "YouTube results without the X-Riff-Reborn header refused (they can start yt-dlp)");
  CHECK(http("POST", "/api/youtube",
             R"({"enabled":true,"searches":["Canalla"],"playlists":["https://www.youtube.com/playlist?list=PLtest",)"
             R"("https://www.youtube.com/playlist?list=PLsecond"]})")
                .status == 200,
        "YouTube settings saved from the settings page");
  GetPrivateProfileStringW(L"youtube", L"playlist2", L"", saved, 256, ini.c_str());
  CHECK(std::wstring(saved) == L"https://www.youtube.com/playlist?list=PLsecond", "playlist added from the page");
  GetPrivateProfileStringW(L"youtube", L"playlist3", L"", saved, 256, ini.c_str());
  CHECK(std::wstring(saved).empty(), "no other playlist");

  // The tools are installed in the background when the game starts (fake tools server).
  const std::wstring toolsDir = dir + L"riffracer-reborn-tools\\";
  auto toolsReady = [&] {
    return fileExists(toolsDir + L"yt-dlp.exe") && fileExists(toolsDir + L"ffmpeg.exe") &&
           !fileExists(toolsDir + L"ffmpeg.zip.part") &&
           GetFileAttributesW((toolsDir + L"tmp").c_str()) == INVALID_FILE_ATTRIBUTES;
  };
  for (int i = 0; i < 150 && !toolsReady(); ++i) Sleep(200);
  CHECK(toolsReady(), "YouTube tools installed in the background (checked, extracted, nothing left over)");
  CHECK(http("POST", "/api/tools/update").status == 200, "tools update started from the page");
  for (int i = 0; i < 100; ++i) {
    pageState = http("GET", "/api/state");
    if (has(pageState.body, "\"busy\":false")) break;
    Sleep(100);
  }
  CHECK(has(pageState.body, "\"installed\":true,\"version\":\"2026.12.01\",\"busy\":false,\"message\":\"\""),
        "tools version shown after the update (%s)", pageState.body.c_str());

  // Browsing, with the new settings applied.
  // Root: the player's Jellyfin, YouTube, then the music shared by the server (renamed, same name), then Settings.
  auto root = listDir(L"R:\\*");
  CHECK(root.size() == 4 && contains(root, L"Jellyfin") && contains(root, L"YouTube") &&
            contains(root, L"Jellyfin (server)") && root.back() == L"Settings",
        "R:\\ contains Jellyfin, YouTube, \"Jellyfin (server)\" and Settings (got %u entries)",
        static_cast<unsigned>(root.size()));

  auto jf = listDir(L"R:\\Jellyfin\\*.*");
  CHECK(contains(jf, L".") && contains(jf, L"..") && contains(jf, L"Artists") && contains(jf, L"Albums") &&
            contains(jf, L"Playlists") && contains(jf, L"Recently added"),
        "R:\\Jellyfin lists . .. Artists Albums Playlists \"Recently added\"");

  auto album = listDir(L"r:/jellyfin/albums/Artist A - Album One/*.mp3");
  CHECK(album.size() == 2 && contains(album, L"01 - Intro.mp3") && contains(album, L"02 - Song.mp3"),
        "mask *.mp3 in an album (got %u entries)", static_cast<unsigned>(album.size()));

  WIN32_FIND_DATAW data;
  HANDLE h = FindFirstFileW(L"R:\\Jellyfin\\Albums\\Artist A - Album One\\03 - Finale.flac", &data);
  CHECK(h != INVALID_HANDLE_VALUE && data.nFileSizeLow == 9 && !(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY),
        "FindFirstFileW on a single file returns its size");
  if (h != INVALID_HANDLE_VALUE) FindClose(h);

  CHECK(FindFirstFileW(L"R:\\Jellyfin\\Nope\\*", &data) == INVALID_HANDLE_VALUE &&
            GetLastError() == ERROR_PATH_NOT_FOUND,
        "unknown folder: ERROR_PATH_NOT_FOUND");

  // Attributes.
  CHECK(GetFileAttributesW(L"R:\\Jellyfin\\Albums") == FILE_ATTRIBUTE_DIRECTORY, "folder attributes");
  DWORD fileAttr = GetFileAttributesW(L"R:\\Jellyfin\\Albums\\Artist A - Album One\\01 - Intro.mp3");
  CHECK(fileAttr != INVALID_FILE_ATTRIBUTES && !(fileAttr & FILE_ATTRIBUTE_DIRECTORY), "file attributes");
  CHECK(GetFileAttributesW(L"R:\\Jellyfin\\Missing.mp3") == INVALID_FILE_ATTRIBUTES, "missing file attributes");
  CHECK(GetFileAttributesA("R:\\Jellyfin\\Albums") == FILE_ATTRIBUTE_DIRECTORY, "ANSI attributes");

  wchar_t longPath[MAX_PATH];
  CHECK(GetLongPathNameW(L"R:\\Jellyfin\\Albums", longPath, MAX_PATH) > 0, "GetLongPathNameW on a virtual folder");

  // Opening files: C runtime (_wfopen -> CreateFileW) and ANSI CreateFileA.
  const wchar_t* song = L"R:\\Jellyfin\\Albums\\Artist A - Album One\\01 - Intro.mp3";
  FILE* f = _wfopen(song, L"rb");
  CHECK(f != nullptr, "_wfopen on a virtual song");
  if (f) {
    std::string content = readAll(f);
    fclose(f);
    CHECK(content == "ID3-INTRO-MP3", "content downloaded from Jellyfin (\"%s\")", content.c_str());
  }

  HANDLE a = CreateFileA("R:\\Jellyfin\\Albums\\Artist A - Album One\\03 - Finale.flac", GENERIC_READ,
                         FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  CHECK(a != INVALID_HANDLE_VALUE, "CreateFileA on a virtual song");
  if (a != INVALID_HANDLE_VALUE) {
    char buffer[32] = {};
    DWORD read = 0;
    ReadFile(a, buffer, sizeof(buffer) - 1, &read, nullptr);
    CHECK(GetFileSize(a, nullptr) == 9 && std::string(buffer, read) == "FLAC-DATA", "FLAC content and size");
    CloseHandle(a);
  }

  // Names from Jellyfin with \u escapes, made valid on Windows; Opus transcoded to MP3.
  auto cafe = listDir(L"R:\\Jellyfin\\Albums\\Artist A - Caf\u00e9_ Live_\\*");
  CHECK(contains(cafe, L"01 - \u00c9t\u00e9 _ Hiver.mp3"), "accented names, sanitised (got %u entries)",
        static_cast<unsigned>(cafe.size()));
  f = _wfopen(L"R:\\Jellyfin\\Albums\\Artist A - Caf\u00e9_ Live_\\01 - \u00c9t\u00e9 _ Hiver.mp3", L"rb");
  CHECK(f != nullptr, "_wfopen on a transcoded song");
  if (f) {
    std::string content = readAll(f);
    fclose(f);
    CHECK(content == "MP3-TRANSCODED", "transcoded content (\"%s\")", content.c_str());
  }

  // Music shared by the server.
  f = _wfopen(L"R:\\Jellyfin (server)\\Albums\\Artist A - Album One\\02 - Song.mp3", L"rb");
  CHECK(f != nullptr, "_wfopen on a song shared by the server");
  if (f) {
    std::string content = readAll(f);
    fclose(f);
    CHECK(content == "SONG", "content through the server (\"%s\")", content.c_str());
  }

  HANDLE w = CreateFileW(song, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
  CHECK(w == INVALID_HANDLE_VALUE && GetLastError() == ERROR_ACCESS_DENIED, "write access is denied");

  // Second open: served from the cache (the server counts downloads).
  f = _wfopen(song, L"rb");
  if (f) fclose(f);

  youtubeDrive(dir);

  // [audio] mono_to_stereo=1, ffmpeg installed with the YouTube tools: a mono song is opened
  // as its stereo copy (the fake ffmpeg writes "STEREO:" + the input); a stereo one as is.
  {
    const std::wstring flac = writeFlac(dir, L"Mono song with a long name.flac", 1);
    const std::string opened = firstBytesOf(flac);
    CHECK(opened.rfind("STEREO:fLaC", 0) == 0, "mono to stereo: mono FLAC opened as its stereo copy (\"%s\")",
          opened.substr(0, 11).c_str());
    CHECK(readFile(dir + L"riffracer-reborn-tools\\fake-ytdlp.log").find("[-ac] [2]") != std::string::npos,
          "mono to stereo: ffmpeg asked for 2 channels");
    CHECK(firstBytesOf(flac).rfind("STEREO:fLaC", 0) == 0, "mono to stereo: copy opened again from the cache");
    // The same song opened by other names (\\?\ prefix, slashes) reuses that one copy.
    {
      std::wstring slashes = flac;
      for (wchar_t& c : slashes) {
        if (c == L'\\') c = L'/';
      }
      CHECK(firstBytesOf(L"\\\\?\\" + flac).rfind("STEREO:fLaC", 0) == 0,
            "mono to stereo: opened with the \\\\?\\ prefix, stereo copy");
      CHECK(firstBytesOf(slashes).rfind("STEREO:fLaC", 0) == 0, "mono to stereo: opened with slashes, stereo copy");
      int copies = 0;
      WIN32_FIND_DATAW data;
      HANDLE find = FindFirstFileW((dir + L"riffracer-reborn-cache\\stereo-*").c_str(), &data);
      if (find != INVALID_HANDLE_VALUE) {
        do {
          ++copies;
        } while (FindNextFileW(find, &data));
        FindClose(find);
      }
      CHECK(copies == 1, "mono to stereo: one copy whatever the name the song is opened by (%d)", copies);
    }
    CHECK(firstBytesOf(writeFlac(dir, L"HiRes.flac", 2)).rfind("fLaC", 0) == 0,
          "mono to stereo: 96 kHz stereo FLAC opened as is");
    // The game opens the songs of a local folder by their 8.3 names (SONG~1.FLA), in ANSI.
    wchar_t shortName[MAX_PATH];
    const DWORD n = GetShortPathNameW(flac.c_str(), shortName, MAX_PATH);
    if (n > 0 && n < MAX_PATH && wcschr(shortName, L'~')) {
      std::string ansi(MAX_PATH * 2, '\0');
      ansi.resize(WideCharToMultiByte(CP_ACP, 0, shortName, -1, &ansi[0], MAX_PATH * 2, nullptr, nullptr));
      std::string viaShort;
      HANDLE h = CreateFileA(ansi.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
      if (h != INVALID_HANDLE_VALUE) {
        char buffer[16];
        DWORD got = 0;
        ReadFile(h, buffer, sizeof buffer, &got, nullptr);
        viaShort.assign(buffer, got);
        CloseHandle(h);
      }
      CHECK(viaShort.rfind("STEREO:fLaC", 0) == 0, "mono to stereo: opened by its 8.3 name %ls, stereo copy (\"%s\")",
            shortName, viaShort.substr(0, 11).c_str());
    } else {
      printf("note: no 8.3 names on this volume, short-name opening not checked\n");
    }
    HttpReply audio = http("GET", "/api/state");
    CHECK(has(audio.body, "\"audio\":{\"monoToStereo\":true,\"ffmpeg\":true}"),
          "mono to stereo: shown on the settings page");
  }

  // Regular files keep working.
  std::wstring tmp = dir + L"regular-file.txt";
  FILE* r = _wfopen(tmp.c_str(), L"wb");
  CHECK(r != nullptr, "regular file still writable");
  if (r) {
    fputs("hello", r);
    fclose(r);
  }
  r = _wfopen(tmp.c_str(), L"rb");
  CHECK(r && readAll(r) == "hello", "regular file still readable");
  if (r) fclose(r);
  DeleteFileW(tmp.c_str());

  printf("%d failure(s)\n", g_failures);
  if (g_ci && g_failures) printf("::error title=%d failed check(s)::%s\n", g_failures, g_failed.c_str() + 3);
  return g_failures == 0 ? 0 : 1;
}

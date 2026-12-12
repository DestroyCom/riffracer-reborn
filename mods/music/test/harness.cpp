// Test program for the music mod, run under Wine (see run-wine-test.sh).
// Loads xinput1_3.dll the way the game does, then calls the same Windows and
// C runtime functions as the game's file browser and audio decoders.
// Expects the fake servers of fake-server.mts and the ini written by the CI.

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../src/search_dialog.h"
#include "../src/settings_dialog.h"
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

static std::wstring windowText(HWND w) {
  wchar_t buffer[512] = {};
  GetWindowTextW(w, buffer, 512);
  return buffer;
}

static std::string narrow(const std::wstring& s) {
  std::string out;
  for (wchar_t c : s) out += c < 128 ? static_cast<char>(c) : '?';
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

// Types a query in the YouTube search window and clicks Search.
struct SearchRun {
  const wchar_t* query;
  bool found = false;
};

static DWORD WINAPI fillSearch(void* param) {
  auto* run = static_cast<SearchRun*>(param);
  HWND w = nullptr;
  for (int i = 0; i < 200 && !w; ++i) {
    w = FindWindowW(nullptr, mod::search::kWindowTitle);
    if (w && !IsWindowVisible(w)) w = nullptr;
    if (!w) Sleep(50);
  }
  if (!w) return 0;
  run->found = true;
  SetDlgItemTextW(w, mod::search::kQuery, run->query);
  PostMessageW(w, WM_COMMAND, MAKEWPARAM(mod::search::kSearch, BN_CLICKED), 0);
  return 0;
}

// Closes a window with this title if it shows up within two seconds (it should not).
struct CloseRun {
  const wchar_t* title;
  int cancelId;
  bool shown = false;
};

static DWORD WINAPI closeWindowIfShown(void* param) {
  auto* run = static_cast<CloseRun*>(param);
  for (int i = 0; i < 40; ++i) {
    HWND w = FindWindowW(nullptr, run->title);
    if (w) {
      run->shown = true;
      PostMessageW(w, WM_COMMAND, MAKEWPARAM(run->cancelId, BN_CLICKED), 0);
      return 0;
    }
    Sleep(50);
  }
  return 0;
}

// The YouTube folder. The tools (fake-ytdlp.cpp as yt-dlp.exe, an archive holding it as
// ffmpeg.exe) were installed from the fake tools server by the settings window.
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

  // New search: the window opens, the results are listed and the query saved.
  SearchRun search{L"say \"hi\" & bye"};
  HANDLE typer = CreateThread(nullptr, 0, fillSearch, &search, 0, nullptr);
  auto found = entries(L"R:\\YouTube\\Search\\New search\\*");
  WaitForSingleObject(typer, 30000);
  CloseHandle(typer);
  CHECK(search.found, "search window shown when listing New search");
  CHECK(found.size() == 1 && found[0] == L"Fake Channel - say _hi_ & bye.mp3", "new search results listed");
  CHECK(FindWindowW(nullptr, mod::search::kWindowTitle) == nullptr, "search window closed after the search");
  wchar_t saved[256] = {};
  GetPrivateProfileStringW(L"youtube", L"search2", L"", saved, 256, ini.c_str());
  CHECK(std::wstring(saved) == L"say \"hi\" & bye", "query saved as search2");
  CloseRun again{mod::search::kWindowTitle, mod::search::kCancel};
  HANDLE closer = CreateThread(nullptr, 0, closeWindowIfShown, &again, 0, nullptr);
  auto twice = entries(L"R:\\YouTube\\Search\\New search\\*");
  WaitForSingleObject(closer, 10000);
  CloseHandle(closer);
  CHECK(!again.shown && twice.size() == 1, "search window not reopened at once, same results");
  auto withNew = entries(L"R:\\YouTube\\Search\\*");
  CHECK(withNew.size() == 3 && contains(withNew, L"say _hi_ & bye"), "the new search is in Search");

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
  SetEnvironmentVariableW(L"FAKE_YTDLP_FAIL", L"1");
  auto offline = entries(L"R:\\YouTube\\Search\\say _hi_ & bye\\*");
  CHECK(offline.size() == 1, "yt-dlp failing: stored results listed (got %u entries)",
        static_cast<unsigned>(offline.size()));
  CHECK(contains(entries(L"R:\\Jellyfin\\*"), L"Albums"), "yt-dlp failing: Jellyfin still listed");
  SetEnvironmentVariableW(L"FAKE_YTDLP_FAIL", nullptr);

  CHECK(!fileExists(dir + L"riffracer-reborn-cache\\" + std::wstring(id.begin(), id.end()) + L".mp3"),
        "YouTube songs are not in the trimmed cache");
}

// Plays the player in the settings window: fills the Jellyfin fields, tests, then saves.
struct SettingsRun {
  bool found = false;
  std::wstring status;  // status line after the test
  bool youtubeChecked = false;
  bool badPlaylistKept = false;  // the invalid URL stays in its field
  int listLines = 0;             // searches and playlists listed before the removal
};

static DWORD WINAPI fillSettings(void* param) {
  using namespace mod::settings;
  auto* run = static_cast<SettingsRun*>(param);
  HWND w = nullptr;
  // Found once shown: FindWindow also sees the window while its controls are being created.
  for (int i = 0; i < 200 && !w; ++i) {
    w = FindWindowW(nullptr, kWindowTitle);
    if (w && !IsWindowVisible(w)) w = nullptr;
    if (!w) Sleep(50);
  }
  if (!w) return 0;
  run->found = true;
  SetDlgItemTextW(w, kJellyfinUrl, L"http://127.0.0.1:5200");
  SetDlgItemTextW(w, kJellyfinUser, L"Player");
  SetDlgItemTextW(w, kJellyfinPassword, L"s3cret \"quoted\"");
  // YouTube section: checked (from the ini); a playlist added, an invalid one refused,
  // a temporary one added then removed.
  run->youtubeChecked = SendDlgItemMessageW(w, kYoutubeEnabled, BM_GETCHECK, 0, 0) == BST_CHECKED;
  auto addPlaylist = [&](const wchar_t* url) {
    SetDlgItemTextW(w, kYoutubePlaylistUrl, url);
    SendMessageW(w, WM_COMMAND, MAKEWPARAM(kYoutubeAddPlaylist, BN_CLICKED), 0);
  };
  addPlaylist(L"https://www.youtube.com/playlist?list=PLsecond");
  addPlaylist(L"https://example.com/not-a-playlist");
  run->badPlaylistKept = !windowText(GetDlgItem(w, kYoutubePlaylistUrl)).empty();
  addPlaylist(L"https://www.youtube.com/playlist?list=PLtemp");
  LRESULT lines = SendDlgItemMessageW(w, kYoutubeList, LB_GETCOUNT, 0, 0);
  run->listLines = static_cast<int>(lines);
  SendDlgItemMessageW(w, kYoutubeList, LB_SETCURSEL, static_cast<WPARAM>(lines - 1), 0);
  SendMessageW(w, WM_COMMAND, MAKEWPARAM(kYoutubeRemove, BN_CLICKED), 0);
  PostMessageW(w, WM_COMMAND, MAKEWPARAM(kTest, BN_CLICKED), 0);
  // The test runs on a thread of the mod; its result replaces "Testing...".
  for (int i = 0; i < 300; ++i) {
    Sleep(50);
    std::wstring status = windowText(GetDlgItem(w, kStatus));
    if (!status.empty() && IsWindowEnabled(GetDlgItem(w, kSave))) {
      run->status = status;
      break;
    }
  }
  PostMessageW(w, WM_COMMAND, MAKEWPARAM(kSave, BN_CLICKED), 0);
  return 0;
}

// Closes the settings window if it shows up within two seconds (it should not).
static DWORD WINAPI closeIfShown(void* param) {
  for (int i = 0; i < 40; ++i) {
    HWND w = FindWindowW(nullptr, mod::settings::kWindowTitle);
    if (w) {
      *static_cast<bool*>(param) = true;
      PostMessageW(w, WM_COMMAND, MAKEWPARAM(mod::settings::kCancel, BN_CLICKED), 0);
      return 0;
    }
    Sleep(50);
  }
  return 0;
}

// Lists R:\Settings on another thread, as the game does: its file browser runs on a worker
// thread while the window thread waits for it, without handling messages.
static DWORD WINAPI listSettings(void*) {
  listDir(L"R:\\Settings\\*");
  return 0;
}

// Cancels the settings window once it is shown (at most 10 seconds).
static DWORD WINAPI cancelSettingsWhenShown(void* param) {
  for (int i = 0; i < 200; ++i) {
    HWND w = FindWindowW(nullptr, mod::settings::kWindowTitle);
    if (w && IsWindowVisible(w)) {
      *static_cast<bool*>(param) = true;
      PostMessageW(w, WM_COMMAND, MAKEWPARAM(mod::settings::kCancel, BN_CLICKED), 0);
      return 0;
    }
    Sleep(50);
  }
  return 0;
}

int main(int argc, char** argv) {
  wchar_t exe[MAX_PATH];
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  std::wstring dir(exe);
  dir.erase(dir.find_last_of(L"\\/") + 1);

  HMODULE mod = LoadLibraryW((dir + L"xinput1_3.dll").c_str());
  CHECK(mod != nullptr, "mod DLL loaded");
  if (!mod) return 1;

  // XInput forwarding, by ordinal as the game does.
  typedef DWORD(WINAPI * GetState)(DWORD, void*);
  auto getState = reinterpret_cast<GetState>(reinterpret_cast<void*>(GetProcAddress(mod, MAKEINTRESOURCEA(2))));
  BYTE state[16] = {};
  DWORD xr = getState ? getState(0, state) : 0xFFFFFFFF;
  CHECK(xr == ERROR_SUCCESS || xr == ERROR_DEVICE_NOT_CONNECTED, "XInputGetState forwarded (result %lu)", xr);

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

  // Opening R:\Settings shows the settings window; the call returns once it is closed.
  SettingsRun run;
  HANDLE filler = CreateThread(nullptr, 0, fillSettings, &run, 0, nullptr);
  auto settingsDir = listDir(L"R:\\Settings\\*");
  WaitForSingleObject(filler, 30000);
  CloseHandle(filler);
  CHECK(run.found, "settings window shown when listing R:\\Settings");
  CHECK(run.status.rfind(L"Jellyfin: OK", 0) == 0, "Test button reaches Jellyfin (\"%s\")", narrow(run.status).c_str());
  CHECK(settingsDir.size() == 2, "R:\\Settings is an empty folder (%u entries)", static_cast<unsigned>(settingsDir.size()));
  CHECK(FindWindowW(nullptr, mod::settings::kWindowTitle) == nullptr, "settings window closed after saving");

  wchar_t saved[256] = {};
  GetPrivateProfileStringW(L"jellyfin", L"user", L"", saved, 256, (dir + L"riffracer-reborn.ini").c_str());
  CHECK(std::wstring(saved) == L"Player", "settings written to riffracer-reborn.ini");
  GetPrivateProfileStringW(L"youtube", L"search1", L"", saved, 256, (dir + L"riffracer-reborn.ini").c_str());
  CHECK(std::wstring(saved) == L"Canalla", "settings window keeps the saved searches");
  CHECK(run.youtubeChecked, "YouTube box checked from the ini");
  CHECK(run.badPlaylistKept, "an address without list= is refused");
  CHECK(run.listLines == 4, "searches and playlists listed (%d lines)", run.listLines);
  GetPrivateProfileStringW(L"youtube", L"playlist2", L"", saved, 256, (dir + L"riffracer-reborn.ini").c_str());
  CHECK(std::wstring(saved) == L"https://www.youtube.com/playlist?list=PLsecond", "playlist added from the window");
  GetPrivateProfileStringW(L"youtube", L"playlist3", L"", saved, 256, (dir + L"riffracer-reborn.ini").c_str());
  CHECK(std::wstring(saved).empty(), "playlist removed from the window");
  const std::wstring toolsDir = dir + L"riffracer-reborn-tools\\";
  CHECK(fileExists(toolsDir + L"yt-dlp.exe") && fileExists(toolsDir + L"ffmpeg.exe") &&
            !fileExists(toolsDir + L"ffmpeg.zip.part") &&
            GetFileAttributesW((toolsDir + L"tmp").c_str()) == INVALID_FILE_ATTRIBUTES,
        "Save installs the YouTube tools (checked, extracted, nothing left over)");
  // Listing it again right away (the game does) does not reopen the window.
  bool reopened = false;
  HANDLE closer = CreateThread(nullptr, 0, closeIfShown, &reopened, 0, nullptr);
  listDir(L"R:\\Settings\\*");
  WaitForSingleObject(closer, 10000);
  CloseHandle(closer);
  CHECK(!reopened, "settings window not reopened at once");

  // As in the game: a game window on this thread, which waits (no messages handled) while
  // another thread lists R:\Settings. The window must show and close without waiting for it.
  Sleep(5500);  // the window is not reopened within 5 seconds
  HWND game = CreateWindowExW(0, L"STATIC", L"Fake game", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 640, 480, nullptr,
                              nullptr, nullptr, nullptr);
  bool shownFromWorker = false;
  HANDLE canceller = CreateThread(nullptr, 0, cancelSettingsWhenShown, &shownFromWorker, 0, nullptr);
  HANDLE lister = CreateThread(nullptr, 0, listSettings, nullptr, 0, nullptr);
  const DWORD waited = WaitForSingleObject(lister, 20000);
  WaitForSingleObject(canceller, 15000);
  CloseHandle(canceller);
  CHECK(shownFromWorker && waited == WAIT_OBJECT_0,
        "settings window shown and closed from another thread while the game window waits");
  if (waited != WAIT_OBJECT_0) {
    printf("%d failure(s)\n", g_failures);  // the lister is stuck: the rest cannot run
    return 1;
  }
  CloseHandle(lister);
  DestroyWindow(game);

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

// Test program for the music mod, run under Wine (see run-wine-test.sh).
// Loads xinput1_3.dll the way the game does, then calls the same Windows and
// C runtime functions as the game's file browser and audio decoders.
// Expects the fake servers of fake-server.mts and the ini written by the CI.

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../src/settings_dialog.h"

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

// Plays the player in the settings window: fills the Jellyfin fields, tests, then saves.
struct SettingsRun {
  bool found = false;
  std::wstring status;  // status line after the test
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

int main() {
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

  // Before any Jellyfin setting: the folder shared by the server, then Settings.
  auto initial = listDir(L"R:\\*");
  CHECK(initial.size() == 2 && contains(initial, L"Jellyfin") && contains(initial, L"Settings"),
        "R:\\ contains the server's Jellyfin and Settings (got %u entries)", static_cast<unsigned>(initial.size()));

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
  // Listing it again right away (the game does) does not reopen the window.
  bool reopened = false;
  HANDLE closer = CreateThread(nullptr, 0, closeIfShown, &reopened, 0, nullptr);
  listDir(L"R:\\Settings\\*");
  WaitForSingleObject(closer, 10000);
  CloseHandle(closer);
  CHECK(!reopened, "settings window not reopened at once");

  // Browsing, with the new settings applied.
  // Root: the player's Jellyfin, then the music shared by the server (renamed, same name), then Settings.
  auto root = listDir(L"R:\\*");
  CHECK(root.size() == 3 && contains(root, L"Jellyfin") && contains(root, L"Jellyfin (server)") &&
            root.back() == L"Settings",
        "R:\\ contains Jellyfin, \"Jellyfin (server)\" and Settings (got %u entries)", static_cast<unsigned>(root.size()));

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

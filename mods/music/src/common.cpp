#include "common.h"

#include <bcrypt.h>

#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <cwctype>

namespace mod {

namespace {
Config g_config;
SourceSettings g_settings;
volatile LONG g_monoToStereo = 0;  // [audio] mono_to_stereo
CRITICAL_SECTION g_settingsLock;
CRITICAL_SECTION g_logLock;
bool g_logReady = false;
thread_local bool t_reentry = false;

std::wstring readIni(const std::wstring& file, const wchar_t* section, const wchar_t* key,
                     const wchar_t* fallback) {
  // The buffer grows until the value fits: a long saved search must not be cut.
  std::vector<wchar_t> buffer(1024);
  for (;;) {
    DWORD got = GetPrivateProfileStringW(section, key, fallback, buffer.data(), static_cast<DWORD>(buffer.size()),
                                         file.c_str());
    if (got + 1 < buffer.size() || buffer.size() >= 1 << 20) return std::wstring(buffer.data(), got);
    buffer.resize(buffer.size() * 2);
  }
}

// Removes spaces and, unless `keepQuotes`, quotes around a value.
// Secrets keep their quotes: a password may end with one.
std::wstring trim(std::wstring s, bool keepQuotes = false) {
  const wchar_t* spaces = keepQuotes ? L" \t\r\n" : L" \t\r\n\"";
  s.erase(0, s.find_first_not_of(spaces));
  s.erase(s.find_last_not_of(spaces) + 1);
  return s;
}

// Numbered keys of a section (search1, search2...), read until the first missing number.
std::vector<std::wstring> readList(const std::wstring& file, const wchar_t* section, const wchar_t* prefix) {
  std::vector<std::wstring> out;
  for (int i = 1;; ++i) {
    std::wstring key = prefix + std::to_wstring(i);
    std::wstring value = readIni(file, section, key.c_str(), L"\x01");
    if (value == L"\x01") return out;
    value = trim(value, true);
    if (!value.empty()) out.push_back(value);
  }
}

// GetPrivateProfileString removes one pair of quotes (double or single) around a value:
// values that start and end with the same quote are written with an extra pair of double
// quotes, so they read back unchanged.
std::wstring iniValue(const std::wstring& value) {
  const bool quoted = value.size() >= 2 && value.front() == value.back() && (value.front() == L'"' || value.front() == L'\'');
  return quoted ? L'"' + value + L'"' : value;
}

// WritePrivateProfileString keeps the encoding of an existing file: an ANSI file loses
// the characters outside its code page (Korean song titles in saved searches...). The
// file is converted once to UTF-16, read as UTF-8 when it is valid UTF-8, ANSI otherwise.
bool ensureUtf16(const std::wstring& path) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  std::string bytes;
  char buffer[4096];
  DWORD got = 0;
  DWORD readError = 0;
  for (;;) {
    if (!ReadFile(f, buffer, sizeof buffer, &got, nullptr)) {
      readError = GetLastError();
      break;
    }
    if (got == 0) break;
    bytes.append(buffer, got);
  }
  CloseHandle(f);
  // A partial read must not replace the ini.
  if (readError != 0) {
    log(L"cannot read %ls (error %lu)", path.c_str(), readError);
    return false;
  }
  if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF && static_cast<unsigned char>(bytes[1]) == 0xFE) {
    return true;
  }
  if (bytes.size() >= 3 && bytes.compare(0, 3, "\xEF\xBB\xBF") == 0) bytes.erase(0, 3);
  UINT codePage = CP_UTF8;
  int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
  if (length == 0 && !bytes.empty()) {
    codePage = CP_ACP;
    length = MultiByteToWideChar(CP_ACP, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
  }
  std::wstring text(length, L'\0');
  if (length > 0) MultiByteToWideChar(codePage, 0, bytes.data(), static_cast<int>(bytes.size()), &text[0], length);
  // Written next to the ini, then moved over it: the original stays whole if writing fails.
  const std::wstring temp = path + L".tmp";
  f = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  const unsigned char bom[] = {0xFF, 0xFE};
  const DWORD size = static_cast<DWORD>(text.size() * sizeof(wchar_t));
  DWORD written = 0, writtenText = 0;
  bool ok = WriteFile(f, bom, sizeof bom, &written, nullptr) && written == sizeof bom &&
            (size == 0 || (WriteFile(f, text.data(), size, &writtenText, nullptr) && writtenText == size));
  ok = CloseHandle(f) && ok;
  if (ok) ok = MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
  if (!ok) {
    log(L"cannot convert %ls to UTF-16 (error %lu)", path.c_str(), GetLastError());
    DeleteFileW(temp.c_str());
  }
  return ok;
}
}  // namespace

network::NetworkSettings readNetwork(const std::wstring& ini) {
  network::NetworkSettings n;
  n.enabled = trim(readIni(ini, L"network", L"enabled", L"1")) != L"0";
  unsigned long port = wcstoul(trim(readIni(ini, L"network", L"port", L"5146")).c_str(), nullptr, 10);
  if (port >= 1024 && port <= 65000) n.port = static_cast<unsigned>(port);
  for (std::wstring server : readList(ini, L"network", L"server")) {
    server = trim(server);
    while (!server.empty() && server.back() == L'/') server.pop_back();
    if (!server.empty()) n.servers.push_back(server);
  }
  // Only a missing list gets the default: an emptied list means "offline only".
  if (n.servers.empty() && readIni(ini, L"network", L"server1", L"\x01") == L"\x01") {
    n.servers.push_back(L"https://riffracer.stroyco.eu");
  }
  n.offline = trim(readIni(ini, L"network", L"offline", L"1")) != L"0";
  n.offlineOnly = trim(readIni(ini, L"network", L"offline_only", L"0")) == L"1";
  return n;
}

const Config& config() { return g_config; }

network::NetworkSettings savedNetworkSettings() { return readNetwork(g_config.iniPath); }

bool saveNetworkSettings(const network::NetworkSettings& settings) {
  // Edited on a copy, which then replaces the file: the list on disk is the old one or the
  // new one, never a mix of both.
  const std::wstring tmpPath = g_config.iniPath + L".tmp";
  const wchar_t* ini = tmpPath.c_str();
  if (!CopyFileW(g_config.iniPath.c_str(), ini, FALSE)) {
    if (GetLastError() != ERROR_FILE_NOT_FOUND) return false;
    DeleteFileW(ini);  // no settings yet: start from an empty file, not a leftover copy
  }
  bool ok = true;
  // Numbered keys are rewritten from 1, then every old one past the end removed (a list
  // written by hand may have gaps: up to server99 is checked).
  for (size_t i = 0; i < settings.servers.size(); ++i) {
    ok &= WritePrivateProfileStringW(L"network", (L"server" + std::to_wstring(i + 1)).c_str(),
                                     settings.servers[i].c_str(), ini) != 0;
  }
  for (size_t i = settings.servers.size(); i < 99; ++i) {
    const std::wstring key = L"server" + std::to_wstring(i + 1);
    if (readIni(ini, L"network", key.c_str(), L"\x01") == L"\x01") continue;
    ok &= WritePrivateProfileStringW(L"network", key.c_str(), nullptr, ini) != 0;
  }
  // An empty list is kept as "server1=" (offline only), not replaced by the default server.
  if (settings.servers.empty()) ok &= WritePrivateProfileStringW(L"network", L"server1", L"", ini) != 0;
  ok &= WritePrivateProfileStringW(L"network", L"offline", settings.offline ? L"1" : L"0", ini) != 0;
  ok &= WritePrivateProfileStringW(L"network", L"offline_only", settings.offlineOnly ? L"1" : L"0", ini) != 0;
  WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini);  // flush the profile cache
  ok = ok && MoveFileExW(ini, g_config.iniPath.c_str(), MOVEFILE_REPLACE_EXISTING);
  if (!ok) {
    DeleteFileW(ini);
    return false;
  }
  log(L"server list saved from the settings page (%u servers), applied at the next launch",
      static_cast<unsigned>(settings.servers.size()));
  return true;
}

void loadConfig(HMODULE self) {
  InitializeCriticalSection(&g_logLock);
  InitializeCriticalSection(&g_settingsLock);
  g_logReady = true;

  wchar_t path[MAX_PATH];
  DWORD length = GetModuleFileNameW(self, path, MAX_PATH);
  std::wstring dir(path, length);
  dir.erase(dir.find_last_of(L"\\/") + 1);
  g_config.modDir = dir;

  const std::wstring ini = dir + L"riffracer-reborn.ini";
  g_config.iniPath = ini;
  auto url = [&](const wchar_t* section) {
    std::wstring value = trim(readIni(ini, section, L"url", L""));
    while (!value.empty() && value.back() == L'/') value.pop_back();
    return value;
  };
  g_settings.jellyfinUrl = url(L"jellyfin");
  g_settings.jellyfinUser = trim(readIni(ini, L"jellyfin", L"user", L""));
  g_settings.jellyfinPassword = trim(readIni(ini, L"jellyfin", L"password", L""), true);
  g_settings.jellyfinApiKey = trim(readIni(ini, L"jellyfin", L"api_key", L""));
  g_settings.serverUrl = url(L"server");
  g_settings.token = trim(readIni(ini, L"server", L"token", L""));
  g_settings.youtubeEnabled = trim(readIni(ini, L"youtube", L"enabled", L"0")) == L"1";
  g_settings.youtubeSearches = readList(ini, L"youtube", L"search");
  g_settings.youtubePlaylists = readList(ini, L"youtube", L"playlist");
  g_config.toolsUrl = trim(readIni(ini, L"youtube", L"tools_url", L""));
  while (!g_config.toolsUrl.empty() && g_config.toolsUrl.back() == L'/') g_config.toolsUrl.pop_back();
  std::wstring prefetch = trim(readIni(ini, L"youtube", L"prefetch", L"3"));
  unsigned long prefetchCount = wcstoul(prefetch.c_str(), nullptr, 10);
  g_config.youtubePrefetch = static_cast<unsigned>(prefetchCount > 20 ? 20 : prefetchCount);
  unsigned long port = wcstoul(trim(readIni(ini, L"web", L"port", L"5145")).c_str(), nullptr, 10);
  if (port >= 1024 && port <= 65000) g_config.webPort = static_cast<unsigned>(port);
  g_config.webBrowser = trim(readIni(ini, L"web", L"browser", L"1")) != L"0";
  g_config.network = readNetwork(ini);
  g_monoToStereo = trim(readIni(ini, L"audio", L"mono_to_stereo", L"0")) == L"1" ? 1 : 0;

  std::wstring letter = trim(readIni(ini, L"drive", L"letter", L"R"));
  if (!letter.empty() && iswalpha(letter[0])) g_config.driveLetter = towupper(letter[0]);

  std::wstring maxMb = trim(readIni(ini, L"cache", L"max_size_mb", L"2048"));
  uint64_t mb = wcstoull(maxMb.c_str(), nullptr, 10);
  if (mb > 0) g_config.cacheMaxBytes = mb * 1024 * 1024;

  g_config.cacheDir = dir + L"riffracer-reborn-cache\\";
  g_config.youtubeDir = dir + L"riffracer-reborn-youtube\\";
  g_config.toolsDir = dir + L"riffracer-reborn-tools\\";
}

SourceSettings sourceSettings() {
  Lock lock(g_settingsLock);
  return g_settings;
}

bool saveSourceSettings(const SourceSettings& input) {
  SourceSettings settings = input;
  for (std::wstring* url : {&settings.jellyfinUrl, &settings.serverUrl}) {
    *url = trim(*url);
    while (!url->empty() && url->back() == L'/') url->pop_back();
  }
  settings.jellyfinUser = trim(settings.jellyfinUser);
  settings.jellyfinApiKey = trim(settings.jellyfinApiKey);
  settings.token = trim(settings.token);
  for (auto* list : {&settings.youtubeSearches, &settings.youtubePlaylists}) {
    std::vector<std::wstring> kept;
    for (const std::wstring& item : *list) {
      std::wstring value = trim(item, true);
      // A line break would end the ini value: it becomes a space.
      for (wchar_t& c : value) {
        if (c == L'\r' || c == L'\n') c = L' ';
      }
      if (!value.empty()) kept.push_back(value);
    }
    *list = kept;
  }

  ReentryGuard guard;
  const std::wstring& ini = g_config.iniPath;
  // A new file is created in UTF-16 so that non-ASCII values (accented user names) are kept.
  if (GetFileAttributesW(ini.c_str()) == INVALID_FILE_ATTRIBUTES) {
    HANDLE f = CreateFileW(ini.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
      const unsigned char bom[] = {0xFF, 0xFE};
      DWORD written;
      WriteFile(f, bom, sizeof(bom), &written, nullptr);
      CloseHandle(f);
    }
  } else if (!ensureUtf16(ini)) {
    return false;
  }
  const struct {
    const wchar_t* section;
    const wchar_t* key;
    const std::wstring& value;
  } values[] = {
      {L"jellyfin", L"url", settings.jellyfinUrl},   {L"jellyfin", L"user", settings.jellyfinUser},
      {L"jellyfin", L"password", settings.jellyfinPassword}, {L"jellyfin", L"api_key", settings.jellyfinApiKey},
      {L"server", L"url", settings.serverUrl},       {L"server", L"token", settings.token},
  };
  for (const auto& v : values) {
    if (!WritePrivateProfileStringW(v.section, v.key, v.value.c_str(), ini.c_str())) return false;
  }
  if (!WritePrivateProfileStringW(L"youtube", L"enabled", settings.youtubeEnabled ? L"1" : L"0", ini.c_str())) {
    return false;
  }
  // Numbered keys: the old ones are removed (up to the first gap), then the list is written.
  const struct {
    const wchar_t* prefix;
    const std::vector<std::wstring>& items;
  } lists[] = {{L"search", settings.youtubeSearches}, {L"playlist", settings.youtubePlaylists}};
  for (const auto& list : lists) {
    for (int i = 1;; ++i) {
      std::wstring key = list.prefix + std::to_wstring(i);
      if (readIni(ini, L"youtube", key.c_str(), L"\x01") == L"\x01") break;
      WritePrivateProfileStringW(L"youtube", key.c_str(), nullptr, ini.c_str());
    }
    for (size_t i = 0; i < list.items.size(); ++i) {
      std::wstring key = list.prefix + std::to_wstring(i + 1);
      if (!WritePrivateProfileStringW(L"youtube", key.c_str(), iniValue(list.items[i]).c_str(), ini.c_str())) {
        return false;
      }
    }
  }
  Lock lock(g_settingsLock);
  g_settings = settings;
  return true;
}

void log(const wchar_t* format, ...) {
  if (!g_logReady) return;
  ReentryGuard guard;

  wchar_t message[2048];
  va_list args;
  va_start(args, format);
  _vsnwprintf(message, 2047, format, args);
  va_end(args);
  message[2047] = 0;

  SYSTEMTIME now;
  GetLocalTime(&now);
  wchar_t line[2200];
  _snwprintf(line, 2199, L"%04u-%02u-%02u %02u:%02u:%02u  %ls\r\n", now.wYear, now.wMonth, now.wDay,
             now.wHour, now.wMinute, now.wSecond, message);
  line[2199] = 0;
  std::string utf8 = toUtf8(line);

  Lock lock(g_logLock);
  HANDLE file = CreateFileW((g_config.modDir + L"riffracer-reborn.log").c_str(), FILE_APPEND_DATA,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                            nullptr);
  if (file == INVALID_HANDLE_VALUE) return;
  DWORD written;
  WriteFile(file, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
  CloseHandle(file);
}

std::string toUtf8(const std::wstring& s) {
  if (s.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
  std::string out(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
  return out;
}

std::wstring fromUtf8(const std::string& s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  std::wstring out(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
  return out;
}

std::wstring fromAnsi(const char* s) {
  if (!s) return {};
  int n = MultiByteToWideChar(CP_ACP, 0, s, -1, nullptr, 0);
  if (n <= 1) return {};
  std::wstring out(n - 1, L'\0');
  MultiByteToWideChar(CP_ACP, 0, s, -1, out.data(), n);
  return out;
}

std::wstring lower(std::wstring s) {
  for (auto& c : s) c = towlower(c);
  return s;
}

ReentryGuard::ReentryGuard() : previous_(t_reentry) { t_reentry = true; }
ReentryGuard::~ReentryGuard() { t_reentry = previous_; }
bool ReentryGuard::active() { return t_reentry; }

// SHA-256 of a file, lowercase hex; empty on error.
std::string sha256File(const std::wstring& path) {
  std::string hex;
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  BCRYPT_HASH_HANDLE hash = nullptr;
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return hex;
  if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
      BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
    std::vector<char> buffer(64 * 1024);
    DWORD got = 0;
    bool ok = true;
    for (;;) {
      // A read error is not the end of the file: no hash rather than the hash of a part.
      if (!ReadFile(f, buffer.data(), static_cast<DWORD>(buffer.size()), &got, nullptr)) ok = false;
      if (!ok || got == 0) break;
      ok = BCryptHashData(hash, reinterpret_cast<PUCHAR>(buffer.data()), got, 0) == 0;
    }
    unsigned char digest[32];
    if (ok && BCryptFinishHash(hash, digest, sizeof digest, 0) == 0) {
      static const char* const kHex = "0123456789abcdef";
      for (unsigned char b : digest) {
        hex += kHex[b >> 4];
        hex += kHex[b & 15];
      }
    }
  }
  if (hash) BCryptDestroyHash(hash);
  if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
  CloseHandle(f);
  return hex;
}

bool monoToStereoEnabled() { return InterlockedCompareExchange(&g_monoToStereo, 0, 0) != 0; }

bool saveMonoToStereo(bool enabled) {
  if (!WritePrivateProfileStringW(L"audio", L"mono_to_stereo", enabled ? L"1" : L"0", g_config.iniPath.c_str())) {
    return false;
  }
  InterlockedExchange(&g_monoToStereo, enabled ? 1 : 0);
  return true;
}

}  // namespace mod

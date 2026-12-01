#include "common.h"

#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <cwctype>

namespace mod {

namespace {
Config g_config;
CRITICAL_SECTION g_logLock;
bool g_logReady = false;
thread_local bool t_reentry = false;

std::wstring readIni(const std::wstring& file, const wchar_t* section, const wchar_t* key,
                     const wchar_t* fallback) {
  wchar_t buffer[1024];
  GetPrivateProfileStringW(section, key, fallback, buffer, 1024, file.c_str());
  return buffer;
}

// Removes spaces and, unless `keepQuotes`, quotes around a value.
// Secrets keep their quotes: a password may end with one.
std::wstring trim(std::wstring s, bool keepQuotes = false) {
  const wchar_t* spaces = keepQuotes ? L" \t\r\n" : L" \t\r\n\"";
  s.erase(0, s.find_first_not_of(spaces));
  s.erase(s.find_last_not_of(spaces) + 1);
  return s;
}
}  // namespace

const Config& config() { return g_config; }

void loadConfig(HMODULE self) {
  InitializeCriticalSection(&g_logLock);
  g_logReady = true;

  wchar_t path[MAX_PATH];
  DWORD length = GetModuleFileNameW(self, path, MAX_PATH);
  std::wstring dir(path, length);
  dir.erase(dir.find_last_of(L"\\/") + 1);
  g_config.modDir = dir;

  const std::wstring ini = dir + L"riffracer-reborn.ini";
  auto url = [&](const wchar_t* section) {
    std::wstring value = trim(readIni(ini, section, L"url", L""));
    while (!value.empty() && value.back() == L'/') value.pop_back();
    return value;
  };
  g_config.jellyfinUrl = url(L"jellyfin");
  g_config.jellyfinUser = trim(readIni(ini, L"jellyfin", L"user", L""));
  g_config.jellyfinPassword = trim(readIni(ini, L"jellyfin", L"password", L""), true);
  g_config.jellyfinApiKey = trim(readIni(ini, L"jellyfin", L"api_key", L""));
  g_config.serverUrl = url(L"server");
  g_config.token = trim(readIni(ini, L"server", L"token", L""));

  std::wstring letter = trim(readIni(ini, L"drive", L"letter", L"R"));
  if (!letter.empty() && iswalpha(letter[0])) g_config.driveLetter = towupper(letter[0]);

  std::wstring maxMb = trim(readIni(ini, L"cache", L"max_size_mb", L"2048"));
  uint64_t mb = wcstoull(maxMb.c_str(), nullptr, 10);
  if (mb > 0) g_config.cacheMaxBytes = mb * 1024 * 1024;

  g_config.cacheDir = dir + L"riffracer-reborn-cache\\";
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

}  // namespace mod

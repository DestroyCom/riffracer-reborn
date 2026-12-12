#include "youtube_tools.h"

#include <windows.h>

#include <cstdio>

#include "common.h"
#include "process.h"
#include "youtube_data.h"

namespace mod::youtube::tools {

namespace {

bool exists(const std::wstring& path) {
  DWORD attributes = GetFileAttributesW(path.c_str());
  return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

std::string today() {
  SYSTEMTIME now;
  GetLocalTime(&now);
  char date[16];
  std::snprintf(date, sizeof date, "%04u-%02u-%02u", now.wYear, now.wMonth, now.wDay);
  return date;
}

std::string readSmallFile(const std::wstring& path) {
  std::string out;
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return out;
  char buffer[64];
  DWORD got = 0;
  if (ReadFile(f, buffer, sizeof buffer, &got, nullptr)) out.assign(buffer, got);
  CloseHandle(f);
  return out;
}

void writeSmallFile(const std::wstring& path, const std::string& text) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) return;
  DWORD written;
  WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
  CloseHandle(f);
}

}  // namespace

std::wstring ytdlp() { return config().toolsDir + L"yt-dlp.exe"; }
std::wstring ffmpeg() { return config().toolsDir + L"ffmpeg.exe"; }

bool installed() {
  ReentryGuard guard;
  return exists(ytdlp()) && exists(ffmpeg());
}

void updateIfDue() {
  ReentryGuard guard;
  if (!exists(ytdlp())) return;
  const std::wstring stamp = config().toolsDir + L"last-update.txt";
  const std::string date = today();
  if (readSmallFile(stamp).rfind(date, 0) == 0) return;
  process::Result r = process::run(quoteArg(ytdlp()) + L" -U", 120 * 1000);
  log(L"yt-dlp update: %ls", !r.started ? L"cannot start" : r.timedOut ? L"timed out"
                                    : r.exitCode == 0 ? L"done" : L"failed");
  if (r.started && !r.timedOut) writeSmallFile(stamp, date);
}

std::wstring version() {
  ReentryGuard guard;
  if (!exists(ytdlp())) return L"";
  process::Result r = process::run(quoteArg(ytdlp()) + L" --version", 30 * 1000);
  if (!r.started || r.timedOut || r.exitCode != 0) return L"";
  std::wstring v = fromUtf8(r.out);
  while (!v.empty() && (v.back() == L'\n' || v.back() == L'\r' || v.back() == L' ')) v.pop_back();
  return v;
}

}  // namespace mod::youtube::tools

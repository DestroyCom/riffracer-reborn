#include "youtube_tools.h"

#include <windows.h>
#include <bcrypt.h>

#include <cstdio>

#include "common.h"
#include "http.h"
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

SRWLOCK g_installLock = SRWLOCK_INIT;

// SHA-256 of a file, lowercase hex; empty on error.
std::string sha256File(const std::wstring& path) {
  std::string hex;
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  BCRYPT_HASH_HANDLE hash = nullptr;
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return hex;
  if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
      BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
    static char buffer[64 * 1024];
    DWORD got = 0;
    bool ok = true;
    while (ok && ReadFile(f, buffer, sizeof buffer, &got, nullptr) && got > 0) {
      ok = BCryptHashData(hash, reinterpret_cast<PUCHAR>(buffer), got, 0) == 0;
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

void removeTree(const std::wstring& dir) {
  WIN32_FIND_DATAW data;
  HANDLE find = FindFirstFileW((dir + L"\\*").c_str(), &data);
  if (find != INVALID_HANDLE_VALUE) {
    do {
      std::wstring name = data.cFileName;
      if (name == L"." || name == L"..") continue;
      std::wstring path = dir + L"\\" + name;
      if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
        removeTree(path);
      } else {
        SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(path.c_str());
      }
    } while (FindNextFileW(find, &data));
    FindClose(find);
  }
  RemoveDirectoryW(dir.c_str());
}

// First "<dir>\*\bin\ffmpeg.exe" (the layout of the FFmpeg build archives).
std::wstring findFfmpeg(const std::wstring& dir) {
  if (exists(dir + L"\\bin\\ffmpeg.exe")) return dir + L"\\bin\\ffmpeg.exe";
  WIN32_FIND_DATAW data;
  HANDLE find = FindFirstFileW((dir + L"\\*").c_str(), &data);
  if (find == INVALID_HANDLE_VALUE) return L"";
  std::wstring found;
  do {
    std::wstring name = data.cFileName;
    if (name == L"." || name == L".." || !(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
    if (exists(dir + L"\\" + name + L"\\bin\\ffmpeg.exe")) found = dir + L"\\" + name + L"\\bin\\ffmpeg.exe";
  } while (found.empty() && FindNextFileW(find, &data));
  FindClose(find);
  return found;
}

struct Tool {
  std::wstring url;      // the file
  std::wstring sumsUrl;  // its checksum list
  std::string sumsName;  // its name in the list
};

// Downloads `tool` to `target` and checks its SHA-256. On failure `target` does not exist.
bool fetchChecked(const Tool& tool, const std::wstring& target, std::string& error) {
  std::string sums;
  http::Request sumsRequest;
  sumsRequest.url = tool.sumsUrl;
  http::Result r = http::fetch(sumsRequest, sums);
  if (!r.ok) {
    error = "checksums: " + r.error;
    return false;
  }
  const std::string expected = youtube::sha256For(sums, tool.sumsName);
  if (expected.size() != 64) {
    error = "no checksum published for " + tool.sumsName;
    return false;
  }
  http::Request request;
  request.url = tool.url;
  r = http::download(request, target);
  if (!r.ok) {
    DeleteFileW(target.c_str());
    error = tool.sumsName + ": " + r.error;
    return false;
  }
  if (sha256File(target) != expected) {
    DeleteFileW(target.c_str());
    error = tool.sumsName + ": checksum mismatch, file rejected";
    return false;
  }
  return true;
}

}  // namespace

std::wstring ytdlp() { return config().toolsDir + L"yt-dlp.exe"; }
std::wstring ffmpeg() { return config().toolsDir + L"ffmpeg.exe"; }

bool installed() {
  ReentryGuard guard;
  return exists(ytdlp()) && exists(ffmpeg());
}

bool update() {
  ReentryGuard guard;
  if (!exists(ytdlp())) return false;
  process::Result r = process::run(quoteArg(ytdlp()) + L" -U", 120 * 1000);
  log(L"yt-dlp update: %ls", !r.started ? L"cannot start" : r.timedOut ? L"timed out"
                                    : r.exitCode == 0 ? L"done" : L"failed");
  if (!r.started || r.timedOut) return false;
  writeSmallFile(config().toolsDir + L"last-update.txt", today());
  return r.exitCode == 0;
}

void updateIfDue() {
  ReentryGuard guard;
  if (!exists(ytdlp())) return;
  if (readSmallFile(config().toolsDir + L"last-update.txt").rfind(today(), 0) == 0) return;
  update();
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

bool install(const std::function<void(const std::wstring&)>& progress, std::string& error) {
  ReentryGuard guard;
  AcquireSRWLockExclusive(&g_installLock);
  struct Unlock {
    ~Unlock() { ReleaseSRWLockExclusive(&g_installLock); }
  } unlock;

  const std::wstring dir = config().toolsDir;
  CreateDirectoryW(dir.c_str(), nullptr);
  const std::wstring& base = config().toolsUrl;
  const Tool ytdlpTool =
      base.empty() ? Tool{L"https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe",
                          L"https://github.com/yt-dlp/yt-dlp/releases/latest/download/SHA2-256SUMS", "yt-dlp.exe"}
                   : Tool{base + L"/yt-dlp.exe", base + L"/SHA2-256SUMS", "yt-dlp.exe"};
  const Tool ffmpegTool =
      base.empty()
          ? Tool{L"https://github.com/yt-dlp/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-gpl.zip",
                 L"https://github.com/yt-dlp/FFmpeg-Builds/releases/download/latest/checksums.sha256",
                 "ffmpeg-master-latest-win64-gpl.zip"}
          : Tool{base + L"/ffmpeg.zip", base + L"/checksums.sha256", "ffmpeg.zip"};

  if (!exists(ytdlp())) {
    progress(L"Downloading yt-dlp...");
    log(L"downloading yt-dlp from %ls", ytdlpTool.url.c_str());
    const std::wstring part = ytdlp() + L".part";
    if (!fetchChecked(ytdlpTool, part, error)) return false;
    if (!MoveFileExW(part.c_str(), ytdlp().c_str(), MOVEFILE_REPLACE_EXISTING)) {
      DeleteFileW(part.c_str());
      error = "cannot write yt-dlp.exe";
      return false;
    }
  }

  if (!exists(ffmpeg())) {
    wchar_t system[MAX_PATH];
    GetSystemDirectoryW(system, MAX_PATH);
    const std::wstring tar = std::wstring(system) + L"\\tar.exe";
    if (!exists(tar)) {
      error = "tar.exe not found (Windows 10 or later required)";
      return false;
    }
    progress(L"Downloading ffmpeg...");
    log(L"downloading ffmpeg from %ls", ffmpegTool.url.c_str());
    const std::wstring zip = dir + L"ffmpeg.zip.part";
    const std::wstring tmp = dir + L"tmp";
    if (!fetchChecked(ffmpegTool, zip, error)) return false;
    progress(L"Extracting ffmpeg...");
    removeTree(tmp);
    CreateDirectoryW(tmp.c_str(), nullptr);
    process::Result r =
        process::run(quoteArg(tar) + L" -xf " + quoteArg(zip) + L" -C " + quoteArg(tmp), 10 * 60 * 1000);
    std::wstring extracted = r.started && !r.timedOut && r.exitCode == 0 ? findFfmpeg(tmp) : L"";
    bool moved = !extracted.empty() && MoveFileExW(extracted.c_str(), ffmpeg().c_str(), MOVEFILE_REPLACE_EXISTING);
    DeleteFileW(zip.c_str());
    removeTree(tmp);
    if (!moved) {
      error = extracted.empty() ? "ffmpeg.exe not found in the archive" : "cannot write ffmpeg.exe";
      return false;
    }
  }
  log(L"YouTube tools installed");
  progress(L"");
  return true;
}

}  // namespace mod::youtube::tools

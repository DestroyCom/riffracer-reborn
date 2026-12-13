#include "resample.h"

#include <windows.h>

#include <cwchar>

#include "audio_info.h"
#include "vfs.h"
#include "common.h"
#include "process.h"
#include "youtube_data.h"
#include "youtube_tools.h"

namespace mod::audio {

namespace {

SRWLOCK g_lock = SRWLOCK_INIT;  // one conversion at a time

bool exists(const std::wstring& path) {
  DWORD a = GetFileAttributesW(path.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring extensionOf(const std::wstring& path) {
  const size_t dot = path.find_last_of(L'.');
  return dot == std::wstring::npos ? L"" : lower(path.substr(dot));
}

std::wstring fileName(const std::wstring& path) { return path.substr(path.find_last_of(L"\\/") + 1); }

}  // namespace

bool mayNeedResampling(const wchar_t* name) {
  if (!name) return false;
  const std::wstring ext = extensionOf(name);
  return ext == L".flac" || ext == L".wav";
}

std::optional<std::wstring> resampled(const std::wstring& path) {
  if (!resampleEnabled() || !mayNeedResampling(path.c_str())) return std::nullopt;
  ReentryGuard guard;
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                         OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return std::nullopt;
  BY_HANDLE_FILE_INFORMATION info{};
  // Small reads at the header positions: metadata before them can be of any size.
  const unsigned rate = sampleRate([&](uint64_t offset, size_t size) {
    std::string data(size, '\0');
    LARGE_INTEGER at;
    at.QuadPart = static_cast<LONGLONG>(offset);
    DWORD got = 0;
    if (!SetFilePointerEx(f, at, nullptr, FILE_BEGIN) ||
        !ReadFile(f, &data[0], static_cast<DWORD>(size), &got, nullptr)) {
      return std::string();
    }
    data.resize(got);
    return data;
  });
  const bool known = GetFileInformationByHandle(f, &info);
  CloseHandle(f);
  if (!known || rate <= 44100) return std::nullopt;

  const std::wstring ffmpeg = youtube::tools::ffmpeg();
  if (!exists(ffmpeg)) {
    log(L"%ls is at %u Hz but ffmpeg is not installed: opened as is (settings page, Hi-res songs)",
        fileName(path).c_str(), rate);
    return std::nullopt;
  }
  // One copy per file version: path, size and write time; for songs of the cache, whose write
  // time is refreshed at each opening (most recently played), the creation time instead.
  uint64_t key = 1469598103934665603ull;
  auto mix = [&](const void* data, size_t size) {
    for (size_t i = 0; i < size; ++i) key = (key ^ static_cast<const unsigned char*>(data)[i]) * 1099511628211ull;
  };
  const std::wstring lowered = lower(path);
  mix(lowered.data(), lowered.size() * sizeof(wchar_t));
  mix(&info.nFileSizeHigh, sizeof info.nFileSizeHigh);
  mix(&info.nFileSizeLow, sizeof info.nFileSizeLow);
  const bool inCache = lowered.rfind(lower(config().cacheDir), 0) == 0;
  mix(inCache ? &info.ftCreationTime : &info.ftLastWriteTime, sizeof info.ftLastWriteTime);
  wchar_t hex[17];
  swprintf(hex, 17, L"%016llx", static_cast<unsigned long long>(key));
  const std::wstring ext = extensionOf(path);
  const std::wstring out = config().cacheDir + L"resampled-" + hex + ext;

  AcquireSRWLockExclusive(&g_lock);
  struct Unlock {
    ~Unlock() { ReleaseSRWLockExclusive(&g_lock); }
  } unlock;
  if (exists(out)) return out;
  const std::wstring part = out + L".part";
  const std::wstring command = youtube::quoteArg(ffmpeg) + L" -nostdin -y -v error -i " + youtube::quoteArg(path) +
                               L" -ar 44100 -f " + (ext == L".flac" ? L"flac" : L"wav") + L" " +
                               youtube::quoteArg(part);
  const DWORD started = GetTickCount();
  process::Result r = process::run(command, 5 * 60 * 1000);
  if (!r.started || r.timedOut || r.exitCode != 0 || !MoveFileExW(part.c_str(), out.c_str(), MOVEFILE_REPLACE_EXISTING)) {
    DeleteFileW(part.c_str());
    log(L"%ls could not be resampled (ffmpeg %ls): opened as is", fileName(path).c_str(),
        !r.started ? L"did not start" : r.timedOut ? L"timed out" : L"failed");
    return std::nullopt;
  }
  log(L"%ls resampled from %u Hz to 44100 Hz (%lu ms)", fileName(path).c_str(), rate, GetTickCount() - started);
  // The copies count in the cache size. The song itself is kept too: its hash identifies
  // the track (AudioSha256) and is read from it.
  vfs::trimCacheKeeping(out, path);
  return out;
}

}  // namespace mod::audio

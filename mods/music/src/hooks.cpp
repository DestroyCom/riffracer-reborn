// Hooks on the Windows file functions used by the game and its C runtime.
// Calls on the virtual drive are answered from the server; every other call
// goes to the original function unchanged.

#include "hooks.h"

#include <MinHook.h>

#include <cwchar>
#include <cwctype>
#include <optional>
#include <set>
#include <vector>

#include "common.h"
#include "relay.h"
#include "resample.h"
#include "vfs.h"

namespace mod::hooks {

namespace {

// --- Originals --------------------------------------------------------------
// Index 0: kernel32 implementation, index 1: kernelbase implementation (null when the
// function is not hooked there). The detour hooked in module M calls o<Function>[M].

decltype(&GetLogicalDrives) oGetLogicalDrives[2];
decltype(&FindFirstFileW) oFindFirstFileW[2];
decltype(&FindFirstFileExW) oFindFirstFileExW[2];
decltype(&FindNextFileW) oFindNextFileW[2];
decltype(&FindClose) oFindClose[2];
decltype(&CreateFileW) oCreateFileW[2];
decltype(&CreateFileA) oCreateFileA[2];
decltype(&GetFileAttributesW) oGetFileAttributesW[2];
decltype(&GetFileAttributesA) oGetFileAttributesA[2];
decltype(&GetFileAttributesExW) oGetFileAttributesExW[2];
decltype(&GetLongPathNameW) oGetLongPathNameW[2];
decltype(&GetShortPathNameW) oGetShortPathNameW[2];

// --- Helpers ----------------------------------------------------------------

constexpr DWORD kFileAttributes = FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_ARCHIVE;

struct FindState {
  std::vector<WIN32_FIND_DATAW> results;
  size_t next = 0;
};
CRITICAL_SECTION g_findLock;
std::set<FindState*> g_finds;

bool isFind(HANDLE h) {
  Lock lock(g_findLock);
  return g_finds.count(static_cast<FindState*>(h)) != 0;
}

std::optional<std::wstring> virtualPath(const wchar_t* path) {
  if (!path || ReentryGuard::active()) return std::nullopt;
  return vfs::toServerPath(path);
}

FILETIME fixedTime() {
  // 2015-01-01, the release year of the game: stable dates for every virtual entry.
  SYSTEMTIME st = {2015, 1, 4, 1, 0, 0, 0, 0};
  FILETIME ft;
  SystemTimeToFileTime(&st, &ft);
  return ft;
}

DWORD attributesOf(const vfs::Entry& e) { return e.directory ? FILE_ATTRIBUTE_DIRECTORY : kFileAttributes; }

WIN32_FIND_DATAW findData(const vfs::Entry& e) {
  WIN32_FIND_DATAW d = {};
  d.dwFileAttributes = attributesOf(e);
  d.ftCreationTime = d.ftLastAccessTime = d.ftLastWriteTime = fixedTime();
  d.nFileSizeHigh = static_cast<DWORD>(e.size >> 32);
  d.nFileSizeLow = static_cast<DWORD>(e.size);
  wcsncpy(d.cFileName, e.name.c_str(), MAX_PATH - 1);
  return d;
}

// Windows wildcard matching ('*' and '?'); "*.*" matches every name.
bool matches(const wchar_t* mask, const wchar_t* name) {
  if (wcscmp(mask, L"*.*") == 0 || wcscmp(mask, L"*") == 0) return true;
  const wchar_t *m = mask, *n = name, *star = nullptr, *retry = nullptr;
  while (*n) {
    if (*m == L'*') {
      star = m++;
      retry = n;
    } else if (*m == L'?' || towlower(*m) == towlower(*n)) {
      ++m;
      ++n;
    } else if (star) {
      m = star + 1;
      n = ++retry;
    } else {
      return false;
    }
  }
  while (*m == L'*') ++m;
  return *m == 0;
}

HANDLE findFirst(const std::wstring& pattern, WIN32_FIND_DATAW* out) {
  size_t slash = pattern.find_last_of(L"\\/");
  std::wstring dir = slash == std::wstring::npos ? pattern.substr(0, 2) : pattern.substr(0, slash + 1);
  std::wstring mask = slash == std::wstring::npos ? pattern.substr(2) : pattern.substr(slash + 1);
  if (mask.empty()) mask = L"*";

  auto serverDir = vfs::toServerPath(dir);
  std::vector<vfs::Entry> entries;
  if (!serverDir || !vfs::list(*serverDir, entries)) {
    SetLastError(ERROR_PATH_NOT_FOUND);
    return INVALID_HANDLE_VALUE;
  }

  auto* state = new FindState;
  if (!serverDir->empty()) {
    for (const wchar_t* dot : {L".", L".."}) {
      if (matches(mask.c_str(), dot)) state->results.push_back(findData({dot, true, 0}));
    }
  }
  for (const vfs::Entry& e : entries) {
    if (matches(mask.c_str(), e.name.c_str())) state->results.push_back(findData(e));
  }
  if (state->results.empty()) {
    delete state;
    SetLastError(ERROR_FILE_NOT_FOUND);
    return INVALID_HANDLE_VALUE;
  }
  *out = state->results[state->next++];
  {
    Lock lock(g_findLock);
    g_finds.insert(state);
  }
  return static_cast<HANDLE>(state);
}

DWORD copyPath(const std::wstring& path, LPWSTR out, DWORD outLength) {
  DWORD needed = static_cast<DWORD>(path.size()) + 1;
  if (!out || outLength < needed) return needed;
  wcscpy(out, path.c_str());
  return needed - 1;
}

// --- Hooks ------------------------------------------------------------------

// Implementation closest to the kernel: kernelbase when hooked there, else kernel32.
template <typename T>
T lowest(T (&originals)[2]) {
  return originals[1] ? originals[1] : originals[0];
}

template <int M>
DWORD WINAPI hGetLogicalDrives() {
  DWORD drives = oGetLogicalDrives[M]();
  if (!ReentryGuard::active()) drives |= 1u << (config().driveLetter - L'A');
  return drives;
}

template <int M>
HANDLE WINAPI hFindFirstFileW(LPCWSTR name, LPWIN32_FIND_DATAW data) {
  if (!virtualPath(name)) return oFindFirstFileW[M](name, data);
  return findFirst(name, data);
}

template <int M>
HANDLE WINAPI hFindFirstFileExW(LPCWSTR name, FINDEX_INFO_LEVELS level, LPVOID data, FINDEX_SEARCH_OPS op,
                                LPVOID filter, DWORD flags) {
  if (!virtualPath(name)) return oFindFirstFileExW[M](name, level, data, op, filter, flags);
  return findFirst(name, static_cast<WIN32_FIND_DATAW*>(data));
}

template <int M>
BOOL WINAPI hFindNextFileW(HANDLE h, LPWIN32_FIND_DATAW data) {
  if (!isFind(h)) return oFindNextFileW[M](h, data);
  auto* state = static_cast<FindState*>(h);
  if (state->next >= state->results.size()) {
    SetLastError(ERROR_NO_MORE_FILES);
    return FALSE;
  }
  *data = state->results[state->next++];
  return TRUE;
}

template <int M>
BOOL WINAPI hFindClose(HANDLE h) {
  if (!isFind(h)) return oFindClose[M](h);
  {
    Lock lock(g_findLock);
    g_finds.erase(static_cast<FindState*>(h));
  }
  delete static_cast<FindState*>(h);
  return TRUE;
}

// Audio files the game opens for reading: the relay puts the SHA-256 of the last one on the
// tracks it creates (see relay.h). Only the path is noted here; nothing is read.
bool isAudioFile(const wchar_t* name) {
  const size_t length = wcslen(name);
  for (const wchar_t* ext : {L".mp3", L".ogg", L".flac", L".wav"}) {
    const size_t n = wcslen(ext);
    if (length > n && _wcsicmp(name + length - n, ext) == 0) return true;
  }
  return false;
}

void noteAudioFile(const wchar_t* name, DWORD access, DWORD disposition) {
  if (!name || ReentryGuard::active() || !isAudioFile(name)) return;
  const DWORD writeAccess = GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE;
  if ((access & writeAccess) || disposition != OPEN_EXISTING) return;
  ReentryGuard guard;
  wchar_t full[MAX_PATH];
  const DWORD n = GetFullPathNameW(name, MAX_PATH, full, nullptr);
  if (n == 0 || n >= MAX_PATH) return;
  relay::audioFileOpened(std::wstring(full, n));
}

// A song above 44.1 kHz opened for reading: its resampled copy (see resample.h), if any.
std::optional<std::wstring> resampledCopy(const wchar_t* name, DWORD access, DWORD disposition) {
  if (!name || ReentryGuard::active() || !audio::mayNeedResampling(name) || !resampleEnabled()) return std::nullopt;
  const DWORD writeAccess = GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE;
  if ((access & writeAccess) || disposition != OPEN_EXISTING) return std::nullopt;
  return audio::resampled(name);
}

HANDLE openVirtual(const std::wstring& serverPath, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa,
                   DWORD disposition, DWORD flags) {
  const DWORD writeAccess = GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE;
  if ((access & writeAccess) || (disposition != OPEN_EXISTING && disposition != OPEN_ALWAYS)) {
    SetLastError(ERROR_ACCESS_DENIED);
    return INVALID_HANDLE_VALUE;
  }
  auto entry = vfs::stat(serverPath);
  if (!entry) {
    SetLastError(ERROR_FILE_NOT_FOUND);
    return INVALID_HANDLE_VALUE;
  }
  if (entry->directory) {
    SetLastError(ERROR_ACCESS_DENIED);
    return INVALID_HANDLE_VALUE;
  }
  auto local = vfs::localCopy(serverPath);
  if (!local) {
    SetLastError(ERROR_FILE_NOT_FOUND);
    return INVALID_HANDLE_VALUE;
  }
  noteAudioFile(local->c_str(), access, OPEN_EXISTING);
  if (auto copy = audio::resampled(*local)) local = copy;
  return lowest(oCreateFileW)(local->c_str(), access, share | FILE_SHARE_READ, sa, OPEN_EXISTING, flags, nullptr);
}

// ParseOctane.dll of the game, opened for reading: the copy that points to the relay
// (see relay.h). Any other file, or the same file opened for writing, is left alone.
std::wstring g_parseOctane;  // full path, lowercase

std::optional<std::wstring> parseOctaneRedirect(const wchar_t* name, DWORD access, DWORD disposition) {
  if (!name || ReentryGuard::active() || g_parseOctane.empty()) return std::nullopt;
  const size_t length = wcslen(name);
  static const wchar_t kName[] = L"parseoctane.dll";
  const size_t nameLength = wcslen(kName);
  if (length < nameLength || _wcsicmp(name + length - nameLength, kName) != 0) return std::nullopt;
  const DWORD writeAccess = GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE;
  if ((access & writeAccess) || disposition != OPEN_EXISTING) return std::nullopt;
  wchar_t full[MAX_PATH];
  const DWORD n = GetFullPathNameW(name, MAX_PATH, full, nullptr);
  if (n == 0 || n >= MAX_PATH) return std::nullopt;
  std::wstring path = lower(std::wstring(full, n));
  if (path.rfind(L"\\\\?\\", 0) == 0) path.erase(0, 4);
  if (path != g_parseOctane) return std::nullopt;
  ReentryGuard guard;
  return relay::parseOctaneCopy();
}

template <int M>
HANDLE WINAPI hCreateFileW(LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition,
                           DWORD flags, HANDLE templ) {
  if (auto copy = parseOctaneRedirect(name, access, disposition)) {
    return oCreateFileW[M](copy->c_str(), access, share, sa, disposition, flags, templ);
  }
  auto path = virtualPath(name);
  if (!path) {
    noteAudioFile(name, access, disposition);
    if (auto copy = resampledCopy(name, access, disposition)) {
      return oCreateFileW[M](copy->c_str(), access, share, sa, disposition, flags, templ);
    }
    return oCreateFileW[M](name, access, share, sa, disposition, flags, templ);
  }
  return openVirtual(*path, access, share, sa, disposition, flags);
}

template <int M>
HANDLE WINAPI hCreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition,
                           DWORD flags, HANDLE templ) {
  std::wstring wide = fromAnsi(name);
  if (auto copy = parseOctaneRedirect(wide.c_str(), access, disposition)) {
    return lowest(oCreateFileW)(copy->c_str(), access, share, sa, disposition, flags, templ);
  }
  auto path = virtualPath(wide.c_str());
  if (!path) {
    noteAudioFile(wide.c_str(), access, disposition);
    if (auto copy = resampledCopy(wide.c_str(), access, disposition)) {
      return lowest(oCreateFileW)(copy->c_str(), access, share, sa, disposition, flags, templ);
    }
    return oCreateFileA[M](name, access, share, sa, disposition, flags, templ);
  }
  return openVirtual(*path, access, share, sa, disposition, flags);
}

DWORD virtualAttributes(const std::wstring& serverPath) {
  auto entry = vfs::stat(serverPath);
  if (!entry) {
    SetLastError(ERROR_FILE_NOT_FOUND);
    return INVALID_FILE_ATTRIBUTES;
  }
  return attributesOf(*entry);
}

template <int M>
DWORD WINAPI hGetFileAttributesW(LPCWSTR name) {
  auto path = virtualPath(name);
  return path ? virtualAttributes(*path) : oGetFileAttributesW[M](name);
}

template <int M>
DWORD WINAPI hGetFileAttributesA(LPCSTR name) {
  std::wstring wide = fromAnsi(name);
  auto path = virtualPath(wide.c_str());
  return path ? virtualAttributes(*path) : oGetFileAttributesA[M](name);
}

template <int M>
BOOL WINAPI hGetFileAttributesExW(LPCWSTR name, GET_FILEEX_INFO_LEVELS level, LPVOID info) {
  auto path = virtualPath(name);
  if (!path) return oGetFileAttributesExW[M](name, level, info);
  auto entry = vfs::stat(*path);
  if (!entry) {
    SetLastError(ERROR_FILE_NOT_FOUND);
    return FALSE;
  }
  auto* d = static_cast<WIN32_FILE_ATTRIBUTE_DATA*>(info);
  WIN32_FIND_DATAW f = findData(*entry);
  d->dwFileAttributes = f.dwFileAttributes;
  d->ftCreationTime = f.ftCreationTime;
  d->ftLastAccessTime = f.ftLastAccessTime;
  d->ftLastWriteTime = f.ftLastWriteTime;
  d->nFileSizeHigh = f.nFileSizeHigh;
  d->nFileSizeLow = f.nFileSizeLow;
  return TRUE;
}

DWORD virtualLongPath(LPCWSTR name, LPWSTR out, DWORD outLength) {
  auto path = virtualPath(name);
  if (!vfs::stat(*path)) {
    SetLastError(ERROR_FILE_NOT_FOUND);
    return 0;
  }
  return copyPath(name, out, outLength);
}

template <int M>
DWORD WINAPI hGetLongPathNameW(LPCWSTR name, LPWSTR out, DWORD outLength) {
  if (!virtualPath(name)) return oGetLongPathNameW[M](name, out, outLength);
  return virtualLongPath(name, out, outLength);
}

template <int M>
DWORD WINAPI hGetShortPathNameW(LPCWSTR name, LPWSTR out, DWORD outLength) {
  if (!virtualPath(name)) return oGetShortPathNameW[M](name, out, outLength);
  return virtualLongPath(name, out, outLength);
}

// On Windows 7 and later, most kernel32 functions are stubs over kernelbase.dll, some are
// implemented in kernel32 itself, and some callers (C runtimes linked against API sets) call
// kernelbase directly. Each function is hooked in kernelbase and, when kernel32 has a
// distinct implementation, in kernel32 too. A call that goes through both hooks is handled
// by the first one; the second one sees either nothing or a non-virtual path.
template <typename T>
bool hookIn(const wchar_t* module, const char* name, T detour, T* original) {
  MH_STATUS status = MH_CreateHookApi(module, name, reinterpret_cast<LPVOID>(detour),
                                      reinterpret_cast<LPVOID*>(original));
  if (status != MH_OK) {
    log(L"cannot hook %ls!%hs: %hs", module, name, MH_StatusToString(status));
    return false;
  }
  return true;
}

template <typename T>
bool hook(const char* name, T kernel32Detour, T kernelbaseDetour, T (&originals)[2]) {
  HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
  HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
  FARPROC inK32 = k32 ? GetProcAddress(k32, name) : nullptr;
  FARPROC inKb = kb ? GetProcAddress(kb, name) : nullptr;

  bool ok = true;
  if (inKb) ok &= hookIn(L"kernelbase", name, kernelbaseDetour, &originals[1]);
  if (inK32 && inK32 != inKb) ok &= hookIn(L"kernel32", name, kernel32Detour, &originals[0]);
  if (!inK32 && !inKb) {
    log(L"%hs not found", name);
    return false;
  }
  return ok;
}

#define HOOK(fn) hook(#fn, &h##fn<0>, &h##fn<1>, o##fn)

}  // namespace

bool install() {
  InitializeCriticalSection(&g_findLock);
  wchar_t exe[MAX_PATH];
  const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
  if (n > 0 && n < MAX_PATH) {
    std::wstring dir(exe, n);
    g_parseOctane = lower(dir.substr(0, dir.find_last_of(L"\\/") + 1) + L"ParseOctane.dll");
  }
  if (MH_Initialize() != MH_OK) {
    log(L"MinHook initialisation failed");
    return false;
  }
  bool ok = true;
  ok &= HOOK(GetLogicalDrives);
  ok &= HOOK(FindFirstFileW);
  ok &= HOOK(FindFirstFileExW);
  ok &= HOOK(FindNextFileW);
  ok &= HOOK(FindClose);
  ok &= HOOK(CreateFileW);
  ok &= HOOK(CreateFileA);
  ok &= HOOK(GetFileAttributesW);
  ok &= HOOK(GetFileAttributesA);
  ok &= HOOK(GetFileAttributesExW);
  ok &= HOOK(GetLongPathNameW);
  ok &= HOOK(GetShortPathNameW);
  if (!ok) return false;

  if (MH_EnableHook(MH_ALL_HOOKS) != MH_OK) {
    log(L"cannot enable the hooks");
    return false;
  }
  return true;
}

}  // namespace mod::hooks

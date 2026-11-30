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
#include "vfs.h"

namespace mod::hooks {

namespace {

// --- Originals --------------------------------------------------------------

decltype(&GetLogicalDrives) oGetLogicalDrives;
decltype(&FindFirstFileW) oFindFirstFileW;
decltype(&FindFirstFileExW) oFindFirstFileExW;
decltype(&FindNextFileW) oFindNextFileW;
decltype(&FindClose) oFindClose;
decltype(&CreateFileW) oCreateFileW;
decltype(&CreateFileA) oCreateFileA;
decltype(&GetFileAttributesW) oGetFileAttributesW;
decltype(&GetFileAttributesA) oGetFileAttributesA;
decltype(&GetFileAttributesExW) oGetFileAttributesExW;
decltype(&GetLongPathNameW) oGetLongPathNameW;
decltype(&GetShortPathNameW) oGetShortPathNameW;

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
  if (!path || ReentryGuard::active() || !config().enabled()) return std::nullopt;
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

DWORD WINAPI hGetLogicalDrives() {
  DWORD drives = oGetLogicalDrives();
  if (config().enabled() && !ReentryGuard::active()) drives |= 1u << (config().driveLetter - L'A');
  return drives;
}

HANDLE WINAPI hFindFirstFileW(LPCWSTR name, LPWIN32_FIND_DATAW data) {
  if (!virtualPath(name)) return oFindFirstFileW(name, data);
  return findFirst(name, data);
}

HANDLE WINAPI hFindFirstFileExW(LPCWSTR name, FINDEX_INFO_LEVELS level, LPVOID data, FINDEX_SEARCH_OPS op,
                                LPVOID filter, DWORD flags) {
  if (!virtualPath(name)) return oFindFirstFileExW(name, level, data, op, filter, flags);
  return findFirst(name, static_cast<WIN32_FIND_DATAW*>(data));
}

BOOL WINAPI hFindNextFileW(HANDLE h, LPWIN32_FIND_DATAW data) {
  if (!isFind(h)) return oFindNextFileW(h, data);
  auto* state = static_cast<FindState*>(h);
  if (state->next >= state->results.size()) {
    SetLastError(ERROR_NO_MORE_FILES);
    return FALSE;
  }
  *data = state->results[state->next++];
  return TRUE;
}

BOOL WINAPI hFindClose(HANDLE h) {
  if (!isFind(h)) return oFindClose(h);
  {
    Lock lock(g_findLock);
    g_finds.erase(static_cast<FindState*>(h));
  }
  delete static_cast<FindState*>(h);
  return TRUE;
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
  return oCreateFileW(local->c_str(), access, share | FILE_SHARE_READ, sa, OPEN_EXISTING, flags, nullptr);
}

HANDLE WINAPI hCreateFileW(LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition,
                           DWORD flags, HANDLE templ) {
  auto path = virtualPath(name);
  if (!path) return oCreateFileW(name, access, share, sa, disposition, flags, templ);
  return openVirtual(*path, access, share, sa, disposition, flags);
}

HANDLE WINAPI hCreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition,
                           DWORD flags, HANDLE templ) {
  std::wstring wide = fromAnsi(name);
  auto path = virtualPath(wide.c_str());
  if (!path) return oCreateFileA(name, access, share, sa, disposition, flags, templ);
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

DWORD WINAPI hGetFileAttributesW(LPCWSTR name) {
  auto path = virtualPath(name);
  return path ? virtualAttributes(*path) : oGetFileAttributesW(name);
}

DWORD WINAPI hGetFileAttributesA(LPCSTR name) {
  std::wstring wide = fromAnsi(name);
  auto path = virtualPath(wide.c_str());
  return path ? virtualAttributes(*path) : oGetFileAttributesA(name);
}

BOOL WINAPI hGetFileAttributesExW(LPCWSTR name, GET_FILEEX_INFO_LEVELS level, LPVOID info) {
  auto path = virtualPath(name);
  if (!path) return oGetFileAttributesExW(name, level, info);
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

DWORD WINAPI hGetLongPathNameW(LPCWSTR name, LPWSTR out, DWORD outLength) {
  if (!virtualPath(name)) return oGetLongPathNameW(name, out, outLength);
  return virtualLongPath(name, out, outLength);
}

DWORD WINAPI hGetShortPathNameW(LPCWSTR name, LPWSTR out, DWORD outLength) {
  if (!virtualPath(name)) return oGetShortPathNameW(name, out, outLength);
  return virtualLongPath(name, out, outLength);
}

// On Windows 7 and later, kernel32 functions are thin stubs over kernelbase.dll, and some
// callers (C runtimes linked against API sets) call kernelbase directly. Hooking the
// kernelbase implementation covers both paths; kernel32 is the fallback (older Windows, Wine).
const wchar_t* moduleFor(const char* name) {
  HMODULE kernelbase = GetModuleHandleW(L"kernelbase.dll");
  if (kernelbase && GetProcAddress(kernelbase, name)) return L"kernelbase";
  return L"kernel32";
}

template <typename T>
bool hook(const char* name, T detour, T* original) {
  const wchar_t* module = moduleFor(name);
  MH_STATUS status = MH_CreateHookApi(module, name, reinterpret_cast<LPVOID>(detour),
                                      reinterpret_cast<LPVOID*>(original));
  if (status != MH_OK) {
    log(L"cannot hook %ls!%hs: %hs", module, name, MH_StatusToString(status));
    return false;
  }
  return true;
}

}  // namespace

bool install() {
  InitializeCriticalSection(&g_findLock);
  if (MH_Initialize() != MH_OK) {
    log(L"MinHook initialisation failed");
    return false;
  }
  bool ok = true;
  ok &= hook("GetLogicalDrives", &hGetLogicalDrives, &oGetLogicalDrives);
  ok &= hook("FindFirstFileW", &hFindFirstFileW, &oFindFirstFileW);
  ok &= hook("FindFirstFileExW", &hFindFirstFileExW, &oFindFirstFileExW);
  ok &= hook("FindNextFileW", &hFindNextFileW, &oFindNextFileW);
  ok &= hook("FindClose", &hFindClose, &oFindClose);
  ok &= hook("CreateFileW", &hCreateFileW, &oCreateFileW);
  ok &= hook("CreateFileA", &hCreateFileA, &oCreateFileA);
  ok &= hook("GetFileAttributesW", &hGetFileAttributesW, &oGetFileAttributesW);
  ok &= hook("GetFileAttributesA", &hGetFileAttributesA, &oGetFileAttributesA);
  ok &= hook("GetFileAttributesExW", &hGetFileAttributesExW, &oGetFileAttributesExW);
  ok &= hook("GetLongPathNameW", &hGetLongPathNameW, &oGetLongPathNameW);
  ok &= hook("GetShortPathNameW", &hGetShortPathNameW, &oGetShortPathNameW);
  if (!ok) return false;

  if (MH_EnableHook(MH_ALL_HOOKS) != MH_OK) {
    log(L"cannot enable the hooks");
    return false;
  }
  return true;
}

}  // namespace mod::hooks

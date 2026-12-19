// Hooks on the Windows file functions used by the game and its C runtime.
// Calls on the virtual drive are answered from the server; every other call
// goes to the original function unchanged.

#include "hooks.h"

#include <MinHook.h>
#include <winternl.h>

#include <cwchar>
#include <cwctype>
#include <optional>
#include <set>
#include <vector>

#include "common.h"
#include "names.h"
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

// ntdll: below every Win32 file function (the .NET runtime, the loader, CreateFile2...).
using NtCreateFileFn = NTSTATUS(NTAPI*)(PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK, PLARGE_INTEGER,
                                        ULONG, ULONG, ULONG, ULONG, PVOID, ULONG);
using NtOpenFileFn = NTSTATUS(NTAPI*)(PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK, ULONG, ULONG);
NtCreateFileFn oNtCreateFile;
NtOpenFileFn oNtOpenFile;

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

// Rights that change the file or its metadata: such an opening keeps the original file.
constexpr DWORD kWriteRights = GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA | FILE_WRITE_ATTRIBUTES |
                               FILE_WRITE_EA | DELETE | WRITE_DAC | WRITE_OWNER;

// The name a file is opened by, with an 8.3 alias in its last part expanded: the game opens
// the songs of a local folder by their short names (it calls GetShortPathNameW first), so
// that song.flac arrives as SONG~1.FLA. Called under a ReentryGuard.
std::wstring longName(const wchar_t* name) {
  const wchar_t* leaf = name;
  for (const wchar_t* p = name; *p; ++p) {
    if (*p == L'\\' || *p == L'/') leaf = p + 1;
  }
  if (!wcschr(leaf, L'~')) return name;
  wchar_t full[MAX_PATH * 2];
  const DWORD n = GetLongPathNameW(name, full, MAX_PATH * 2);
  return n > 0 && n < MAX_PATH * 2 ? std::wstring(full, n) : std::wstring(name);
}

// A song opened for reading: its long name (see longName), else nothing.
std::optional<std::wstring> songOpened(const wchar_t* name, DWORD access, DWORD disposition) {
  if (!name || ReentryGuard::active() || (access & kWriteRights) || disposition != OPEN_EXISTING) return std::nullopt;
  ReentryGuard guard;
  std::wstring song = longName(name);
  if (!isAudioFile(song.c_str())) return std::nullopt;
  return song;
}

void noteAudioFile(const wchar_t* name, DWORD access, DWORD disposition) {
  auto song = songOpened(name, access, disposition);
  if (!song) return;
  ReentryGuard guard;
  wchar_t full[MAX_PATH * 2];
  const DWORD n = GetFullPathNameW(song->c_str(), MAX_PATH * 2, full, nullptr);
  if (n == 0 || n >= MAX_PATH * 2) return;
  // Every folder of the path in its long form (C:\PROGRA~2\... is the game folder too).
  wchar_t expanded[MAX_PATH * 2];
  const DWORD e = GetLongPathNameW(full, expanded, MAX_PATH * 2);
  const std::wstring path = e > 0 && e < MAX_PATH * 2 ? std::wstring(expanded, e) : std::wstring(full, n);
  // The game's own sounds (menu music reopened back in the menu) are not the player's song.
  const Config& c = config();
  if (!names::isPlayerSong(path, c.modDir, {c.cacheDir, c.youtubeDir})) return;
  relay::audioFileOpened(path);
}

// A mono song opened for reading: its stereo copy (see resample.h), if any.
std::optional<std::wstring> stereoCopyOf(const wchar_t* name, DWORD access, DWORD disposition) {
  if (!monoToStereoEnabled()) return std::nullopt;
  auto song = songOpened(name, access, disposition);
  if (!song || !audio::mayBeMono(song->c_str())) return std::nullopt;
  return audio::stereoCopy(*song);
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
  if (auto copy = audio::stereoCopy(*local)) local = copy;
  return lowest(oCreateFileW)(local->c_str(), access, share | FILE_SHARE_READ, sa, OPEN_EXISTING, flags, nullptr);
}

// ParseOctane.dll of the game, opened for reading: the copy that points to the relay
// (see relay.h). Any other file, or the same file opened for writing, is left alone.
// The file is matched by its full path and by its final path (junctions, 8.3 names, the
// Steam library reached through a link), and the opening is caught in ntdll too, so that
// whatever opens it (CreateFile, the .NET runtime, the loader) gets the copy.
std::wstring g_parseOctane;       // full path, lowercase
std::wstring g_parseOctaneFinal;  // final path (GetFinalPathNameByHandle), lowercase, without the long-path prefix

constexpr wchar_t kParseOctaneName[] = L"parseoctane.dll";

// Could this name be ParseOctane.dll: its long name, or an 8.3 alias (PARSEO~1.DLL) that
// isGameParseOctane expands before comparing.
bool endsWithParseOctane(const wchar_t* name, size_t length) {
  const size_t n = wcslen(kParseOctaneName);
  if (length >= n && _wcsnicmp(name + length - n, kParseOctaneName, n) == 0) return true;
  if (length < 4 || _wcsnicmp(name + length - 4, L".dll", 4) != 0) return false;
  for (size_t i = length - 4; i > 0 && name[i - 1] != L'\\' && name[i - 1] != L'/'; --i) {
    if (name[i - 1] == L'~') return true;
  }
  return false;
}

bool hasTilde(const std::wstring& s) { return s.find(L'~') != std::wstring::npos; }

std::wstring stripLongPrefix(std::wstring path) {
  if (path.rfind(L"\\\\?\\unc\\", 0) == 0) return L"\\\\" + path.substr(8);
  if (path.rfind(L"\\\\?\\", 0) == 0 || path.rfind(L"\\??\\", 0) == 0) path.erase(0, 4);
  return path;
}

// Final path of an open file, lowercase, without \\?\ (empty on error).
std::wstring finalPath(HANDLE h) {
  wchar_t buffer[MAX_PATH * 2];
  const DWORD n = GetFinalPathNameByHandleW(h, buffer, MAX_PATH * 2, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
  if (n == 0 || n >= MAX_PATH * 2) return L"";
  return stripLongPrefix(lower(std::wstring(buffer, n)));
}

// Called under a ReentryGuard: is `path` (absolute, any case) the game's ParseOctane.dll?
bool isGameParseOctane(std::wstring path) {
  path = stripLongPrefix(lower(path));
  if (path == g_parseOctane || (!g_parseOctaneFinal.empty() && path == g_parseOctaneFinal)) return true;
  if (hasTilde(path)) {
    wchar_t full[MAX_PATH];
    const DWORD n = GetLongPathNameW(path.c_str(), full, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
      const std::wstring longPath = lower(std::wstring(full, n));
      if (longPath == g_parseOctane || longPath == g_parseOctaneFinal) return true;
    }
  }
  // Another spelling of the same file (a second junction or link to the game folder):
  // compare final paths.
  if (g_parseOctaneFinal.empty()) return false;
  HANDLE h = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                         OPEN_EXISTING, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  const bool same = finalPath(h) == g_parseOctaneFinal;
  CloseHandle(h);
  return same;
}

// What happened to the openings of a file named ParseOctane.dll, logged once per path and
// outcome (at most 20 lines): the log then says whether the game got the copy.
CRITICAL_SECTION g_parseOctaneLogLock;

void logParseOctane(const std::wstring& path, const wchar_t* outcome, DWORD access) {
  static std::set<std::wstring> seen;
  Lock guard(g_parseOctaneLogLock);
  if (seen.size() >= 20 || !seen.insert(path + L"|" + outcome).second) return;
  log(L"ParseOctane.dll opened (%ls, access 0x%lx): %ls", path.c_str(), access, outcome);
}

std::optional<std::wstring> parseOctaneRedirect(const wchar_t* name, DWORD access, DWORD disposition) {
  if (!name || ReentryGuard::active() || g_parseOctane.empty()) return std::nullopt;
  if (!endsWithParseOctane(name, wcslen(name))) return std::nullopt;
  ReentryGuard guard;
  wchar_t full[MAX_PATH];
  const DWORD n = GetFullPathNameW(name, MAX_PATH, full, nullptr);
  if (n == 0 || n >= MAX_PATH) return std::nullopt;
  const std::wstring path(full, n);
  if (!isGameParseOctane(path)) {
    logParseOctane(path, L"another file, left alone", access);
    return std::nullopt;
  }
  if ((access & kWriteRights) || disposition != OPEN_EXISTING) {
    logParseOctane(path, L"opened for writing, left alone", access);
    return std::nullopt;
  }
  auto copy = relay::parseOctaneCopy();
  logParseOctane(path, copy ? L"the relay's copy is used" : L"no copy (relay off), left alone", access);
  return copy;
}

// ntdll level: the name is an NT path (\??\C:\...), possibly relative to a directory handle.
// Returns the NT path of the copy when the opening must be redirected.
std::optional<std::wstring> ntParseOctaneRedirect(POBJECT_ATTRIBUTES attributes, ACCESS_MASK access,
                                                   ULONG disposition) {
  if (!attributes || !attributes->ObjectName || !attributes->ObjectName->Buffer || g_parseOctane.empty() ||
      ReentryGuard::active()) {
    return std::nullopt;
  }
  const UNICODE_STRING& name = *attributes->ObjectName;
  const size_t length = name.Length / sizeof(wchar_t);
  if (!endsWithParseOctane(name.Buffer, length)) return std::nullopt;
  ReentryGuard guard;
  std::wstring path(name.Buffer, length);
  if (attributes->RootDirectory) {
    const std::wstring root = finalPath(attributes->RootDirectory);
    if (root.empty()) return std::nullopt;
    path = root + (root.back() == L'\\' ? L"" : L"\\") + path;
  } else if (path.rfind(L"\\??\\", 0) != 0) {
    logParseOctane(path, L"not a drive path, left alone", access);
    return std::nullopt;
  }
  path = stripLongPrefix(path);
  if (!isGameParseOctane(path)) {
    logParseOctane(path, L"another file, left alone", access);
    return std::nullopt;
  }
  if ((access & kWriteRights) || disposition != FILE_OPEN) {
    logParseOctane(path, L"opened for writing, left alone", access);
    return std::nullopt;
  }
  auto copy = relay::parseOctaneCopy();
  logParseOctane(path, copy ? L"the relay's copy is used" : L"no copy (relay off), left alone", access);
  if (!copy) return std::nullopt;
  return L"\\??\\" + *copy;
}

// Diagnostics: which audio files the game opens, and how, at the lowest level (once per
// file, at most 40 lines), and the programs it starts (at most 20 lines). Says in the log
// whether the songs of a local folder reach the hooks above.
CRITICAL_SECTION g_diagLock;

bool isAudioName(const std::wstring& path) {
  for (const wchar_t* ext : {L".mp3", L".ogg", L".flac", L".wav", L".m4a", L".wma", L".aac"}) {
    const size_t n = wcslen(ext);
    if (path.size() > n && _wcsnicmp(path.c_str() + path.size() - n, ext, n) == 0) return true;
  }
  return false;
}

void logAudioOpening(const UNICODE_STRING* name, ACCESS_MASK access, ULONG disposition, const char* via) {
  if (!name || !name->Buffer || ReentryGuard::active()) return;
  ReentryGuard guard;
  const std::wstring path(name->Buffer, name->Length / sizeof(wchar_t));
  std::wstring song = path;
  if (!isAudioName(song)) {
    // An 8.3 alias (SONG~1.FLA): its long name. Relative names (RootDirectory) are skipped.
    if (path.rfind(L"\\??\\", 0) != 0 || path.find(L'~', path.find_last_of(L'\\')) == std::wstring::npos) return;
    song = longName(stripLongPrefix(path).c_str());
    if (!isAudioName(song)) return;
  }
  static std::set<std::wstring> seen;
  Lock lock(g_diagLock);
  if (seen.size() >= 40 || !seen.insert(path).second) return;
  if (song == path) {
    log(L"audio file opened by the game (%hs): %ls, access 0x%lx, disposition %lu", via, path.c_str(), access,
        disposition);
  } else {
    log(L"audio file opened by the game (%hs): %ls (%ls), access 0x%lx, disposition %lu", via, path.c_str(),
        song.c_str(), access, disposition);
  }
}

// Diagnostics: the songs whose short name the game asks for (at most 20 lines).
void logShortName(const wchar_t* name) {
  if (!name || ReentryGuard::active() || !isAudioName(name)) return;
  ReentryGuard guard;
  static int logged = 0;
  Lock lock(g_diagLock);
  if (logged < 20) {
    ++logged;
    log(L"the game asks for the short name of %ls", name);
  }
}

decltype(&CreateProcessW) oCreateProcessW[2];

template <int M>
BOOL WINAPI hCreateProcessW(LPCWSTR app, LPWSTR command, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta,
                            BOOL inherit, DWORD flags, LPVOID env, LPCWSTR dir, LPSTARTUPINFOW si,
                            LPPROCESS_INFORMATION pi) {
  // The mod's own tools (yt-dlp, ffmpeg) are not the game's.
  const bool ours = command && wcsstr(command, L"riffracer-reborn-tools");
  if (!ReentryGuard::active() && !ours) {
    ReentryGuard guard;
    static int logged = 0;
    Lock lock(g_diagLock);
    if (logged < 20) {
      ++logged;
      log(L"the game starts a program: %ls %ls", app ? app : L"", command ? command : L"");
    }
  }
  return oCreateProcessW[M](app, command, pa, ta, inherit, flags, env, dir, si, pi);
}

NTSTATUS NTAPI hNtCreateFile(PHANDLE handle, ACCESS_MASK access, POBJECT_ATTRIBUTES attributes, PIO_STATUS_BLOCK io,
                             PLARGE_INTEGER size, ULONG fileAttributes, ULONG share, ULONG disposition, ULONG options,
                             PVOID ea, ULONG eaLength) {
  if (attributes) logAudioOpening(attributes->ObjectName, access, disposition, "NtCreateFile");
  if (auto copy = ntParseOctaneRedirect(attributes, access, disposition)) {
    UNICODE_STRING name;
    name.Buffer = copy->data();
    name.Length = name.MaximumLength = static_cast<USHORT>(copy->size() * sizeof(wchar_t));
    OBJECT_ATTRIBUTES redirected = *attributes;
    redirected.RootDirectory = nullptr;
    redirected.ObjectName = &name;
    return oNtCreateFile(handle, access, &redirected, io, size, fileAttributes, share, disposition, options, ea,
                         eaLength);
  }
  return oNtCreateFile(handle, access, attributes, io, size, fileAttributes, share, disposition, options, ea, eaLength);
}

NTSTATUS NTAPI hNtOpenFile(PHANDLE handle, ACCESS_MASK access, POBJECT_ATTRIBUTES attributes, PIO_STATUS_BLOCK io,
                           ULONG share, ULONG options) {
  if (attributes) logAudioOpening(attributes->ObjectName, access, FILE_OPEN, "NtOpenFile");
  if (auto copy = ntParseOctaneRedirect(attributes, access, FILE_OPEN)) {
    UNICODE_STRING name;
    name.Buffer = copy->data();
    name.Length = name.MaximumLength = static_cast<USHORT>(copy->size() * sizeof(wchar_t));
    OBJECT_ATTRIBUTES redirected = *attributes;
    redirected.RootDirectory = nullptr;
    redirected.ObjectName = &name;
    return oNtOpenFile(handle, access, &redirected, io, share, options);
  }
  return oNtOpenFile(handle, access, attributes, io, share, options);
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
    if (auto copy = stereoCopyOf(name, access, disposition)) {
      // The lowest original: through kernelbase's hook, the copy would be noted as the song.
      return lowest(oCreateFileW)(copy->c_str(), access, share, sa, disposition, flags, templ);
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
    if (auto copy = stereoCopyOf(wide.c_str(), access, disposition)) {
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
  if (!virtualPath(name)) {
    logShortName(name);
    return oGetShortPathNameW[M](name, out, outLength);
  }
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
  InitializeCriticalSection(&g_parseOctaneLogLock);
  InitializeCriticalSection(&g_diagLock);
  wchar_t exe[MAX_PATH];
  const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
  if (n > 0 && n < MAX_PATH) {
    std::wstring dir(exe, n);
    g_parseOctane = lower(dir.substr(0, dir.find_last_of(L"\\/") + 1) + L"ParseOctane.dll");
    HANDLE h = CreateFileW(g_parseOctane.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
      g_parseOctaneFinal = finalPath(h);
      CloseHandle(h);
    }
  }
  // Too late to redirect anything already loaded: said in the log.
  for (const wchar_t* module : {L"clr.dll", L"mscorwks.dll", L"ParseOctane.dll"}) {
    if (GetModuleHandleW(module)) log(L"%ls was already loaded when the mod started", module);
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
  ok &= HOOK(CreateProcessW);
  ok &= hookIn(L"ntdll", "NtCreateFile", &hNtCreateFile, &oNtCreateFile);
  ok &= hookIn(L"ntdll", "NtOpenFile", &hNtOpenFile, &oNtOpenFile);
  if (!ok) return false;

  if (MH_EnableHook(MH_ALL_HOOKS) != MH_OK) {
    log(L"cannot enable the hooks");
    return false;
  }
  return true;
}

}  // namespace mod::hooks

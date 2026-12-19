#include "relay.h"

#include <winsock2.h>

#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#include "common.h"
#include "http.h"
#include "http_server.h"
#include "json.h"
#include "network_config.h"
#include "parse_octane.h"
#include "parse_store.h"
#include "track_hash.h"

namespace mod::relay {

namespace {

constexpr size_t kMaxBody = 64 * 1024 * 1024;  // tracks and ghosts uploaded by the game
// Offline class files (all the tracks, scores... of a class in one file): read and written
// with the same limit, so that whatever is saved can be loaded again.
constexpr size_t kMaxClassFile = 512 * 1024 * 1024;
constexpr unsigned kUpstreamTimeoutMs = 30 * 1000;

HANDLE g_ready = nullptr;      // set once the server is chosen and the copy ready, or the relay is off
// Written before g_ready is set, read after.
std::wstring g_copy;
unsigned g_port = 0;
int g_choice = -2;             // index in config().network.servers, -1 offline, -2 relay off
std::wstring g_upstream;       // server the requests go to (g_choice >= 0)
std::vector<std::string> g_probeText;  // per server: what the probe at launch found
// The game's ParseOctane.dll already loaded when the mod starts: its address slot, patched in
// memory (see patchLoadedModule). Set in start(), before the relay thread exists.
char* g_slot = nullptr;
std::string g_originalUrl;     // address that was in that slot
constexpr int kPassThrough = -3;  // g_choice: no server and no offline server, the slot's address

// --- Choice of the server ------------------------------------------------------------

constexpr DWORD kProbeTimeoutMs = 3000;

struct ProbeJob {
  std::wstring url;
  network::ProbeResult result;
  volatile LONG done = 0;
};

DWORD WINAPI probeThread(void* param) {
  ReentryGuard guard;
  auto* job = static_cast<ProbeJob*>(param);
  http::Request request;
  request.url = job->url + L"/classes/Version";
  http::Exchange e = http::exchange(request, job->result.body, kProbeTimeoutMs);
  job->result.sent = e.sent;
  job->result.status = e.status;
  // The job is freed by whoever finishes last: here when the relay stopped waiting.
  if (InterlockedExchange(&job->done, 1) == 2) delete job;
  return 0;
}

// Probes every server in parallel (3 s at most in total) and returns the choice.
int chooseServer() {
  const network::NetworkSettings& n = config().network;
  std::vector<ProbeJob*> jobs;
  std::vector<HANDLE> threads;
  if (!n.offlineOnly) {
    for (const std::wstring& server : n.servers) {
      auto* job = new ProbeJob;
      job->url = server;
      HANDLE t = CreateThread(nullptr, 0, probeThread, job, 0, nullptr);
      if (!t) {
        delete job;
        continue;
      }
      jobs.push_back(job);
      threads.push_back(t);
    }
  }
  const DWORD deadline = GetTickCount() + kProbeTimeoutMs + 500;
  for (HANDLE t : threads) {
    const DWORD now = GetTickCount();
    WaitForSingleObject(t, now < deadline ? deadline - now : 0);
    CloseHandle(t);
  }
  std::vector<network::ProbeResult> results;
  size_t next = 0;
  for (size_t i = 0; i < n.servers.size(); ++i) {
    network::ProbeResult r;
    std::string text = "not probed";
    if (next < jobs.size() && jobs[next]->url == n.servers[i]) {
      ProbeJob* job = jobs[next++];
      if (InterlockedCompareExchange(&job->done, 2, 0) == 0) {
        text = "no answer within 3 s";  // still running: the probe thread frees the job
      } else {
        r = job->result;
        text = network::answered(r) ? "answered"
               : !r.sent            ? "unreachable"
               : r.status != 200    ? "HTTP " + std::to_string(r.status)
                                    : "not a Riff Racer server";
        delete job;
      }
    }
    log(L"server %ls: %hs", n.servers[i].c_str(), text.c_str());
    g_probeText.push_back(text);
    results.push_back(r);
  }
  return network::chooseServer(n, results);
}

std::wstring gameDir() {
  wchar_t exe[MAX_PATH];
  DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
  std::wstring dir(exe, n);
  return dir.substr(0, dir.find_last_of(L"\\/") + 1);
}

bool exists(const std::wstring& path) {
  DWORD a = GetFileAttributesW(path.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool readFile(const std::wstring& path, std::string& out, size_t limit = kMaxBody) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0,
                         nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  LARGE_INTEGER size;
  bool ok = GetFileSizeEx(f, &size) && size.QuadPart <= static_cast<LONGLONG>(limit);
  if (ok) {
    out.resize(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    ok = out.empty() || (ReadFile(f, &out[0], static_cast<DWORD>(out.size()), &read, nullptr) && read == out.size());
  }
  CloseHandle(f);
  return ok;
}

// Written to a temporary file, then moved into place: a reader never sees half a file.
bool writeFile(const std::wstring& path, const std::string& data) {
  const std::wstring tmp = path + L".tmp";
  HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  DWORD written = 0;
  bool ok = WriteFile(f, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) && written == data.size();
  CloseHandle(f);
  ok = ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
  if (!ok) DeleteFileW(tmp.c_str());
  return ok;
}

std::string sha256Hex(const std::string& data) {
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  BCRYPT_HASH_HANDLE hash = nullptr;
  unsigned char digest[32];
  std::string hex;
  if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
      BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) == 0 &&
      BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())), static_cast<ULONG>(data.size()),
                     0) == 0 &&
      BCryptFinishHash(hash, digest, sizeof digest, 0) == 0) {
    char buffer[3];
    for (unsigned char b : digest) {
      snprintf(buffer, sizeof buffer, "%02x", b);
      hex += buffer;
    }
  }
  if (hash) BCryptDestroyHash(hash);
  if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
  return hex;
}

// %LOCALAPPDATA%\RiffRacerReborn\ (created), with a trailing backslash.
std::wstring dataDir() {
  wchar_t buffer[MAX_PATH];
  DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
  std::wstring dir = (n > 0 && n < MAX_PATH) ? std::wstring(buffer, n) : gameDir();
  if (dir.back() != L'\\') dir += L'\\';
  dir += L"RiffRacerReborn\\";
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir;
}

// Copy of the game's ParseOctane.dll pointing to the relay. Empty when the game must keep its own.
std::wstring prepareCopy(const std::wstring& original, unsigned port) {
  std::string dll;
  if (!readFile(original, dll)) {
    log(L"relay off: cannot read %ls", original.c_str());
    return L"";
  }
  const std::string url = "http://127.0.0.1:" + std::to_string(port);
  if (!parseoctane::patch(dll, url)) {
    log(L"relay off: server address not found in ParseOctane.dll (unknown version)");
    return L"";
  }
  const std::string hash = sha256Hex(dll);
  if (hash.empty()) return L"";
  // Same file name as the original, in a folder of its own: the runtime may compare names.
  const std::wstring folder = dataDir() + L"ParseOctane-" + fromUtf8(hash.substr(0, 16)) + L"\\";
  CreateDirectoryW(folder.c_str(), nullptr);
  const std::wstring copy = folder + L"ParseOctane.dll";
  if (!exists(copy) && !writeFile(copy, dll)) {
    log(L"relay off: cannot write %ls", copy.c_str());
    return L"";
  }
  // Same dates as the original: the runtime may compare them with what it found while probing.
  WIN32_FILE_ATTRIBUTE_DATA info;
  if (GetFileAttributesExW(original.c_str(), GetFileExInfoStandard, &info)) {
    HANDLE f = CreateFileW(copy.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
      SetFileTime(f, &info.ftCreationTime, &info.ftLastAccessTime, &info.ftLastWriteTime);
      CloseHandle(f);
    }
  }
  return copy;
}

// --- ParseOctane.dll already loaded ----------------------------------------------------
// Some setups load ParseOctane.dll before the mod: opening the file again is then too late.
// The address is replaced in the loaded image instead, before the game's code reads it.

bool writeSlot(const std::string& url) {
  std::string slot = url;
  slot.resize(parseoctane::kMaxUrlLength + 1, '\0');
  DWORD old = 0;
  if (!VirtualProtect(g_slot, slot.size(), PAGE_READWRITE, &old)) return false;
  memcpy(g_slot, slot.data(), slot.size());
  VirtualProtect(g_slot, slot.size(), old, &old);
  return true;
}

// Readable bytes of a loaded module (zeros where a page cannot be read).
std::string moduleBytes(HMODULE module) {
  auto* base = reinterpret_cast<unsigned char*>(module);
  auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE) return "";
  auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
  if (nt->Signature != IMAGE_NT_SIGNATURE) return "";
  const size_t size = nt->OptionalHeader.SizeOfImage;
  std::string bytes(size, '\0');
  for (size_t at = 0; at < size;) {
    MEMORY_BASIC_INFORMATION info;
    if (!VirtualQuery(base + at, &info, sizeof info)) break;
    const size_t end = std::min(size, static_cast<size_t>(static_cast<unsigned char*>(info.BaseAddress) - base) +
                                          static_cast<size_t>(info.RegionSize));
    const DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                           PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    if (info.State == MEM_COMMIT && (info.Protect & readable) && !(info.Protect & PAGE_GUARD)) {
      memcpy(&bytes[at], base + at, end - at);
    }
    at = end;
  }
  return bytes;
}

// Called by start() (DllMain), before the game's code runs.
void patchLoadedModule() {
  const network::NetworkSettings& n = config().network;
  HMODULE module = GetModuleHandleW(L"ParseOctane.dll");
  if (!module || !n.enabled || exists(gameDir() + L"ReRiff.ClientConfig.dll")) return;
  wchar_t path[MAX_PATH];
  const DWORD length = GetModuleFileNameW(module, path, MAX_PATH);
  if (length == 0 || length >= MAX_PATH || lower(std::wstring(path, length)) != lower(gameDir() + L"ParseOctane.dll")) {
    return;
  }
  std::string image = moduleBytes(module);
  const auto offset = parseoctane::findSlot(image);
  if (!offset) {
    log(L"ParseOctane.dll already loaded, its server address not found in memory (unknown version)");
    return;
  }
  g_originalUrl = parseoctane::readUrl(image);
  g_slot = reinterpret_cast<char*>(module) + *offset;
  const std::string url = "http://127.0.0.1:" + std::to_string(n.port);
  if (!writeSlot(url)) {
    g_slot = nullptr;
    log(L"ParseOctane.dll already loaded, its memory cannot be changed (error %lu)", GetLastError());
    return;
  }
  log(L"ParseOctane.dll already loaded: its server address (%hs) replaced in memory by %hs", g_originalUrl.c_str(),
      url.c_str());
}

// --- Forwarding ----------------------------------------------------------------------

void reply(SOCKET s, unsigned status, const std::string& type, const std::string& body) {
  std::string head = "HTTP/1.1 " + std::to_string(status) + (status < 400 ? " OK" : " Error") + "\r\n";
  if (!type.empty()) head += "Content-Type: " + type + "\r\n";
  head += "Content-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n";
  httpd::sendAll(s, head + body);
}

// GET /_file?u=<URL>: a file of the server (track analysis, ghost), fetched for the game.
void fileRoute(SOCKET s, const httpd::Request& r) {
  const DWORD started = GetTickCount();
  const std::string url = httpd::queryParam(r.query, "u");
  if (r.method != "GET" || (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0)) {
    reply(s, 404, "application/json; charset=utf-8", "{\"code\":101,\"error\":\"File not found.\"}");
    return;
  }
  http::Request up;
  up.url = fromUtf8(url);
  std::string body;
  http::Exchange e = http::exchange(up, body, kUpstreamTimeoutMs);
  if (e.sent) {
    reply(s, e.status, e.contentType.empty() ? "application/octet-stream" : e.contentType, body);
  } else {
    reply(s, 502, "application/json; charset=utf-8", "{\"code\":100,\"error\":\"File unreachable.\"}");
  }
  log(L"relay: file -> %u (%lu ms, %u bytes)", e.sent ? e.status : 502, GetTickCount() - started,
      static_cast<unsigned>(body.size()));
}

// `lookupSha`: the response is the lookup of an untagged song (see track_hash.h).
void forward(SOCKET s, const httpd::Request& r, const std::string& lookupSha) {
  if (r.path == "/_file") return fileRoute(s, r);
  const DWORD started = GetTickCount();
  http::Request up;
  up.method = fromUtf8(r.method);
  up.url = g_upstream + fromUtf8(r.path) + (r.query.empty() ? L"" : L"?" + fromUtf8(r.query));
  up.body = r.body;
  for (const auto& [name, value] : r.headers) {
    if (name == "content-type" || name.rfind("x-parse-", 0) == 0) {
      up.headers += fromUtf8(name) + L": " + fromUtf8(value) + L"\r\n";
    }
  }
  std::string body;
  http::Exchange e = http::exchange(up, body, kUpstreamTimeoutMs);
  if (e.sent) {
    if (e.contentType.find("json") != std::string::npos) {
      if (e.status == 200 && !lookupSha.empty()) body = trackhash::filterLookup(body, lookupSha);
      body = network::rewriteFileUrls(body, g_port);
    }
    reply(s, e.status, e.contentType, body);
  } else {
    reply(s, 502, "application/json; charset=utf-8",
          "{\"code\":100,\"error\":\"Server unreachable through the Riff Racer Reborn relay.\"}");
  }
  log(L"relay: %hs %hs -> %u (%lu ms)%hs%hs", r.method.c_str(), r.path.c_str(), e.sent ? e.status : 502,
      GetTickCount() - started, e.sent ? "" : " ", e.sent ? "" : e.error.c_str());
}

// Offline server (g_choice == -1): created once the choice is made, one request at a time.
parse::Store* g_offline = nullptr;
CRITICAL_SECTION g_offlineLock;

parse::Store* makeOfflineStore(unsigned port) {
  const std::wstring dir = dataDir() + L"offline\\";
  CreateDirectoryW(dir.c_str(), nullptr);
  CreateDirectoryW((dir + L"files").c_str(), nullptr);
  parse::FileAccess files;
  files.read = [](const std::string& path) -> std::optional<std::string> {
    std::string data;
    if (!readFile(fromUtf8(path), data, kMaxClassFile)) return std::nullopt;
    return data;
  };
  files.write = [](const std::string& path, const std::string& data) {
    return data.size() <= kMaxClassFile && writeFile(fromUtf8(path), data);
  };
  files.exists = [](const std::string& path) { return exists(fromUtf8(path)); };
  files.rename = [](const std::string& from, const std::string& to) {
    return MoveFileExW(fromUtf8(from).c_str(), fromUtf8(to).c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
  };
  // Passwords of the game's accounts (generated from the Steam id), salted.
  auto hash = [](const std::string& password, const std::string& salt) { return sha256Hex(salt + password); };
  InitializeCriticalSection(&g_offlineLock);
  return new parse::Store(toUtf8(dir), "http://127.0.0.1:" + std::to_string(port), files, hash);
}

int64_t nowMs() {
  FILETIME ft;
  GetSystemTimeAsFileTime(&ft);
  const int64_t ticks = (static_cast<int64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
  return ticks / 10000 - 11644473600000LL;
}

void offline(SOCKET s, const httpd::Request& r, const std::string& lookupSha) {
  parse::HttpRequest request{r.method, r.path, r.query, r.body, ""};
  auto token = r.headers.find("x-parse-session-token");
  if (token != r.headers.end()) request.sessionToken = token->second;
  parse::HttpResponse response;
  {
    Lock lock(g_offlineLock);
    response = g_offline->handle(request, nowMs());
  }
  if (response.status == 200 && !lookupSha.empty()) response.body = trackhash::filterLookup(response.body, lookupSha);
  reply(s, response.status, response.contentType, response.body);
  log(L"relay (offline): %hs %hs -> %u", r.method.c_str(), r.path.c_str(), response.status);
}

// Last audio file opened by the game, for the AudioSha256 of tracks (see track_hash.h).
SRWLOCK g_audioLock = SRWLOCK_INIT;  // usable before start(): the hooks may come first
struct AudioLock {
  AudioLock() { AcquireSRWLockExclusive(&g_audioLock); }
  ~AudioLock() { ReleaseSRWLockExclusive(&g_audioLock); }
};
std::wstring g_audioPath;
ULONGLONG g_audioOpenedAt = 0;
struct HashCache {
  std::wstring path;
  ULONGLONG size = 0;
  ULONGLONG written = 0;
  std::string sha;
} g_audioHash;

// SHA-256 of the audio file opened in the last 10 minutes, empty when none. Computed once per
// file version (path, size, write time): the game opens the same song again and again.
std::string recentAudioHash() {
  std::wstring path;
  {
    AudioLock lock;
    if (g_audioPath.empty() || GetTickCount64() - g_audioOpenedAt > 10 * 60 * 1000) return "";
    path = g_audioPath;
  }
  WIN32_FILE_ATTRIBUTE_DATA data;
  if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return "";
  const ULONGLONG size = (static_cast<ULONGLONG>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
  const ULONGLONG written =
      (static_cast<ULONGLONG>(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
  {
    AudioLock lock;
    if (g_audioHash.path == path && g_audioHash.size == size && g_audioHash.written == written) return g_audioHash.sha;
  }
  const std::string sha = sha256File(path);
  if (sha.empty()) return "";
  AudioLock lock;
  g_audioHash = {path, size, written, sha};
  return sha;
}

// Web pages can send requests to 127.0.0.1 too. The game's requests carry no Origin header and
// name this PC in Host; a page's carry an Origin, and a DNS-rebinding page's Host is its own
// domain. Such requests could otherwise change the offline scores or fetch URLs (/_file).
bool fromTheGame(const httpd::Request& r) {
  if (r.headers.count("origin")) return false;
  auto host = r.headers.find("host");
  if (host == r.headers.end()) return true;  // HTTP/1.0 clients
  std::string h;
  for (char c : host->second) h += static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
  const size_t colon = h.rfind(':');
  if (colon != std::string::npos && h.find(']', colon) == std::string::npos) h.erase(colon);
  return h == "127.0.0.1" || h == "localhost" || h == "[::1]";
}

DWORD WINAPI clientThread(void* param) {
  ReentryGuard guard;
  SOCKET s = static_cast<SOCKET>(reinterpret_cast<UINT_PTR>(param));
  DWORD timeout = 60 * 1000;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout);
  httpd::Request r;
  if (httpd::readRequest(s, r, kMaxBody) && !r.path.empty() && r.path[0] == '/') {
    if (!fromTheGame(r)) {
      reply(s, 403, "application/json; charset=utf-8", "{\"code\":119,\"error\":\"Forbidden.\"}");
      log(L"relay: request refused (sent by a web page)");
      shutdown(s, SD_SEND);
      closesocket(s);
      return 0;
    }
    if (WaitForSingleObject(g_ready, kProbeTimeoutMs + 1000) != WAIT_OBJECT_0) {
      // Still choosing the server: the routing state is not published yet.
      reply(s, 503, "application/json; charset=utf-8", "{\"code\":100,\"error\":\"Relay starting, try again.\"}");
      shutdown(s, SD_SEND);
      closesocket(s);
      return 0;
    }
    bool hashed = false;
    const std::string lookupSha = trackhash::applyToRequest(r.method, r.path, r.query, r.body, [&]() {
      const std::string sha = recentAudioHash();
      hashed = !sha.empty();
      return sha;
    });
    if (hashed) {
      log(L"relay: AudioSha256 of the song %hs %hs %hs", lookupSha.empty() ? "added to" : "used to filter",
          r.method.c_str(), r.path.c_str());
    }
    if (g_choice >= 0 || g_choice == kPassThrough) {
      forward(s, r, lookupSha);
    } else if (g_choice == -1 && g_offline) {
      offline(s, r, lookupSha);
    } else {
      reply(s, 503, "application/json; charset=utf-8", "{\"code\":100,\"error\":\"No server available.\"}");
    }
  }
  shutdown(s, SD_SEND);
  closesocket(s);
  return 0;
}

// The relay cannot run: the game keeps its own address, except with "always play offline",
// where it gets an address nobody answers, so that it cannot reach a server the player chose
// not to use (the game then plays without any server).
void giveSlotBack() {
  if (config().network.offlineOnly) {
    writeSlot("http://127.0.0.1:9");
    log(L"relay unavailable and offline play only: ParseOctane.dll in memory points to no server");
  } else {
    writeSlot(g_originalUrl);
  }
  g_slot = nullptr;
}

DWORD WINAPI acceptThread(void* listener) {
  httpd::acceptLoop(static_cast<SOCKET>(reinterpret_cast<UINT_PTR>(listener)), clientThread);
  return 0;
}

DWORD WINAPI relayThread(void*) {
  ReentryGuard guard;
  const network::NetworkSettings& n = config().network;
  const std::wstring original = gameDir() + L"ParseOctane.dll";
  SOCKET listener = INVALID_SOCKET;
  WSADATA wsa;
  if (!n.enabled) {
    log(L"relay off ([network] enabled=0): the game uses the server written in its ParseOctane.dll");
  } else if (!exists(original)) {
    log(L"relay off: no ParseOctane.dll next to the game");
  } else if (exists(gameDir() + L"ReRiff.ClientConfig.dll")) {
    log(L"relay off: ReRiff is installed and chooses the server itself");
  } else if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
    log(L"relay off: Winsock cannot start");
  } else {
    unsigned chosen = 0;
    listener = httpd::listenLoopback(n.port, chosen);
    if (listener == INVALID_SOCKET) {
      log(L"relay off: ports %u to %u are taken", n.port, n.port + 9);
    }
    g_port = chosen;
    if (g_slot && listener != INVALID_SOCKET && chosen != n.port) {
      writeSlot("http://127.0.0.1:" + std::to_string(chosen));
      log(L"port %u taken: ParseOctane.dll in memory points to port %u", n.port, chosen);
    }
  }
  if (g_slot && listener == INVALID_SOCKET) giveSlotBack();  // nobody listens
  // Requests of the game wait for the choice (see clientThread): accept them already.
  if (listener != INVALID_SOCKET) {
    HANDLE t = CreateThread(nullptr, 0, acceptThread, reinterpret_cast<void*>(static_cast<UINT_PTR>(listener)), 0,
                            nullptr);
    if (t) CloseHandle(t);
    g_choice = chooseServer();
    if (g_choice >= 0) g_upstream = n.servers[static_cast<size_t>(g_choice)];
    if (g_choice != -2) g_copy = prepareCopy(original, g_port);
    if (g_slot && g_choice == -2 && g_originalUrl != "http://127.0.0.1:" + std::to_string(g_port)) {
      // The address in memory already points here: the requests go where they went before.
      g_choice = kPassThrough;
      g_upstream = fromUtf8(g_originalUrl);
      log(L"no server answers and the offline server is off: requests go to the address of ParseOctane.dll (%hs)",
          g_originalUrl.c_str());
    } else if (g_copy.empty() && (!g_slot || g_choice == -2)) {
      g_choice = -2;
      if (g_port) log(L"relay off: no server answers and the offline server is off ([network] offline=0)");
    } else if (g_choice >= 0) {
      log(L"ParseOctane.dll redirected to the relay (http://127.0.0.1:%u), server: %ls", g_port, g_upstream.c_str());
    } else {
      g_offline = makeOfflineStore(g_port);
      log(L"ParseOctane.dll redirected to the relay (http://127.0.0.1:%u), offline server", g_port);
    }
  }
  SetEvent(g_ready);
  return 0;
}

}  // namespace

void audioFileOpened(const std::wstring& path) {
  AudioLock lock;
  g_audioPath = path;
  g_audioOpenedAt = GetTickCount64();
}

void start() {
  g_ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  patchLoadedModule();
  HANDLE thread = CreateThread(nullptr, 0, relayThread, nullptr, 0, nullptr);
  if (thread) {
    CloseHandle(thread);
  } else {
    if (g_slot) giveSlotBack();  // no relay
    SetEvent(g_ready);
  }
}

std::optional<std::wstring> parseOctaneCopy() {
  if (!g_ready || WaitForSingleObject(g_ready, 5000) != WAIT_OBJECT_0 || g_copy.empty()) return std::nullopt;
  return g_copy;
}

unsigned port() {
  if (!g_ready || WaitForSingleObject(g_ready, 0) != WAIT_OBJECT_0) return 0;
  return g_copy.empty() && !g_slot ? 0 : g_port;
}

std::string stateJson() {
  const bool ready = g_ready && WaitForSingleObject(g_ready, 0) == WAIT_OBJECT_0;
  const network::NetworkSettings& n = config().network;
  std::string probes = "[";
  for (size_t i = 0; ready && i < g_probeText.size() && i < n.servers.size(); ++i) {
    probes += std::string(i ? "," : "") + "{\"server\":" + json::quote(toUtf8(n.servers[i])) +
              ",\"result\":" + json::quote(g_probeText[i]) + "}";
  }
  probes += "]";
  const char* mode = !ready                                ? "starting"
                     : g_choice >= 0                         ? "server"
                     : g_choice == -1 && (g_offline || g_slot) ? "offline"
                                                             : "off";
  return std::string("{\"mode\":\"") + mode + "\",\"active\":" + json::quote(ready ? toUtf8(g_upstream) : "") +
         ",\"probes\":" + probes + "}";
}

}  // namespace mod::relay

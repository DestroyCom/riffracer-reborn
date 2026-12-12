#include "relay.h"

#include <winsock2.h>

#include <windows.h>
#include <bcrypt.h>

#include <cstdio>

#include "common.h"
#include "http.h"
#include "http_server.h"
#include "network_config.h"
#include "parse_octane.h"

namespace mod::relay {

namespace {

constexpr size_t kMaxBody = 64 * 1024 * 1024;  // tracks and ghosts uploaded by the game
constexpr unsigned kUpstreamTimeoutMs = 30 * 1000;

HANDLE g_ready = nullptr;      // set once the copy is ready, or the relay is off
std::wstring g_copy;           // written before g_ready is set, read after
unsigned g_port = 0;
std::wstring g_upstream;       // server the requests go to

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

bool readFile(const std::wstring& path, std::string& out) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0,
                         nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  LARGE_INTEGER size;
  bool ok = GetFileSizeEx(f, &size) && size.QuadPart < 64 * 1024 * 1024;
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
  const std::wstring copy = dataDir() + L"ParseOctane-" + fromUtf8(hash.substr(0, 16)) + L".dll";
  if (!exists(copy) && !writeFile(copy, dll)) {
    log(L"relay off: cannot write %ls", copy.c_str());
    return L"";
  }
  return copy;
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

void forward(SOCKET s, const httpd::Request& r) {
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
    if (e.contentType.find("json") != std::string::npos) body = network::rewriteFileUrls(body, g_port);
    reply(s, e.status, e.contentType, body);
  } else {
    reply(s, 502, "application/json; charset=utf-8",
          "{\"code\":100,\"error\":\"Server unreachable through the Riff Racer Reborn relay.\"}");
  }
  log(L"relay: %hs %hs -> %u (%lu ms)%hs%hs", r.method.c_str(), r.path.c_str(), e.sent ? e.status : 502,
      GetTickCount() - started, e.sent ? "" : " ", e.sent ? "" : e.error.c_str());
}

DWORD WINAPI clientThread(void* param) {
  ReentryGuard guard;
  SOCKET s = static_cast<SOCKET>(reinterpret_cast<UINT_PTR>(param));
  DWORD timeout = 60 * 1000;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout);
  httpd::Request r;
  if (httpd::readRequest(s, r, kMaxBody) && !r.path.empty() && r.path[0] == '/') forward(s, r);
  shutdown(s, SD_SEND);
  closesocket(s);
  return 0;
}

DWORD WINAPI relayThread(void*) {
  ReentryGuard guard;
  const std::wstring original = gameDir() + L"ParseOctane.dll";
  SOCKET listener = INVALID_SOCKET;
  WSADATA wsa;
  if (!config().networkEnabled) {
    log(L"relay off ([network] enabled=0): the game uses the server written in its ParseOctane.dll");
  } else if (!exists(original)) {
    log(L"relay off: no ParseOctane.dll next to the game");
  } else if (exists(gameDir() + L"ReRiff.ClientConfig.dll")) {
    log(L"relay off: ReRiff is installed and chooses the server itself");
  } else if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
    log(L"relay off: Winsock cannot start");
  } else {
    unsigned chosen = 0;
    listener = httpd::listenLoopback(config().relayPort, chosen);
    if (listener == INVALID_SOCKET) {
      log(L"relay off: ports %u to %u are taken", config().relayPort, config().relayPort + 9);
    } else {
      g_port = chosen;
      g_upstream = config().servers.front();
      g_copy = prepareCopy(original, chosen);
      if (g_copy.empty()) {
        closesocket(listener);
        listener = INVALID_SOCKET;
        g_port = 0;
      } else {
        log(L"ParseOctane.dll redirected to the relay (http://127.0.0.1:%u), server: %ls", chosen,
            g_upstream.c_str());
      }
    }
  }
  SetEvent(g_ready);
  if (listener != INVALID_SOCKET) httpd::acceptLoop(listener, clientThread);
  return 0;
}

}  // namespace

void start() {
  g_ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  HANDLE thread = CreateThread(nullptr, 0, relayThread, nullptr, 0, nullptr);
  if (thread) {
    CloseHandle(thread);
  } else {
    SetEvent(g_ready);
  }
}

std::optional<std::wstring> parseOctaneCopy() {
  if (!g_ready || WaitForSingleObject(g_ready, 5000) != WAIT_OBJECT_0 || g_copy.empty()) return std::nullopt;
  return g_copy;
}

unsigned port() {
  if (!g_ready || WaitForSingleObject(g_ready, 0) != WAIT_OBJECT_0) return 0;
  return g_port;
}

}  // namespace mod::relay

// Settings page: a small HTTP server on 127.0.0.1, one thread per connection.
//
// Only this PC can connect. Other web sites open in the browser cannot use it either:
// the Host header must name 127.0.0.1 or localhost (DNS rebinding), and every /api/ request,
// reading or changing, carries an X-Riff-Reborn header, which a page of another origin cannot
// send without a CORS preflight that this server never accepts, nor add to a link or a
// navigation (GET /api/state returns the passwords; GET /api/youtube/results starts work).
//
// Routes (JSON unless noted):
//   GET  /                     the page (HTML)
//   GET  /api/state            settings, tools
//   POST /api/sources          Jellyfin and server settings, saved
//   POST /api/test             Jellyfin and server settings, tested (not saved)
//   POST /api/youtube          {enabled, searches, playlists}, saved
//   POST /api/youtube/search   {query}: words or a video address saved as a search, a playlist
//                              address added to the playlists; fetched in the background
//   GET  /api/youtube/results?key=s/q/<query>|p/<url>
//   POST /api/tools/install, /api/tools/update

#include <winsock2.h>
#include <ws2tcpip.h>

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include <cctype>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "common.h"
#include "json.h"
#include "sources.h"
#include "vfs.h"
#include "web.h"
#include "youtube_tools.h"

namespace mod::web {

extern const char* const kPage;  // web_page.cpp

namespace {

constexpr DWORD kReopenMs = 15 * 1000;
constexpr size_t kMaxHeader = 16 * 1024;
constexpr size_t kMaxBody = 1024 * 1024;

SRWLOCK g_lock = SRWLOCK_INIT;
unsigned g_port = 0;  // listening port, 0 until listening
bool g_opened = false;
DWORD g_openedAt = 0;
// Tools installation or update started from the page.
bool g_toolsBusy = false;
std::string g_toolsMessage;  // last failure, empty otherwise
std::wstring g_toolsVersion;
bool g_versionKnown = false;

class Locked {
 public:
  Locked() { AcquireSRWLockExclusive(&g_lock); }
  ~Locked() { ReleaseSRWLockExclusive(&g_lock); }
  Locked(const Locked&) = delete;
  Locked& operator=(const Locked&) = delete;
};

// Held by each settings change from reading the current settings to saving them, so that
// two changes sent at once cannot write back each other's old values.
SRWLOCK g_updateLock = SRWLOCK_INIT;

class UpdateLocked {
 public:
  UpdateLocked() { AcquireSRWLockExclusive(&g_updateLock); }
  ~UpdateLocked() { ReleaseSRWLockExclusive(&g_updateLock); }
  UpdateLocked(const UpdateLocked&) = delete;
  UpdateLocked& operator=(const UpdateLocked&) = delete;
};

unsigned port() {
  Locked lock;
  return g_port;
}

// --- HTTP -------------------------------------------------------------------------

struct Request {
  std::string method;
  std::string path;
  std::string query;
  std::map<std::string, std::string> headers;  // names in lowercase
  std::string body;
};

std::string lowerAscii(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

std::string trimAscii(const std::string& s) {
  size_t a = s.find_first_not_of(" \t");
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t");
  return s.substr(a, b - a + 1);
}

bool readRequest(SOCKET s, Request& r) {
  std::string data;
  char buffer[4096];
  size_t end;
  while ((end = data.find("\r\n\r\n")) == std::string::npos) {
    if (data.size() > kMaxHeader) return false;
    int n = recv(s, buffer, sizeof buffer, 0);
    if (n <= 0) return false;
    data.append(buffer, static_cast<size_t>(n));
  }
  size_t lineEnd = data.find("\r\n");
  const std::string first = data.substr(0, lineEnd);
  size_t sp1 = first.find(' '), sp2 = first.rfind(' ');
  if (sp1 == std::string::npos || sp2 == sp1) return false;
  r.method = first.substr(0, sp1);
  std::string target = first.substr(sp1 + 1, sp2 - sp1 - 1);
  size_t q = target.find('?');
  r.path = target.substr(0, q);
  if (q != std::string::npos) r.query = target.substr(q + 1);

  size_t at = lineEnd + 2;
  while (at < end) {
    size_t next = data.find("\r\n", at);
    const std::string line = data.substr(at, next - at);
    at = next + 2;
    size_t colon = line.find(':');
    if (colon == std::string::npos) continue;
    r.headers[lowerAscii(trimAscii(line.substr(0, colon)))] = trimAscii(line.substr(colon + 1));
  }

  size_t length = 0;
  auto cl = r.headers.find("content-length");
  if (cl != r.headers.end()) length = strtoul(cl->second.c_str(), nullptr, 10);
  if (length > kMaxBody) return false;
  r.body = data.substr(end + 4);
  while (r.body.size() < length) {
    int n = recv(s, buffer, sizeof buffer, 0);
    if (n <= 0) return false;
    r.body.append(buffer, static_cast<size_t>(n));
  }
  r.body.resize(length);
  return true;
}

void sendAll(SOCKET s, const std::string& data) {
  size_t sent = 0;
  while (sent < data.size()) {
    int n = send(s, data.data() + sent, static_cast<int>(data.size() - sent), 0);
    if (n <= 0) return;
    sent += static_cast<size_t>(n);
  }
}

void respond(SOCKET s, int status, const char* type, const std::string& body) {
  const char* reason = status == 200   ? "OK"
                       : status == 400 ? "Bad Request"
                       : status == 403 ? "Forbidden"
                       : status == 404 ? "Not Found"
                       : status == 409 ? "Conflict"
                                       : "Internal Server Error";
  char head[1024];
  snprintf(head, sizeof head,
           "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %u\r\nCache-Control: no-store\r\n"
           "X-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n"
           "Content-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline' https://api.fontshare.com; "
           "font-src https://cdn.fontshare.com; "
           "connect-src 'self'; img-src data:; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\n"
           "Connection: close\r\n\r\n",
           status, reason, type, static_cast<unsigned>(body.size()));
  sendAll(s, head + body);
}

void json(SOCKET s, int status, const std::string& body) { respond(s, status, "application/json; charset=utf-8", body); }

void fail(SOCKET s, int status, const std::string& error) { json(s, status, "{\"error\":" + json::quote(error) + "}"); }

std::string percentDecode(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '+') {
      out += ' ';
    } else if (s[i] == '%' && i + 2 < s.size() && isxdigit(static_cast<unsigned char>(s[i + 1])) &&
               isxdigit(static_cast<unsigned char>(s[i + 2]))) {
      out += static_cast<char>(strtoul(s.substr(i + 1, 2).c_str(), nullptr, 16));
      i += 2;
    } else {
      out += s[i];
    }
  }
  return out;
}

std::string queryParam(const std::string& query, const std::string& name) {
  size_t at = 0;
  while (at <= query.size()) {
    size_t end = query.find('&', at);
    if (end == std::string::npos) end = query.size();
    const std::string pair = query.substr(at, end - at);
    size_t eq = pair.find('=');
    if (percentDecode(pair.substr(0, eq)) == name) return eq == std::string::npos ? "" : percentDecode(pair.substr(eq + 1));
    at = end + 1;
  }
  return "";
}

// --- Page data ----------------------------------------------------------------------

std::string str(const std::wstring& s) { return json::quote(toUtf8(s)); }

std::string strings(const std::vector<std::wstring>& list) {
  std::string out = "[";
  for (size_t i = 0; i < list.size(); ++i) out += (i ? "," : "") + str(list[i]);
  return out + "]";
}

std::wstring field(const json::Value& v, const char* key) {
  std::wstring s = fromUtf8(v[key].str());
  s.erase(0, s.find_first_not_of(L" \t\r\n"));
  s.erase(s.find_last_not_of(L" \t\r\n") + 1);
  return s;
}

std::wstring urlField(const json::Value& v, const char* key) {
  std::wstring s = field(v, key);
  while (!s.empty() && s.back() == L'/') s.pop_back();
  return s;
}

// Jellyfin and server settings of a request body, over the current settings.
SourceSettings withSources(const json::Value& body) {
  SourceSettings s = sourceSettings();
  const json::Value& j = body["jellyfin"];
  s.jellyfinUrl = urlField(j, "url");
  s.jellyfinUser = field(j, "user");
  s.jellyfinPassword = fromUtf8(j["password"].str());  // kept as typed
  s.jellyfinApiKey = field(j, "apiKey");
  const json::Value& sv = body["server"];
  s.serverUrl = urlField(sv, "url");
  s.token = field(sv, "token");
  return s;
}

std::string toolsJson() {
  const bool installed = youtube::tools::installed();
  bool known;
  {
    Locked lock;
    known = g_versionKnown;
  }
  if (installed && !known) {
    std::wstring version = youtube::tools::version();
    Locked lock;
    g_toolsVersion = version;
    g_versionKnown = true;
  }
  Locked lock;
  return std::string("{\"installed\":") + (installed ? "true" : "false") + ",\"version\":" +
         str(installed ? g_toolsVersion : L"") + ",\"busy\":" + (g_toolsBusy ? "true" : "false") +
         ",\"message\":" + json::quote(g_toolsMessage) + "}";
}

std::string stateJson() {
  const SourceSettings s = sourceSettings();
  std::string out = "{\"drive\":" + str(std::wstring(1, config().driveLetter));
  out += ",\"jellyfin\":{\"url\":" + str(s.jellyfinUrl) + ",\"user\":" + str(s.jellyfinUser) +
         ",\"password\":" + str(s.jellyfinPassword) + ",\"apiKey\":" + str(s.jellyfinApiKey) + "}";
  out += ",\"server\":{\"url\":" + str(s.serverUrl) + ",\"token\":" + str(s.token) + "}";
  out += std::string(",\"youtube\":{\"enabled\":") + (s.youtubeEnabled ? "true" : "false") +
         ",\"searches\":" + strings(s.youtubeSearches) + ",\"playlists\":" + strings(s.youtubePlaylists) + "}";
  out += ",\"tools\":" + toolsJson() + "}";
  return out;
}

bool save(const SourceSettings& s) {
  if (!saveSourceSettings(s)) return false;
  vfs::reload();
  return true;
}

// Lists something that needs the connection (and the login for Jellyfin).
std::string testJson(const SourceSettings& s) {
  std::string out = "[";
  auto check = [&](const char* name, const std::shared_ptr<sources::Source>& source, const char* key,
                   const char* unit) {
    if (!source) return;
    std::vector<sources::Item> items;
    std::string error;
    if (out.size() > 1) out += ",";
    out += std::string("{\"name\":\"") + name + "\"";
    if (source->list(key, items, error)) {
      out += ",\"ok\":true,\"count\":" + std::to_string(items.size()) + ",\"unit\":\"" + unit + "\"}";
    } else {
      out += ",\"ok\":false,\"error\":" + json::quote(error) + "}";
    }
  };
  check("Jellyfin", sources::createJellyfin(s), "artists", "artists");
  check("Server", sources::createServer(s), "", "folders");
  return out + "]";
}

std::string resultsJson(const std::string& key) {
  const sources::YoutubeResults r = sources::youtubeResults(key);
  const char* state = r.state == sources::YoutubeResults::State::Ready    ? "ready"
                      : r.state == sources::YoutubeResults::State::Failed ? "failed"
                                                                          : "pending";
  std::string out = std::string("{\"key\":") + json::quote(key) + ",\"state\":\"" + state + "\",\"error\":" +
                    json::quote(r.error) + ",\"title\":" + json::quote(r.title) + ",\"videos\":[";
  for (size_t i = 0; i < r.videos.size(); ++i) {
    const youtube::Video& v = r.videos[i];
    out += (i ? "," : "") + std::string("{\"title\":") + json::quote(v.title) + ",\"channel\":" +
           json::quote(v.channel) + ",\"duration\":" + std::to_string(static_cast<long>(v.duration)) +
           ",\"fetched\":" + (i < r.fetched.size() && r.fetched[i] ? "true" : "false") + "}";
  }
  return out + "]}";
}

DWORD WINAPI toolsThread(void* param) {
  ReentryGuard guard;
  const bool install = param != nullptr;
  std::string error;
  bool ok = true;
  if (install || !youtube::tools::installed()) {
    ok = youtube::tools::install([](const std::wstring&) {}, error);
  } else {
    ok = youtube::tools::update();
    if (!ok) error = "yt-dlp cannot run";
  }
  std::wstring version = youtube::tools::installed() ? youtube::tools::version() : L"";
  Locked lock;
  g_toolsBusy = false;
  g_toolsMessage = ok ? "" : error;
  g_toolsVersion = version;
  g_versionKnown = true;
  return 0;
}

// --- Routes ---------------------------------------------------------------------------

bool allowedHost(const Request& r) {
  auto host = r.headers.find("host");
  if (host == r.headers.end()) return false;
  const std::string p = std::to_string(port());
  const std::string h = lowerAscii(host->second);
  return h == "127.0.0.1:" + p || h == "localhost:" + p;
}

// Every /api/ request: the X-Riff-Reborn header, and the page's own origin if any.
bool allowedApi(const Request& r) {
  if (r.headers.find("x-riff-reborn") == r.headers.end()) return false;
  auto origin = r.headers.find("origin");
  if (origin == r.headers.end()) return true;
  const std::string p = std::to_string(port());
  const std::string o = lowerAscii(origin->second);
  return o == "http://127.0.0.1:" + p || o == "http://localhost:" + p;
}

void handle(SOCKET s, const Request& r) {
  if (!allowedHost(r)) return fail(s, 403, "forbidden host");
  if (r.method == "GET" && (r.path == "/" || r.path == "/index.html")) {
    return respond(s, 200, "text/html; charset=utf-8", kPage);
  }
  if (!allowedApi(r)) return fail(s, 403, "forbidden");
  if (r.method == "GET" && r.path == "/api/state") return json(s, 200, stateJson());
  if (r.method == "GET" && r.path == "/api/youtube/results") {
    if (!sourceSettings().youtubeEnabled) return fail(s, 409, "YouTube is disabled");
    const std::string key = queryParam(r.query, "key");
    if (key.rfind("s/q/", 0) != 0 && key.rfind("p/", 0) != 0) return fail(s, 400, "unknown YouTube listing");
    return json(s, 200, resultsJson(key));
  }
  if (r.method != "POST") return fail(s, 404, "not found");

  json::Value body;
  std::string error;
  if (!r.body.empty() && !json::parse(r.body, body, error)) return fail(s, 400, "invalid JSON: " + error);

  if (r.path == "/api/test") return json(s, 200, "{\"results\":" + testJson(withSources(body)) + "}");
  if (r.path == "/api/sources") {
    UpdateLocked update;
    if (!save(withSources(body))) return fail(s, 500, "cannot write riffracer-reborn.ini");
    log(L"settings saved from the settings page");
    return json(s, 200, stateJson());
  }
  if (r.path == "/api/youtube") {
    UpdateLocked update;
    SourceSettings settings = sourceSettings();
    settings.youtubeEnabled = body["enabled"].type == json::Value::Type::Bool && body["enabled"].boolean;
    auto list = [](const json::Value& array, bool playlists, std::vector<std::wstring>& out) {
      out.clear();
      for (size_t i = 0; i < array.size(); ++i) {
        std::wstring item = fromUtf8(array.at(i).str());
        item.erase(0, item.find_first_not_of(L" \t\r\n"));
        item.erase(item.find_last_not_of(L" \t\r\n") + 1);
        if (item.empty()) continue;
        if (playlists && !youtube::isPlaylistUrl(toUtf8(item))) return false;
        bool known = false;
        for (const auto& o : out) known = known || lower(o) == lower(item);
        if (!known) out.push_back(item);
      }
      return true;
    };
    if (!list(body["searches"], false, settings.youtubeSearches)) return fail(s, 400, "invalid search");
    if (!list(body["playlists"], true, settings.youtubePlaylists)) return fail(s, 400, "not a playlist address");
    if (!save(settings)) return fail(s, 500, "cannot write riffracer-reborn.ini");
    log(L"YouTube settings saved from the settings page");
    return json(s, 200, stateJson());
  }
  if (r.path == "/api/youtube/search") {
    std::wstring query = field(body, "query");
    if (query.empty()) return fail(s, 400, "empty search");
    UpdateLocked update;
    SourceSettings settings = sourceSettings();
    if (!settings.youtubeEnabled) return fail(s, 409, "YouTube is disabled");
    // A YouTube address instead of words: a playlist is added to the playlists, a video is
    // saved as a search of its address (one song, its folder named after the video).
    const std::string text = toUtf8(query);
    if (youtube::isPlaylistUrl(text)) {
      bool known = false;
      for (const auto& url : settings.youtubePlaylists) known = known || lower(url) == lower(query);
      if (!known) {
        settings.youtubePlaylists.push_back(query);
        if (!save(settings)) return fail(s, 500, "cannot write riffracer-reborn.ini");
        log(L"YouTube playlist saved from the settings page");
      }
      return json(s, 200, resultsJson("p/" + text));
    }
    const std::string id = youtube::videoIdFromUrl(text);
    if (!id.empty()) {
      query = fromUtf8(youtube::videoUrl(id));
    } else if (lower(query).rfind(L"http://", 0) == 0 || lower(query).rfind(L"https://", 0) == 0) {
      return fail(s, 400, "not a YouTube address");
    }
    const std::wstring* saved = nullptr;
    for (const auto& q : settings.youtubeSearches) {
      if (lower(q) == lower(query)) saved = &q;
    }
    if (saved) {
      query = *saved;
    } else {
      settings.youtubeSearches.push_back(query);
      if (!save(settings)) return fail(s, 500, "cannot write riffracer-reborn.ini");
      log(L"YouTube search saved from the settings page");
    }
    return json(s, 200, resultsJson("s/q/" + toUtf8(query)));
  }
  if (r.path == "/api/tools/install" || r.path == "/api/tools/update") {
    {
      Locked lock;
      if (g_toolsBusy) return fail(s, 409, "busy");
      g_toolsBusy = true;
      g_toolsMessage.clear();
    }
    void* install = r.path == "/api/tools/install" ? reinterpret_cast<void*>(1) : nullptr;
    HANDLE thread = CreateThread(nullptr, 0, toolsThread, install, 0, nullptr);
    if (!thread) {
      Locked lock;
      g_toolsBusy = false;
      return fail(s, 500, "cannot start");
    }
    CloseHandle(thread);
    return json(s, 200, "{\"tools\":" + toolsJson() + "}");
  }
  fail(s, 404, "not found");
}

DWORD WINAPI clientThread(void* param) {
  ReentryGuard guard;
  SOCKET s = static_cast<SOCKET>(reinterpret_cast<UINT_PTR>(param));
  DWORD timeout = 10 * 1000;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout);
  Request r;
  if (readRequest(s, r)) handle(s, r);
  shutdown(s, SD_SEND);
  closesocket(s);
  return 0;
}

DWORD WINAPI serverThread(void*) {
  ReentryGuard guard;
  WSADATA wsa;
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
    log(L"settings page unavailable: Winsock cannot start");
    return 0;
  }
  SOCKET listener = INVALID_SOCKET;
  unsigned chosen = 0;
  for (unsigned p = config().webPort; p < config().webPort + 10 && listener == INVALID_SOCKET; ++p) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) break;
    BOOL exclusive = TRUE;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof exclusive);
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<u_short>(p));
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0 && listen(s, 16) == 0) {
      listener = s;
      chosen = p;
    } else {
      closesocket(s);
    }
  }
  if (listener == INVALID_SOCKET) {
    log(L"settings page unavailable: ports %u to %u are taken", config().webPort, config().webPort + 9);
    return 0;
  }
  {
    Locked lock;
    g_port = chosen;
  }
  log(L"settings page: http://127.0.0.1:%u/", chosen);
  for (;;) {
    SOCKET client = accept(listener, nullptr, nullptr);
    if (client == INVALID_SOCKET) {
      Sleep(100);
      continue;
    }
    HANDLE thread = CreateThread(nullptr, 0, clientThread, reinterpret_cast<void*>(static_cast<UINT_PTR>(client)), 0,
                                 nullptr);
    if (thread) {
      CloseHandle(thread);
    } else {
      closesocket(client);
    }
  }
}

DWORD WINAPI browserThread(void* param) {
  std::unique_ptr<std::wstring> url(static_cast<std::wstring*>(param));
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  ShellExecuteW(nullptr, L"open", url->c_str(), nullptr, nullptr, SW_SHOWNORMAL);
  CoUninitialize();
  return 0;
}

}  // namespace

void start() {
  HANDLE thread = CreateThread(nullptr, 0, serverThread, nullptr, 0, nullptr);
  if (thread) CloseHandle(thread);
}

void openPage(Page page) {
  {
    Locked lock;
    if (g_opened && GetTickCount() - g_openedAt < kReopenMs) return;
    g_opened = true;
    g_openedAt = GetTickCount();
  }
  const unsigned p = port();
  if (!p) {
    log(L"settings page unavailable (see the first lines of the log)");
    return;
  }
  auto* url = new std::wstring(L"http://127.0.0.1:" + std::to_wstring(p) + L"/" +
                               (page == Page::Search ? L"#search" : L""));
  if (!config().webBrowser) {
    log(L"settings page: %ls (browser=0: open it in a web browser)", url->c_str());
    delete url;
    return;
  }
  log(L"settings page opened in the web browser: %ls", url->c_str());
  HANDLE thread = CreateThread(nullptr, 0, browserThread, url, 0, nullptr);
  if (thread) {
    CloseHandle(thread);
  } else {
    delete url;
  }
}

}  // namespace mod::web

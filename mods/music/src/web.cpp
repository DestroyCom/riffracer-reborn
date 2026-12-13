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
//   POST /api/audio            {resample}: saved; installs ffmpeg alone when it is missing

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
#include "http_server.h"
#include "json.h"
#include "relay.h"
#include "sources.h"
#include "vfs.h"
#include "web.h"
#include "youtube_tools.h"

namespace mod::web {

extern const char* const kPage;  // web_page.cpp

namespace {

constexpr DWORD kReopenMs = 15 * 1000;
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

using httpd::lowerAscii;
using httpd::percentDecode;
using httpd::queryParam;
using httpd::sendAll;
using Request = httpd::Request;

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

// --- Page data ----------------------------------------------------------------------

// Server list as saved (applied at the next launch) and the relay as it runs now.
std::string networkJson() {
  const network::NetworkSettings n = savedNetworkSettings();
  std::string servers = "[";
  for (size_t i = 0; i < n.servers.size(); ++i) servers += (i ? "," : "") + json::quote(toUtf8(n.servers[i]));
  servers += "]";
  return std::string("{\"enabled\":") + (n.enabled ? "true" : "false") + ",\"servers\":" + servers +
         ",\"offline\":" + (n.offline ? "true" : "false") + ",\"offlineOnly\":" + (n.offlineOnly ? "true" : "false") +
         ",\"relay\":" + relay::stateJson() + "}";
}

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

std::string audioJson() {
  const DWORD a = GetFileAttributesW(youtube::tools::ffmpeg().c_str());
  const bool ffmpeg = a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
  return std::string("{\"resample\":") + (resampleEnabled() ? "true" : "false") +
         ",\"ffmpeg\":" + (ffmpeg ? "true" : "false") + "}";
}

DWORD WINAPI toolsThread(void* param);

// Starts the tools thread: param nullptr updates, 1 installs the YouTube tools, 2 ffmpeg alone.
bool startTools(void* param) {
  {
    Locked lock;
    if (g_toolsBusy) return false;
    g_toolsBusy = true;
    g_toolsMessage.clear();
  }
  HANDLE thread = CreateThread(nullptr, 0, toolsThread, param, 0, nullptr);
  if (!thread) {
    Locked lock;
    g_toolsBusy = false;
    return false;
  }
  CloseHandle(thread);
  return true;
}

std::string stateJson() {
  const SourceSettings s = sourceSettings();
  std::string out = "{\"drive\":" + str(std::wstring(1, config().driveLetter));
  out += ",\"jellyfin\":{\"url\":" + str(s.jellyfinUrl) + ",\"user\":" + str(s.jellyfinUser) +
         ",\"password\":" + str(s.jellyfinPassword) + ",\"apiKey\":" + str(s.jellyfinApiKey) + "}";
  out += ",\"server\":{\"url\":" + str(s.serverUrl) + ",\"token\":" + str(s.token) + "}";
  out += std::string(",\"youtube\":{\"enabled\":") + (s.youtubeEnabled ? "true" : "false") +
         ",\"searches\":" + strings(s.youtubeSearches) + ",\"playlists\":" + strings(s.youtubePlaylists) + "}";
  out += ",\"audio\":" + audioJson();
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
  const bool ffmpegOnly = param == reinterpret_cast<void*>(2);
  std::string error;
  bool ok = true;
  if (ffmpegOnly) {
    ok = youtube::tools::installFfmpeg([](const std::wstring&) {}, error);
  } else if (install || !youtube::tools::installed()) {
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
  if (r.method == "GET" && r.path == "/api/network") return json(s, 200, networkJson());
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
  if (r.path == "/api/network") {
    UpdateLocked update;  // one save at a time: concurrent saves would mix their lists
    network::NetworkSettings n = savedNetworkSettings();
    n.servers.clear();
    for (const json::Value& v : body["servers"].array) {
      std::wstring url = fromUtf8(v.str());
      while (!url.empty() && (url.back() == L'/' || url.back() == L' ')) url.pop_back();
      while (!url.empty() && url.front() == L' ') url.erase(0, 1);
      const std::wstring l = lower(url);
      if (l.rfind(L"http://", 0) != 0 && l.rfind(L"https://", 0) != 0) return fail(s, 400, "invalid server address");
      n.servers.push_back(url);
    }
    n.offline = !body["offline"].isBool() || body["offline"].boolean;
    n.offlineOnly = body["offlineOnly"].isBool() && body["offlineOnly"].boolean;
    if (!saveNetworkSettings(n)) return fail(s, 500, "cannot write riffracer-reborn.ini");
    return json(s, 200, networkJson());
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
    void* install = r.path == "/api/tools/install" ? reinterpret_cast<void*>(1) : nullptr;
    if (!startTools(install)) return fail(s, 409, "busy");
    return json(s, 200, "{\"tools\":" + toolsJson() + "}");
  }
  if (r.path == "/api/audio") {
    const bool resample = body["resample"].isBool() && body["resample"].boolean;
    UpdateLocked update;  // riffracer-reborn.ini is written by one route at a time
    if (!saveResample(resample)) return fail(s, 500, "cannot write riffracer-reborn.ini");
    log(L"resampling of songs above 44.1 kHz %ls from the settings page", resample ? L"on" : L"off");
    const DWORD a = GetFileAttributesW(youtube::tools::ffmpeg().c_str());
    if (resample && (a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_DIRECTORY)) &&
        !startTools(reinterpret_cast<void*>(2))) {
      return fail(s, 409, "ffmpeg not installed: the tools are busy, turn the switch off and on again in a moment");
    }
    return json(s, 200, "{\"audio\":" + audioJson() + ",\"tools\":" + toolsJson() + "}");
  }
  fail(s, 404, "not found");
}

DWORD WINAPI clientThread(void* param) {
  ReentryGuard guard;
  SOCKET s = static_cast<SOCKET>(reinterpret_cast<UINT_PTR>(param));
  DWORD timeout = 10 * 1000;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout);
  Request r;
  if (httpd::readRequest(s, r, kMaxBody)) handle(s, r);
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
  unsigned chosen = 0;
  SOCKET listener = httpd::listenLoopback(config().webPort, chosen);
  if (listener == INVALID_SOCKET) {
    log(L"settings page unavailable: ports %u to %u are taken", config().webPort, config().webPort + 9);
    return 0;
  }
  {
    Locked lock;
    g_port = chosen;
  }
  log(L"settings page: http://127.0.0.1:%u/", chosen);
  httpd::acceptLoop(listener, clientThread);
  return 0;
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

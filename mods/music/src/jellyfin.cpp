// Jellyfin server of the player, queried directly by the mod (same layout as
// server/src/music/sources/jellyfin.ts):
//   Artists\<artist>\<album (year)>\<NN - title>.<ext>
//   Albums\<artist - album>\<NN - title>.<ext>
//   Playlists\<playlist>\<artist - title>.<ext>
//   Recently added\<artist - title>.<ext>
// MP3, FLAC, WAV and Ogg Vorbis are downloaded as is; other formats are
// transcoded to MP3 by Jellyfin.
//
// Authentication: an API key ([jellyfin] api_key, created by an administrator),
// or the user's password, exchanged for an access token at the first request.
// Neither is ever written to the log.

#include <algorithm>
#include <cmath>
#include <set>

#include "common.h"
#include "json.h"
#include "sources.h"

namespace mod::sources {

namespace {

constexpr unsigned kTranscodeBitrate = 320000;
constexpr double kTicksPerSecond = 10000000.0;

struct Param {
  const wchar_t* name;
  std::wstring value;
};

std::string lowerAscii(std::string s) {
  for (auto& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  return s;
}

std::wstring w(const std::string& utf8) { return fromUtf8(utf8); }

class JellyfinSource : public Source {
 public:
  explicit JellyfinSource(const SourceSettings& settings) : settings_(settings) {
    InitializeCriticalSection(&lock_);
    // Stable device id per computer, so that Jellyfin shows one device for the game.
    wchar_t computer[MAX_COMPUTERNAME_LENGTH + 1] = {};
    DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
    GetComputerNameW(computer, &size);
    uint32_t h = 2166136261u;
    for (wchar_t c : std::wstring(computer)) h = (h ^ static_cast<uint32_t>(c)) * 16777619u;
    wchar_t id[64];
    _snwprintf(id, 63, L"riffracer-reborn-%08x", h);
    id[63] = 0;
    deviceId_ = id;
  }

  bool list(const std::string& key, std::vector<Item>& items, std::string& error) override {
    items.clear();
    std::string kind = key, id;
    size_t colon = key.find(':');
    if (colon != std::string::npos) {
      kind = key.substr(0, colon);
      id = key.substr(colon + 1);
    }

    if (kind.empty()) {
      items = {folder(L"Artists", "artists"), folder(L"Albums", "albums"), folder(L"Playlists", "playlists"),
               folder(L"Recently added", "recent")};
      return true;
    }

    json::Value data;
    if (kind == "artists") {
      if (!get(L"/Artists/AlbumArtists", {{L"SortBy", L"SortName"}}, data, error)) return false;
      for (const auto& a : data["Items"].array) items.push_back(folder(w(a["Name"].str()), "artist:" + a["Id"].str()));
    } else if (kind == "artist") {
      if (!get(L"/Items",
               {{L"IncludeItemTypes", L"MusicAlbum"}, {L"Recursive", L"true"}, {L"AlbumArtistIds", w(id)},
                {L"SortBy", L"ProductionYear,SortName"}},
               data, error))
        return false;
      for (const auto& a : data["Items"].array) {
        std::wstring name = w(a["Name"].str());
        if (a["ProductionYear"].isNumber()) name += L" (" + std::to_wstring(static_cast<int>(a["ProductionYear"].num())) + L")";
        items.push_back(folder(name, "album:" + a["Id"].str()));
      }
    } else if (kind == "albums") {
      if (!get(L"/Items",
               {{L"IncludeItemTypes", L"MusicAlbum"}, {L"Recursive", L"true"}, {L"SortBy", L"AlbumArtist,SortName"}},
               data, error))
        return false;
      for (const auto& a : data["Items"].array) {
        std::string artist = a["AlbumArtist"].str();
        std::wstring name = artist.empty() ? w(a["Name"].str()) : w(artist) + L" - " + w(a["Name"].str());
        items.push_back(folder(name, "album:" + a["Id"].str()));
      }
    } else if (kind == "album") {
      if (!get(L"/Items",
               {{L"ParentId", w(id)}, {L"IncludeItemTypes", L"Audio"}, {L"Recursive", L"true"},
                {L"SortBy", L"ParentIndexNumber,IndexNumber,SortName"}, {L"Fields", L"MediaSources"}},
               data, error))
        return false;
      std::set<int> discs;
      for (const auto& t : data["Items"].array) discs.insert(static_cast<int>(t["ParentIndexNumber"].num(1)));
      for (const auto& t : data["Items"].array) items.push_back(track(t, albumTrackName(t, discs.size() > 1)));
    } else if (kind == "playlists") {
      if (!get(L"/Items", {{L"IncludeItemTypes", L"Playlist"}, {L"Recursive", L"true"}, {L"SortBy", L"SortName"}},
               data, error))
        return false;
      for (const auto& p : data["Items"].array) items.push_back(folder(w(p["Name"].str()), "playlist:" + p["Id"].str()));
    } else if (kind == "playlist") {
      if (!get(L"/Playlists/" + http::encode(w(id)) + L"/Items", {{L"Fields", L"MediaSources"}}, data, error))
        return false;
      for (const auto& t : data["Items"].array) {
        std::string type = t["Type"].str("Audio");
        if (type == "Audio") items.push_back(track(t, artistTitle(t)));
      }
    } else if (kind == "recent") {
      if (!get(L"/Items",
               {{L"IncludeItemTypes", L"Audio"}, {L"Recursive", L"true"}, {L"SortBy", L"DateCreated"},
                {L"SortOrder", L"Descending"}, {L"Limit", L"200"}, {L"Fields", L"MediaSources"}},
               data, error))
        return false;
      for (const auto& t : data["Items"].array) items.push_back(track(t, artistTitle(t)));
    } else {
      error = "unknown folder";
      return false;
    }
    return true;
  }

  http::Result download(const std::string& key, const std::wstring& file) override {
    // key: "track:<id>:<format>", format "mp3-transcoded" when Jellyfin converts the file.
    http::Result r;
    size_t a = key.find(':'), b = key.rfind(':');
    if (key.compare(0, 6, "track:") != 0 || a == b) {
      r.error = "unknown file";
      return r;
    }
    std::wstring id = http::encode(w(key.substr(a + 1, b - a - 1)));
    bool transcode = key.substr(b + 1) == "mp3-transcoded";
    std::wstring path = transcode ? L"/Audio/" + id + L"/stream.mp3" : L"/Audio/" + id + L"/stream";
    std::vector<Param> params;
    if (transcode) {
      // Stereo: the game cannot read mono songs (see resample.h). At most 44.1 kHz, as MP3 allows.
      params = {{L"audioCodec", L"mp3"},
                {L"audioBitRate", std::to_wstring(kTranscodeBitrate)},
                {L"audioChannels", L"2"},
                {L"maxAudioSampleRate", L"44100"}};
    } else {
      params = {{L"static", L"true"}};
    }

    for (int attempt = 0; attempt < 2; ++attempt) {
      std::string error;
      if (!authenticate(error)) {
        r.error = error;
        return r;
      }
      r = http::download(request(path, params), file);
      if (r.status != 401) return r;
      forgetSession();  // expired token: authenticate again once
    }
    return r;
  }

 private:
  const SourceSettings settings_;
  CRITICAL_SECTION lock_;
  std::wstring deviceId_;
  std::wstring token_;   // API key or access token
  std::wstring userId_;

  static Item folder(const std::wstring& name, const std::string& key) {
    Item item;
    item.name = name;
    item.directory = true;
    item.key = key;
    return item;
  }

  static std::wstring artistTitle(const json::Value& t) {
    std::string artist = t["Artists"].at(0).str(t["AlbumArtist"].str());
    std::wstring name = w(t["Name"].str());
    return artist.empty() ? name : w(artist) + L" - " + name;
  }

  static std::wstring albumTrackName(const json::Value& t, bool multiDisc) {
    std::wstring name = w(t["Name"].str());
    if (!t["IndexNumber"].isNumber()) return name;
    wchar_t number[32];
    int index = static_cast<int>(t["IndexNumber"].num());
    if (multiDisc) {
      _snwprintf(number, 31, L"%d-%02d", static_cast<int>(t["ParentIndexNumber"].num(1)), index);
    } else {
      _snwprintf(number, 31, L"%02d", index);
    }
    number[31] = 0;
    return std::wstring(number) + L" - " + name;
  }

  static Item track(const json::Value& t, const std::wstring& baseName) {
    const json::Value& media = t["MediaSources"].at(0);
    std::string container = lowerAscii(media["Container"].str(t["Container"].str()));
    std::string codec;
    for (const auto& stream : media["MediaStreams"].array) {
      if (stream["Type"].str() == "Audio") {
        codec = lowerAscii(stream["Codec"].str());
        break;
      }
    }
    bool gameFormat = container == "mp3" || container == "flac" || container == "wav" || container == "ogg";
    bool playable = gameFormat && (container != "ogg" || codec == "vorbis");

    Item item;
    if (playable) {
      item.name = baseName + L"." + w(container);
      item.key = "track:" + t["Id"].str() + ":" + container;
      item.size = static_cast<uint64_t>(std::max(0.0, media["Size"].num()));
    } else {
      double seconds = t["RunTimeTicks"].num() / kTicksPerSecond;
      item.name = baseName + L".mp3";
      item.key = "track:" + t["Id"].str() + ":mp3-transcoded";
      item.size = seconds > 0 ? static_cast<uint64_t>(std::llround(seconds * kTranscodeBitrate / 8)) : 0;
    }
    return item;
  }

  std::wstring authorization(const std::wstring& token) const {
    std::wstring header = L"Authorization: MediaBrowser Client=\"Riff Racer Reborn\", Device=\"Riff Racer\", DeviceId=\"" +
                          deviceId_ + L"\", Version=\"1.0\"";
    if (!token.empty()) header += L", Token=\"" + token + L"\"";
    return header + L"\r\n";
  }

  http::Request request(const std::wstring& path, const std::vector<Param>& params) {
    std::wstring token;
    {
      Lock lock(lock_);
      token = token_;
    }
    http::Request req;
    req.url = settings_.jellyfinUrl + path;
    char separator = '?';
    for (const auto& p : params) {
      req.url += static_cast<wchar_t>(separator);
      req.url += std::wstring(p.name) + L"=" + http::encode(p.value);
      separator = '&';
    }
    req.headers = authorization(token);
    return req;
  }

  void forgetSession() {
    Lock lock(lock_);
    token_.clear();
    userId_.clear();
  }

  // Gets a token and the user id (once; again after a 401).
  bool authenticate(std::string& error) {
    Lock lock(lock_);
    if (!userId_.empty()) return true;
    const SourceSettings& cfg = settings_;

    if (!cfg.jellyfinApiKey.empty()) {
      token_ = cfg.jellyfinApiKey;
      std::string body;
      http::Request req;
      req.url = cfg.jellyfinUrl + L"/Users";
      req.headers = authorization(token_);
      http::Result r = http::fetch(req, body);
      json::Value users;
      if (!r.ok || !json::parse(body, users, error)) {
        error = "Jellyfin users: " + (r.ok ? error : r.error);
        token_.clear();
        return false;
      }
      std::wstring wanted = lower(cfg.jellyfinUser);
      for (const auto& u : users.array) {
        if (lower(w(u["Name"].str())) == wanted) userId_ = w(u["Id"].str());
      }
      if (userId_.empty()) {
        error = "Jellyfin user \"" + toUtf8(cfg.jellyfinUser) + "\" not found";
        token_.clear();
        return false;
      }
      log(L"Jellyfin: connected with an API key as \"%ls\"", cfg.jellyfinUser.c_str());
      return true;
    }

    http::Request req;
    req.url = cfg.jellyfinUrl + L"/Users/AuthenticateByName";
    req.method = L"POST";
    req.headers = authorization(L"") + L"Content-Type: application/json\r\n";
    req.body = "{\"Username\":" + json::quote(toUtf8(cfg.jellyfinUser)) + ",\"Pw\":" +
               json::quote(toUtf8(cfg.jellyfinPassword)) + "}";
    std::string body;
    http::Result r = http::fetch(req, body);
    if (!r.ok) {
      error = r.status == 401 ? "Jellyfin: wrong user name or password" : "Jellyfin login: " + r.error;
      return false;
    }
    json::Value auth;
    if (!json::parse(body, auth, error)) {
      error = "Jellyfin login: " + error;
      return false;
    }
    token_ = w(auth["AccessToken"].str());
    userId_ = w(auth["User"]["Id"].str());
    if (token_.empty() || userId_.empty()) {
      error = "Jellyfin login: unexpected response";
      token_.clear();
      userId_.clear();
      return false;
    }
    log(L"Jellyfin: signed in as \"%ls\"", cfg.jellyfinUser.c_str());
    return true;
  }

  bool get(const std::wstring& path, std::vector<Param> params, json::Value& data, std::string& error) {
    for (int attempt = 0; attempt < 2; ++attempt) {
      if (!authenticate(error)) return false;
      std::wstring userId;
      {
        Lock lock(lock_);
        userId = userId_;
      }
      std::vector<Param> withUser = params;
      withUser.push_back({L"UserId", userId});
      std::string body;
      http::Result r = http::fetch(request(path, withUser), body);
      if (r.status == 401 && attempt == 0) {
        forgetSession();
        continue;
      }
      if (!r.ok) {
        error = "Jellyfin " + toUtf8(path) + ": " + r.error;
        return false;
      }
      if (!json::parse(body, data, error)) {
        error = "Jellyfin " + toUtf8(path) + ": invalid response (" + error + ")";
        return false;
      }
      return true;
    }
    return false;
  }
};

}  // namespace

std::shared_ptr<Source> createJellyfin(const SourceSettings& settings) {
  if (!settings.jellyfinEnabled()) return nullptr;
  return std::make_shared<JellyfinSource>(settings);
}

}  // namespace mod::sources

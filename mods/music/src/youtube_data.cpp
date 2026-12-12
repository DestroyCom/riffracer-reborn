#include "youtube_data.h"

#include <cstdio>
#include <cstdlib>
#include <map>

#include "json.h"
#include "names.h"

namespace mod::youtube {

namespace {

// UTF-8 to wide string, without the Windows API (wchar_t is UTF-16 on Windows, UTF-32
// elsewhere). Invalid sequences become U+FFFD.
std::wstring widen(const std::string& s) {
  std::wstring out;
  size_t i = 0;
  while (i < s.size()) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    uint32_t cp = 0xFFFD;
    size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
    if (len == 0 || i + len > s.size()) {
      ++i;
    } else {
      cp = len == 1 ? c : c & (0x7F >> len);
      bool valid = true;
      for (size_t k = 1; k < len; ++k) {
        unsigned char cc = static_cast<unsigned char>(s[i + k]);
        if ((cc >> 6) != 0x2) valid = false;
        cp = (cp << 6) | (cc & 0x3F);
      }
      if (!valid || cp > 0x10FFFF) cp = 0xFFFD;
      i += valid ? len : 1;
    }
    if (sizeof(wchar_t) == 2 && cp >= 0x10000) {
      cp -= 0x10000;
      out += static_cast<wchar_t>(0xD800 + (cp >> 10));
      out += static_cast<wchar_t>(0xDC00 + (cp & 0x3FF));
    } else {
      out += static_cast<wchar_t>(cp);
    }
  }
  return out;
}

std::string flatten(const std::string& s) {
  std::string out = s;
  for (char& c : out) {
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  }
  return out;
}

std::vector<std::string> split(const std::string& s, char sep) {
  std::vector<std::string> parts;
  size_t start = 0;
  for (;;) {
    size_t pos = s.find(sep, start);
    parts.push_back(s.substr(start, pos == std::string::npos ? std::string::npos : pos - start));
    if (pos == std::string::npos) return parts;
    start = pos + 1;
  }
}

std::vector<std::string> lines(const std::string& text) {
  std::vector<std::string> out = split(text, '\n');
  for (std::string& l : out) {
    if (!l.empty() && l.back() == '\r') l.pop_back();
  }
  return out;
}

bool parseVideoLine(const std::string& line, Video& v) {
  std::vector<std::string> f = split(line, '\t');
  if (f.size() != 4 || !validId(f[0])) return false;
  char* end = nullptr;
  double duration = std::strtod(f[3].c_str(), &end);
  if (end == f[3].c_str() || *end != '\0' || !(duration > 0)) return false;
  v = Video{f[0], f[2], f[1], duration};
  return true;
}

std::wstring baseName(const Video& v) {
  std::wstring title = widen(v.title.empty() ? v.id : v.title);
  return v.channel.empty() ? title : widen(v.channel) + L" - " + title;
}

}  // namespace

bool validId(const std::string& id) {
  if (id.empty() || id.size() > 64) return false;
  for (char c : id) {
    bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    if (!ok) return false;
  }
  return true;
}

namespace {

std::string lowerAscii(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

// Path and query of a YouTube address ("watch?v=..."), with `host` set to its lowercase
// host; false when `text` is not a youtube.com or youtu.be address.
bool youtubePath(const std::string& text, std::string& host, std::string& rest) {
  std::string s = text;
  const char* const blank = " \t\r\n";
  const size_t first = s.find_first_not_of(blank);
  s = first == std::string::npos ? "" : s.substr(first, s.find_last_not_of(blank) + 1 - first);
  std::string l = lowerAscii(s);
  size_t start = 0;
  if (l.rfind("https://", 0) == 0) start = 8;
  else if (l.rfind("http://", 0) == 0) start = 7;
  size_t slash = l.find('/', start);
  if (slash == std::string::npos) return false;
  host = l.substr(start, slash - start);
  static const char* const kHosts[] = {"youtube.com", "www.youtube.com", "m.youtube.com", "music.youtube.com",
                                       "youtu.be", "www.youtu.be"};
  bool known = false;
  for (const char* h : kHosts) known = known || host == h;
  if (!known) return false;
  rest = s.substr(slash + 1);
  return true;
}

// Value of the `name` parameter of a query string ("watch?v=x&list=y"), else "".
std::string parameter(const std::string& rest, const std::string& name) {
  size_t q = rest.find('?');
  if (q == std::string::npos) return "";
  size_t pos = q + 1;
  while (pos < rest.size()) {
    size_t end = rest.find_first_of("&#", pos);
    if (end == std::string::npos) end = rest.size();
    std::string pair = rest.substr(pos, end - pos);
    if (pair.rfind(name + "=", 0) == 0) return pair.substr(name.size() + 1);
    if (end < rest.size() && rest[end] == '#') break;
    pos = end + 1;
  }
  return "";
}

// First path segment after `prefix` ("shorts/<id>?..."), else "".
std::string segmentAfter(const std::string& rest, const std::string& prefix) {
  if (rest.rfind(prefix, 0) != 0) return "";
  std::string id = rest.substr(prefix.size());
  return id.substr(0, id.find_first_of("/?&#"));
}

}  // namespace

std::string videoIdFromUrl(const std::string& text) {
  std::string host, rest;
  if (!youtubePath(text, host, rest)) return "";
  std::string id;
  if (host == "youtu.be" || host == "www.youtu.be") {
    id = rest.substr(0, rest.find_first_of("/?&#"));
  } else if (rest.rfind("watch", 0) == 0) {
    id = parameter(rest, "v");
  } else {
    for (const char* prefix : {"shorts/", "live/", "embed/", "v/"}) {
      if (id.empty()) id = segmentAfter(rest, prefix);
    }
  }
  return validId(id) && id.size() <= 20 ? id : "";
}

bool isPlaylistUrl(const std::string& text) {
  std::string host, rest;
  return youtubePath(text, host, rest) && !parameter(rest, "list").empty();
}

std::string videoUrl(const std::string& id) {
  return "https://www.youtube.com/watch?v=" + id;
}

bool parseListing(const std::string& ytdlpJson, Listing& out, std::string& error) {
  json::Value root;
  if (!json::parse(ytdlpJson, root, error)) return false;
  const json::Value& entries = root["entries"];
  if (!entries.isArray()) {
    // A single video (address of a video): the root is the video itself.
    if (root["_type"].str("video") == "video" && validId(root["id"].str())) {
      std::string live = root["live_status"].str();
      bool isLive = (root["is_live"].type == json::Value::Type::Bool && root["is_live"].boolean) ||
                    live == "is_live" || live == "is_upcoming";
      double duration = root["duration"].num();
      out = Listing{};
      out.title = root["title"].str();
      if (!isLive && duration > 0) {
        out.videos.push_back(
            Video{root["id"].str(), root["title"].str(), root["channel"].str(root["uploader"].str()), duration});
      }
      return true;
    }
    error = "yt-dlp output has no entries";
    return false;
  }
  out = Listing{};
  // A search ("ytsearch20:...") carries the query as its title: only playlists keep one.
  bool search = root["extractor"].str() == "youtube:search" || root["extractor_key"].str() == "YoutubeSearch";
  out.title = search ? "" : root["title"].str();
  for (size_t i = 0; i < entries.size(); ++i) {
    const json::Value& e = entries.at(i);
    std::string live = e["live_status"].str();
    bool isLive = (e["is_live"].type == json::Value::Type::Bool && e["is_live"].boolean) || live == "is_live" ||
                  live == "is_upcoming";
    double duration = e["duration"].num();
    std::string id = e["id"].str();
    if (isLive || !(duration > 0) || !validId(id)) continue;
    out.videos.push_back(Video{id, e["title"].str(), e["channel"].str(e["uploader"].str()), duration});
  }
  return true;
}

std::wstring fileName(const Video& v) {
  return names::sanitize(baseName(v) + L".mp3", true);
}

std::wstring playlistFileName(const Video& v, size_t position, size_t count) {
  char number[24];
  std::snprintf(number, sizeof number, count > 99 ? "%03zu" : "%02zu", position + 1);
  return names::sanitize(widen(number) + L" - " + baseName(v) + L".mp3", true);
}

uint64_t estimatedSize(const Video& v) {
  return v.duration > 0 ? static_cast<uint64_t>(v.duration * 24000.0 + 0.5) : 0;
}

std::string serializeVideos(int64_t storedAtUnix, const std::string& title, const std::vector<Video>& videos) {
  std::string out = "#" + std::to_string(storedAtUnix) + "\t" + flatten(title) + "\n";
  for (const Video& v : videos) out += indexLine(v);
  return out;
}

bool parseStoredVideos(const std::string& text, int64_t& storedAtUnix, std::string& title,
                       std::vector<Video>& videos) {
  std::vector<std::string> all = lines(text);
  if (all.empty() || all[0].size() < 2 || all[0][0] != '#') return false;
  size_t tab = all[0].find('\t');
  std::string time = all[0].substr(1, tab == std::string::npos ? std::string::npos : tab - 1);
  char* end = nullptr;
  long long at = std::strtoll(time.c_str(), &end, 10);
  if (time.empty() || *end != '\0') return false;
  storedAtUnix = at;
  title = tab == std::string::npos ? "" : all[0].substr(tab + 1);
  videos.clear();
  for (size_t i = 1; i < all.size(); ++i) {
    Video v;
    if (parseVideoLine(all[i], v)) videos.push_back(v);
  }
  return true;
}

std::string indexLine(const Video& v) {
  char duration[32];
  std::snprintf(duration, sizeof duration, "%.3f", v.duration);
  return flatten(v.id) + "\t" + flatten(v.channel) + "\t" + flatten(v.title) + "\t" + duration + "\n";
}

std::vector<Video> parseIndex(const std::string& text) {
  std::vector<Video> out;
  std::map<std::string, size_t> byId;
  for (const std::string& line : lines(text)) {
    Video v;
    if (!parseVideoLine(line, v)) continue;
    auto known = byId.find(v.id);
    if (known != byId.end()) {
      out[known->second] = v;
    } else {
      byId[v.id] = out.size();
      out.push_back(v);
    }
  }
  return out;
}

std::string sha256For(const std::string& sumsFile, const std::string& fileName) {
  for (const std::string& line : lines(sumsFile)) {
    size_t space = line.find(' ');
    if (space == std::string::npos || space == 0) continue;
    size_t name = line.find_first_not_of(' ', space);
    if (name == std::string::npos) continue;
    if (line[name] == '*') ++name;
    if (line.compare(name, std::string::npos, fileName) != 0) continue;
    std::string hash = line.substr(0, space);
    for (char& c : hash) {
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return hash;
  }
  return "";
}

std::wstring quoteArg(const std::wstring& arg) {
  if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) return arg;
  std::wstring out = L"\"";
  size_t backslashes = 0;
  for (wchar_t c : arg) {
    if (c == L'\\') {
      ++backslashes;
      continue;
    }
    // Backslashes are literal unless they precede a quote: then they are doubled.
    out.append(c == L'"' ? backslashes * 2 + 1 : backslashes, L'\\');
    backslashes = 0;
    out += c;
  }
  out.append(backslashes * 2, L'\\');
  out += L'"';
  return out;
}

std::string watchUrl(const std::string& id) {
  return "https://www.youtube.com/watch?v=" + id;
}

std::wstring fetchCommand(const std::wstring& ytdlp, const std::wstring& toolsDir, const std::wstring& outputTemplate,
                          const std::string& id) {
  // Python regular expressions, applied by yt-dlp in this order before the download.
  // "(Official Video)", "[Clip officiel]", "(Lyrics)", "(HD)"... removed from the title.
  const std::wstring noise =
      L"(?i)\\s*[\\(\\[][^\\)\\]]*\\b(?:official|officiel(?:le)?|clip|lyrics?|paroles|audio|video|vid\u00e9o|"
      L"visuali[sz]er|hd|hq|4k)\\b[^\\)\\]]*[\\)\\]]";
  const std::vector<std::wstring> args = {
      L"--encoding", L"utf-8", L"--no-warnings", L"--no-playlist", L"-f", L"bestaudio/best", L"-x",
      L"--audio-format", L"mp3", L"--audio-quality", L"192K", L"--ffmpeg-location", toolsDir,
      // Tags: "Artist - Title" split when the title has that form.
      L"--embed-metadata", L"--parse-metadata", L"title:(?P<artist>.+?) - (?P<title>.+)",
      L"--replace-in-metadata", L"title", noise, L"",
      // "Artist - Topic": channels of YouTube Music.
      L"--replace-in-metadata", L"artist,uploader,channel,creator", L" - Topic$", L"",
      // No description in the file (long, and useless to the game).
      L"--parse-metadata", L":(?P<meta_description>)", L"--parse-metadata", L":(?P<meta_synopsis>)",
      L"-o", outputTemplate, L"--"};
  std::wstring command = quoteArg(ytdlp);
  for (const std::wstring& a : args) command += L" " + quoteArg(a);
  return command + L" " + quoteArg(widen(watchUrl(id)));
}

bool hasArtistTag(const std::string& head) {
  if (head.compare(0, 3, "ID3") != 0) return false;
  return head.find("TPE1") != std::string::npos;
}

}  // namespace mod::youtube

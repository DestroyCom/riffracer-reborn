// Music shared by a Riff Racer Reborn server: GET /music/list and /music/file
// (see server/src/music/index.ts). Keys are server paths ("Jellyfin/Albums/...").

#include "common.h"
#include "sources.h"

namespace mod::sources {

namespace {

class ServerSource : public Source {
 public:
  explicit ServerSource(const SourceSettings& settings) : url_(settings.serverUrl), token_(settings.token) {}

  bool list(const std::string& key, std::vector<Item>& items, std::string& error) override {
    std::string body;
    http::Result r = http::fetch(request(L"list", key), body);
    if (!r.ok) {
      error = r.error;
      return false;
    }
    items.clear();
    size_t start = 0;
    while (start < body.size()) {
      size_t end = body.find('\n', start);
      if (end == std::string::npos) end = body.size();
      std::string line = body.substr(start, end - start);
      start = end + 1;
      if (line.size() < 3 || line[1] != '\t') continue;

      Item item;
      item.directory = line[0] == 'D';
      std::string rest = line.substr(2);
      if (!item.directory) {
        size_t tab = rest.rfind('\t');
        if (tab != std::string::npos) {
          item.size = strtoull(rest.c_str() + tab + 1, nullptr, 10);
          rest.resize(tab);
        }
      }
      if (rest.empty()) continue;
      item.name = fromUtf8(rest);
      item.key = key.empty() ? rest : key + "/" + rest;
      items.push_back(std::move(item));
    }
    return true;
  }

  http::Result download(const std::string& key, const std::wstring& file) override {
    return http::download(request(L"file", key), file);
  }

 private:
  const std::wstring url_;
  const std::wstring token_;

  http::Request request(const wchar_t* route, const std::string& path) const {
    http::Request req;
    req.url = url_ + L"/music/" + route + L"?path=" + http::encode(fromUtf8(path));
    req.headers = L"Authorization: Bearer " + token_ + L"\r\n";
    return req;
  }
};

}  // namespace

std::shared_ptr<Source> createServer(const SourceSettings& settings) {
  if (!settings.serverEnabled()) return nullptr;
  return std::make_shared<ServerSource>(settings);
}

}  // namespace mod::sources

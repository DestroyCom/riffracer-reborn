#include "network_config.h"

#include <cctype>

#include "json.h"

namespace mod::network {

namespace {

bool rewriteUrl(json::Value& url, const std::string& prefix) {
  if (!url.isString()) return false;
  const std::string& u = url.string;
  if (u.rfind(prefix, 0) == 0) return false;
  if (u.rfind("http://", 0) != 0 && u.rfind("https://", 0) != 0) return false;
  url.string = prefix + percentEncode(u);
  return true;
}

bool rewriteFiles(json::Value& v, const std::string& prefix) {
  bool changed = false;
  if (v.isObject()) {
    if (v["__type"].str() == "File") {
      if (json::Value* url = v.find("url")) changed |= rewriteUrl(*url, prefix);
    }
    for (auto& member : v.object) changed |= rewriteFiles(member.second, prefix);
  } else if (v.isArray()) {
    for (auto& item : v.array) changed |= rewriteFiles(item, prefix);
  }
  return changed;
}

}  // namespace

std::string percentEncode(const std::string& s) {
  static const char hex[] = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : s) {
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += static_cast<char>(c);
    } else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 15];
    }
  }
  return out;
}

std::string rewriteFileUrls(const std::string& body, unsigned port) {
  json::Value v;
  std::string error;
  if (!json::parse(body, v, error)) return body;
  const std::string prefix = "http://127.0.0.1:" + std::to_string(port) + "/_file?u=";
  bool changed = false;
  // Answer of an upload: {"name":..., "url":...} and nothing else.
  if (v.isObject() && v.object.size() == 2 && v["name"].isString() && v["url"].isString()) {
    changed = rewriteUrl(*v.find("url"), prefix);
  } else {
    changed = rewriteFiles(v, prefix);
  }
  return changed ? json::write(v) : body;
}

}  // namespace mod::network

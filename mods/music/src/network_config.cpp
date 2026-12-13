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

bool answered(const ProbeResult& probe) {
  if (!probe.sent || probe.status != 200) return false;
  json::Value v;
  std::string error;
  return json::parse(probe.body, v, error) && v["results"].isArray();
}

int chooseServer(const NetworkSettings& settings, const std::vector<ProbeResult>& probes) {
  if (settings.offlineOnly) return -1;
  for (size_t i = 0; i < settings.servers.size() && i < probes.size(); ++i) {
    if (answered(probes[i])) return static_cast<int>(i);
  }
  return settings.offline ? -1 : -2;
}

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

std::string percentDecode(const std::string& in, bool plus) {
  auto hex = [](char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  std::string out;
  for (size_t i = 0; i < in.size(); ++i) {
    if (in[i] == '%' && i + 2 < in.size() && hex(in[i + 1]) >= 0 && hex(in[i + 2]) >= 0) {
      out += static_cast<char>(hex(in[i + 1]) * 16 + hex(in[i + 2]));
      i += 2;
    } else {
      out += (plus && in[i] == '+') ? ' ' : in[i];
    }
  }
  return out;
}

}  // namespace mod::network

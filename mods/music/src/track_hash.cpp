#include "track_hash.h"

#include "json.h"
#include "network_config.h"

namespace mod::trackhash {

namespace {

using json::Value;

const char kField[] = "AudioSha256";

bool needsHash(const Value& where) {
  if (!where.isObject() || where.find(kField)) return false;
  if (!where.find("TitleStripped") && !where.find("Title")) return false;
  const Value* artist = where.find("Artist");
  return !artist || artist->isNull() || (artist->isString() && artist->string.empty());
}

}  // namespace

std::string addAudioHash(const std::string& createBody, const std::string& sha) {
  Value body;
  std::string error;
  if (sha.empty() || !json::parse(createBody, body, error) || !body.isObject() || body.find(kField)) return createBody;
  body.set(kField, Value::ofString(sha));
  return json::write(body);
}

std::string lookupWithHash(const std::string& whereJson, const std::string& sha) {
  Value where;
  std::string error;
  if (sha.empty() || !json::parse(whereJson, where, error) || !needsHash(where)) return whereJson;
  where.set(kField, Value::ofString(sha));
  return json::write(where);
}

void applyToRequest(const std::string& method, const std::string& path, std::string& query, std::string& body,
                    const std::function<std::string()>& sha) {
  if (path != "/classes/Track") return;
  bool asked = false;
  std::string value;
  auto hash = [&]() -> const std::string& {
    if (!asked) value = sha();
    asked = true;
    return value;
  };
  std::string error;
  if (method == "GET") {
    std::string out;
    size_t start = 0;
    bool changed = false;
    while (start <= query.size()) {
      size_t end = query.find('&', start);
      if (end == std::string::npos) end = query.size();
      std::string pair = query.substr(start, end - start);
      if (pair.rfind("where=", 0) == 0) {
        Value where;
        const std::string decoded = network::percentDecode(pair.substr(6), true);
        if (json::parse(decoded, where, error) && needsHash(where) && !hash().empty()) {
          pair = "where=" + network::percentEncode(lookupWithHash(decoded, hash()));
          changed = true;
        }
      }
      out += (start ? "&" : "") + pair;
      start = end + 1;
    }
    if (changed) query = out;
    return;
  }
  if (method != "POST") return;
  Value v;
  if (!json::parse(body, v, error) || !v.isObject()) return;
  if (v["_method"].str() == "GET") {
    Value* where = v.find("where");
    if (!where) return;
    if (where->isString()) {
      Value parsed;
      if (!json::parse(where->string, parsed, error) || !needsHash(parsed) || hash().empty()) return;
      *where = Value::ofString(lookupWithHash(where->string, hash()));
    } else {
      if (!needsHash(*where) || hash().empty()) return;
      where->set(kField, Value::ofString(hash()));
    }
    body = json::write(v);
    return;
  }
  if (!v.find(kField) && !hash().empty()) body = addAudioHash(body, hash());
}

}  // namespace mod::trackhash

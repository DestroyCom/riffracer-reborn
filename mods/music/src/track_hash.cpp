#include "track_hash.h"

#include <vector>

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

std::string filterLookup(const std::string& responseBody, const std::string& sha) {
  Value body;
  std::string error;
  if (sha.empty() || !json::parse(responseBody, body, error) || !body.isObject()) return responseBody;
  Value* results = body.find("results");
  if (!results || !results->isArray()) return responseBody;
  std::vector<Value> same, unhashed;
  for (const Value& track : results->array) {
    const Value* hash = track.isObject() ? track.find(kField) : nullptr;
    if (!hash || hash->isNull() || (hash->isString() && hash->string.empty())) {
      unhashed.push_back(track);
    } else if (hash->isString() && hash->string == sha) {
      same.push_back(track);
    }
  }
  if (same.size() + unhashed.size() == results->array.size() && (same.empty() || unhashed.empty())) {
    return responseBody;  // nothing dropped, nothing to reorder
  }
  same.insert(same.end(), unhashed.begin(), unhashed.end());
  results->array = std::move(same);
  return json::write(body);
}

std::string applyToRequest(const std::string& method, const std::string& path, const std::string& query,
                           std::string& body, const std::function<std::string()>& sha) {
  if (path != "/classes/Track") return "";
  std::string error;
  Value where;
  if (method == "GET") {
    size_t start = 0;
    while (start <= query.size()) {
      size_t end = query.find('&', start);
      if (end == std::string::npos) end = query.size();
      const std::string pair = query.substr(start, end - start);
      if (pair.rfind("where=", 0) == 0 && json::parse(network::percentDecode(pair.substr(6), true), where, error) &&
          needsHash(where)) {
        return sha();
      }
      start = end + 1;
    }
    return "";
  }
  if (method != "POST") return "";
  Value v;
  if (!json::parse(body, v, error) || !v.isObject()) return "";
  if (v["_method"].str() == "GET") {
    const Value* w = v.find("where");
    if (!w) return "";
    if (w->isString()) return json::parse(w->string, where, error) && needsHash(where) ? sha() : "";
    return needsHash(*w) ? sha() : "";
  }
  if (!v.find(kField)) {
    const std::string value = sha();
    if (!value.empty()) body = addAudioHash(body, value);
  }
  return "";
}

}  // namespace mod::trackhash

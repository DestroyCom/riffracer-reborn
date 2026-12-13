#include "parse_store.h"

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <optional>

#include "network_config.h"
#include "parse_query.h"

namespace mod::parse {

namespace {

using json::Value;

const char* const kUserClass = "_User";
const char* const kTrackClass = "Track";
const char* const kMetaFile = "_meta.json";

struct ParseError {
  unsigned status;
  int code;
  std::string message;
};

ParseError notFound() { return {404, 101, "Object not found."}; }

Value errorBody(int code, const std::string& message) {
  Value v = Value::emptyObject();
  v.set("code", Value::ofNumber(code));
  v.set("error", Value::ofString(message));
  return v;
}

std::string decode(const std::string& in, bool plus) { return network::percentDecode(in, plus); }

// Query string as a JSON object of strings (the shape findObjects takes from a body too).
Value queryParams(const std::string& query) {
  Value params = Value::emptyObject();
  size_t start = 0;
  while (start <= query.size()) {
    size_t end = query.find('&', start);
    if (end == std::string::npos) end = query.size();
    const std::string pair = query.substr(start, end - start);
    if (!pair.empty()) {
      const size_t eq = pair.find('=');
      const std::string key = decode(pair.substr(0, eq), true);
      const std::string value = eq == std::string::npos ? "" : decode(pair.substr(eq + 1), true);
      params.set(key, Value::ofString(value));
    }
    start = end + 1;
  }
  return params;
}

std::vector<std::string> segments(const std::string& path) {
  std::vector<std::string> out;
  size_t start = 0;
  while (start < path.size()) {
    size_t end = path.find('/', start);
    if (end == std::string::npos) end = path.size();
    if (end > start) out.push_back(decode(path.substr(start, end - start), false));
    start = end + 1;
  }
  return out;
}

Value parseBody(const std::string& body) {
  if (body.find_first_not_of(" \t\r\n") == std::string::npos) return Value::emptyObject();
  Value v;
  std::string error;
  if (json::parse(body, v, error) && v.isObject()) return v;
  throw ParseError{400, 107, "Invalid JSON."};
}

// Class names become file names: letters, digits and "_" only; "_" first is reserved
// (_User, _meta) except for the user class.
bool validClass(const std::string& cls) {
  if (cls.empty() || cls.size() > 64) return false;
  for (char c : cls) {
    const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    if (!ok) return false;
  }
  // The game registers its installation at startup (_Installation), as the server accepts.
  return cls[0] != '_' || cls == kUserClass || cls == "_Installation";
}

std::string className(const std::string& name) {
  const std::string cls = (name == "_User" || name == "users") ? kUserClass : name;
  if (!validClass(cls)) throw ParseError{400, 103, "Invalid class name."};
  return cls;
}

bool fixedClass(const std::string& cls) { return cls == "Configuration" || cls == "Version" || cls == "News"; }

std::string safeFileName(const std::string& name) {
  std::string out;
  for (char c : name) {
    const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
                    c == '_' || c == '-';
    out += ok ? c : '_';
    if (out.size() == 100) break;
  }
  return out.empty() ? "file" : out;
}

// Stored names of uploaded files: generated as <id>_<safe name>, never a path.
bool validStoredName(const std::string& name) {
  if (name.empty() || name.size() > 128 || name[0] == '.') return false;
  for (char c : name) {
    const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
                    c == '_' || c == '-';
    if (!ok) return false;
  }
  return true;
}

// File URLs of this store point to the relay's port at upload time; the port can change
// between launches (next free one), so they are rebuilt from the current address. Only the
// files this store holds (`owned`): a URL of another local service is left as it is.
void rebaseFiles(Value& v, const std::string& base, const std::function<bool(const std::string&)>& owned) {
  if (v.isObject()) {
    if (v["__type"].str() == "File") {
      if (Value* url = v.find("url"); url && url->isString() && url->string.rfind("http://127.0.0.1:", 0) == 0) {
        static const std::string kPrefix = "/files/data/";
        const size_t at = url->string.find(kPrefix);
        if (at != std::string::npos && owned(url->string.substr(at + kPrefix.size()))) {
          url->string = base + url->string.substr(at);
        }
      }
    }
    for (auto& member : v.object) rebaseFiles(member.second, base, owned);
  } else if (v.isArray()) {
    for (auto& item : v.array) rebaseFiles(item, base, owned);
  }
}

// Removes internal fields (password hash, sessions) from an object sent to the game.
Value visible(const Value& object) {
  Value out = Value::emptyObject();
  for (const auto& member : object.object)
    if (member.first.empty() || member.first[0] != '_') out.object.push_back(member);
  return out;
}

const Value* parseJsonParam(const Value* value, Value& storage, const char* name) {
  if (!value || value->isNull() || (value->isString() && value->string.empty())) return nullptr;
  if (!value->isString()) return value;
  std::string error;
  if (!json::parse(value->string, storage, error)) throw ParseError{400, 102, std::string("Invalid ") + name + "."};
  return &storage;
}

std::optional<long> numberParam(const Value* value) {
  if (!value || value->isNull()) return std::nullopt;
  if (value->isNumber()) return static_cast<long>(value->number);
  if (value->isString()) {
    char* end = nullptr;
    const long n = std::strtol(value->string.c_str(), &end, 10);
    if (end != value->string.c_str()) return n;
  }
  return std::nullopt;
}

bool truthy(const Value* value) {
  if (!value) return false;
  if (value->isBool()) return value->boolean;
  if (value->isNumber()) return value->number == 1;
  return value->isString() && (value->string == "1" || value->string == "true");
}

// Days since 1970-01-01 to a civil date (Howard Hinnant's algorithm).
void civil(int64_t days, int& y, unsigned& m, unsigned& d) {
  days += 719468;
  const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
  const unsigned doe = static_cast<unsigned>(days - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp < 10 ? mp + 3 : mp - 9;
  y = static_cast<int>(yoe + era * 400) + (m <= 2 ? 1 : 0);
}

int64_t floorDiv(int64_t a, int64_t b) { return a / b - ((a % b != 0) && ((a < 0) != (b < 0)) ? 1 : 0); }

const int64_t kDayMs = 86400000;

Value fixedResponse(const std::string& cls) {
  Value v;
  std::string error;
  if (cls == "Configuration") {
    json::parse(
        R"({"results":[{"objectId":"ITz5K79wcQ","createdAt":"2015-08-27T16:48:23.993Z",)"
        R"("updatedAt":"2015-10-06T15:37:10.761Z","RegionGroup":"Default","OnTrackCoinValue":10,)"
        R"("TrackConversionCost":0,"ShareScoreCoinReward":200,"WatchAdCoinReward":200,"TrackCreatorCoinReward":100}]})",
        v, error);
  } else if (cls == "Version") {
    json::parse(
        R"({"results":[{"objectId":"BoJMZ1TQJZ","createdAt":"2015-02-10T20:50:24.164Z",)"
        R"("updatedAt":"2015-02-10T21:05:53.214Z","Ver":100}]})",
        v, error);
  } else {
    // The game's font has no accents everywhere: plain ASCII, as the Reborn server does.
    const std::string title = "Offline mode";
    const std::string text =
        "No game server answered, so Riff Racer runs offline on this PC: your tracks, scores and ghosts "
        "stay here. The Riff Racer Reborn mod tries the servers again at the next launch.";
    const std::string titleFr = "Mode hors ligne";
    const std::string textFr =
        "Aucun serveur de jeu n'a repondu : Riff Racer tourne hors ligne sur ce PC, vos pistes, scores et "
        "fantomes restent ici. Le mod Riff Racer Reborn reessaie les serveurs au prochain lancement.";
    Value news = Value::emptyObject();
    news.set("objectId", Value::ofString("RiffRacerRebornNews"));
    news.set("createdAt", Value::ofString("2000-01-01T00:00:00.000Z"));
    news.set("updatedAt", Value::ofString("2000-01-01T00:00:00.000Z"));
    news.set("Status", Value::ofString("Active"));
    news.set("Pinned", Value::ofBool(true));
    news.set("ID", Value::ofNumber(16));
    for (const char* lang : {"en", "fr", "de", "es", "it", "ru"}) {
      const bool fr = std::string(lang) == "fr";
      news.set(lang, Value::ofString(fr ? textFr : text));
      news.set(std::string(lang) + "Title", Value::ofString(fr ? titleFr : title));
    }
    v = Value::emptyObject();
    Value results = Value::emptyArray();
    results.array.push_back(news);
    v.set("results", results);
  }
  return v;
}

}  // namespace

std::string isoDate(int64_t ms) {
  const int64_t days = floorDiv(ms, kDayMs);
  const int64_t rest = ms - days * kDayMs;
  int y;
  unsigned m, d;
  civil(days, y, m, d);
  char buffer[40];
  std::snprintf(buffer, sizeof buffer, "%04d-%02u-%02uT%02d:%02d:%02d.%03dZ", y, m, d, static_cast<int>(rest / 3600000),
                static_cast<int>(rest / 60000 % 60), static_cast<int>(rest / 1000 % 60), static_cast<int>(rest % 1000));
  return buffer;
}

Store::Store(std::string dir, std::string baseUrl, FileAccess files,
             std::function<std::string(const std::string&, const std::string&)> hashPassword)
    : dir_(std::move(dir)),
      baseUrl_(std::move(baseUrl)),
      files_(std::move(files)),
      hash_(std::move(hashPassword)),
      random_(std::random_device{}()) {}

std::vector<Value>& Store::objects(const std::string& cls) {
  auto found = classes_.find(cls);
  if (found != classes_.end()) return found->second;
  const std::string path = dir_ + cls + ".json";
  auto text = files_.read(path);
  if (!text && files_.exists && files_.exists(path)) throw ParseError{500, 1, "Cannot read the offline data."};
  std::vector<Value>& list = classes_[cls];
  if (text) {
    Value v;
    std::string error;
    if (json::parse(*text, v, error) && v.isArray()) {
      for (auto& item : v.array)
        if (item.isObject() && item["objectId"].isString()) list.push_back(std::move(item));
    } else {
      // Kept aside rather than overwritten at the next save: the player may want it back.
      files_.rename(path, path + ".bad");
    }
  }
  return list;
}

bool Store::save(const std::string& cls) {
  Value array = Value::emptyArray();
  array.array = objects(cls);
  return files_.write(dir_ + cls + ".json", json::write(array));
}

void Store::commit(const std::string& cls, std::vector<Value>&& backup) {
  if (save(cls)) return;
  objects(cls) = std::move(backup);
  throw ParseError{500, 1, "Cannot save the offline data."};
}

std::string Store::newId() {
  static const char kChars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
  std::string id;
  for (int i = 0; i < 10; ++i) id += kChars[random_() % 62];
  return id;
}

// Daily and weekly play counters of tracks (port of counters.ts): reset when their UTC
// period ends, weeks start on Monday, the last reset is kept in _meta.json.
void Store::resetCounters(int64_t nowMs) {
  const int64_t days = floorDiv(nowMs, kDayMs);
  const int64_t weekday = ((days + 4) % 7 + 7) % 7;  // 0 = Sunday (1970-01-01 was a Thursday)
  const int64_t monday = days - (weekday + 6) % 7;
  const std::pair<const char*, std::string> periods[] = {
      {"plays.daily", isoDate(days * kDayMs).substr(0, 10)},
      {"plays.weekly", isoDate(monday * kDayMs).substr(0, 10)},
  };
  const char* fields[] = {"PlaysDaily", "PlaysWeekly"};

  Value meta = Value::emptyObject();
  auto metaText = files_.read(dir_ + kMetaFile);
  // Unreadable but there: taken as missing, the counters would never be reset again.
  if (!metaText && files_.exists && files_.exists(dir_ + kMetaFile)) {
    throw ParseError{500, 1, "Cannot read the offline data."};
  }
  if (auto& text = metaText) {
    Value v;
    std::string error;
    if (json::parse(*text, v, error) && v.isObject()) meta = v;
  }
  bool metaChanged = false, tracksChanged = false;
  std::optional<std::vector<Value>> backup;  // counters before the reset, copied on the first change
  for (int i = 0; i < 2; ++i) {
    const Value* last = meta.find(periods[i].first);
    if (last && last->isString() && last->string == periods[i].second) continue;
    const bool firstStart = !last;
    meta.set(periods[i].first, Value::ofString(periods[i].second));
    metaChanged = true;
    if (firstStart) continue;  // nothing to reset, the current period has just begun
    for (auto& track : objects(kTrackClass)) {
      Value* field = track.find(fields[i]);
      if (field && field->isNumber() && field->number == 0) continue;
      if (!backup) backup = objects(kTrackClass);
      track.set(fields[i], Value::ofNumber(0));
      track.set("updatedAt", Value::ofString(isoDate(nowMs)));
      tracksChanged = true;
    }
  }
  // The period is marked done only once the tracks are saved: otherwise it is tried again
  // (commit restores the counters and fails the request). When the mark itself cannot be
  // written, the request fails too, so that no play is counted before the reset is recorded;
  // the next request finds the counters at zero and only writes the mark.
  if (tracksChanged) commit(kTrackClass, std::move(*backup));
  if (metaChanged && !files_.write(dir_ + kMetaFile, json::write(meta))) {
    throw ParseError{500, 1, "Cannot save the offline data."};
  }
}

Value Store::findObjects(const std::string& cls, const Value& params) {
  if (fixedClass(cls)) return fixedResponse(cls);
  Value whereStorage;
  FindOptions options;
  options.where = parseJsonParam(params.find("where"), whereStorage, "where");
  if (const Value* order = params.find("order"); order && order->isString()) options.order = order->string;
  options.limit = numberParam(params.find("limit"));
  options.skip = numberParam(params.find("skip"));
  if (const Value* keys = params.find("keys"); keys && keys->isString()) options.keys = keys->string;
  options.count = truthy(params.find("count"));
  std::vector<const Value*> all;
  for (const auto& object : objects(cls)) all.push_back(&object);
  Value result = find(all, options);
  if (Value* results = result.find("results"))
    for (auto& object : results->array) object = visible(object);
  return result;
}

Value Store::createObject(const std::string& cls, const Value& body, int64_t nowMs, unsigned& status) {
  status = 201;
  if (cls == kUserClass) return signup(body, nowMs);
  Value fields = Value::emptyObject();
  applyUpdate(fields, body);
  Value object = Value::emptyObject();
  object.set("objectId", Value::ofString(newId()));
  object.set("createdAt", Value::ofString(isoDate(nowMs)));
  object.set("updatedAt", Value::ofString(isoDate(nowMs)));
  for (const auto& member : fields.object)
    if (member.first != "objectId" && member.first != "createdAt" && member.first != "updatedAt")
      object.object.push_back(member);
  std::vector<Value> backup = objects(cls);
  objects(cls).push_back(object);
  commit(cls, std::move(backup));
  Value out = Value::emptyObject();
  out.set("objectId", object["objectId"]);
  out.set("createdAt", object["createdAt"]);
  return out;
}

Value Store::updateObject(const std::string& cls, const std::string& id, const Value& original,
                          const std::string& token, int64_t nowMs) {
  Value body = original;
  Value* object = nullptr;
  for (auto& candidate : objects(cls))
    if (candidate["objectId"].str() == id) object = &candidate;
  if (!object) throw notFound();
  if (cls == kUserClass) {
    const Value* user = sessionUser(token);
    if (!user || (*user)["objectId"].str() != id) throw ParseError{403, 206, "Cannot modify user."};
  }
  // The whole update is applied to a copy: a rejected one changes nothing.
  Value staged = *object;
  if (cls == kUserClass) {
    if (const Value* password = body.find("password"); password && password->isString()) {
      char salt[33];
      for (int i = 0; i < 32; ++i) salt[i] = "0123456789abcdef"[random_() % 16];
      salt[32] = 0;
      staged.set("_hashed_password", Value::ofString(std::string(salt) + ":" + hash_(password->string, salt)));
    }
    body.erase("password");
  }
  applyUpdate(staged, body);
  staged.set("updatedAt", Value::ofString(isoDate(nowMs)));
  Value response = Value::emptyObject();
  response.set("updatedAt", staged["updatedAt"]);
  // The new value of incremented fields, as Parse returns it.
  for (const auto& member : body.object)
    if (member.second.isObject() && member.second["__op"].str() == "Increment")
      response.set(member.first, staged[member.first.c_str()]);
  std::vector<Value> backup = objects(cls);
  *object = std::move(staged);
  commit(cls, std::move(backup));
  return response;
}

Value Store::deleteObject(const std::string& cls, const std::string& id) {
  if (cls == kUserClass) throw ParseError{403, 206, "Cannot delete user."};
  auto& list = objects(cls);
  for (auto it = list.begin(); it != list.end(); ++it) {
    if ((*it)["objectId"].str() == id) {
      std::vector<Value> backup = list;
      list.erase(it);
      commit(cls, std::move(backup));
      return Value::emptyObject();
    }
  }
  throw notFound();
}

Value* Store::sessionUser(const std::string& token) {
  if (token.empty()) return nullptr;
  for (auto& user : objects(kUserClass))
    for (const auto& session : user["_sessions"].array)
      if (session.str() == token) return &user;
  return nullptr;
}

Value Store::withSession(Value& user, int64_t nowMs) {
  std::string token = "r:";
  for (int i = 0; i < 32; ++i) token += "0123456789abcdef"[random_() % 16];
  std::vector<Value> backup = objects(kUserClass);
  Value sessions = Value::emptyArray();
  const auto& old = user["_sessions"].array;
  for (size_t i = old.size() > 9 ? old.size() - 9 : 0; i < old.size(); ++i) sessions.array.push_back(old[i]);
  sessions.array.push_back(Value::ofString(token));
  user.set("_sessions", sessions);
  user.set("updatedAt", Value::ofString(isoDate(nowMs)));
  Value out = visible(user);
  commit(kUserClass, std::move(backup));
  out.set("sessionToken", Value::ofString(token));
  return out;
}

Value Store::signup(const Value& body, int64_t nowMs) {
  const std::string username = body["username"].str();
  const std::string password = body["password"].str();
  if (username.empty()) throw ParseError{400, 200, "Missing username."};
  if (password.empty()) throw ParseError{400, 201, "Missing password."};
  for (const auto& user : objects(kUserClass))
    if (user["username"].str() == username) throw ParseError{400, 202, "Account already exists for this username."};
  Value fields = Value::emptyObject();
  applyUpdate(fields, body);
  fields.erase("password");
  char salt[33];
  for (int i = 0; i < 32; ++i) salt[i] = "0123456789abcdef"[random_() % 16];
  salt[32] = 0;
  Value user = Value::emptyObject();
  user.set("objectId", Value::ofString(newId()));
  user.set("createdAt", Value::ofString(isoDate(nowMs)));
  user.set("updatedAt", Value::ofString(isoDate(nowMs)));
  for (const auto& member : fields.object)
    if (member.first != "objectId" && member.first != "createdAt" && member.first != "updatedAt" &&
        member.first != "username" && member.first.rfind('_', 0) != 0)
      user.object.push_back(member);
  user.set("username", Value::ofString(username));
  user.set("_hashed_password", Value::ofString(std::string(salt) + ":" + hash_(password, salt)));
  auto& users = objects(kUserClass);
  users.push_back(user);
  Value withToken;
  try {
    withToken = withSession(users.back(), nowMs);
  } catch (...) {
    objects(kUserClass).pop_back();  // not saved: the account is not created
    throw;
  }
  Value out = Value::emptyObject();
  out.set("objectId", user["objectId"]);
  out.set("createdAt", user["createdAt"]);
  out.set("sessionToken", withToken["sessionToken"]);
  return out;
}

Value Store::login(const std::string& username, const std::string& password, int64_t nowMs) {
  for (auto& user : objects(kUserClass)) {
    if (user["username"].str() != username) continue;
    const std::string stored = user["_hashed_password"].str();
    const size_t colon = stored.find(':');
    if (colon == std::string::npos) break;
    const std::string expected = stored.substr(colon + 1);
    const std::string actual = hash_(password, stored.substr(0, colon));
    unsigned diff = actual.size() != expected.size();
    for (size_t i = 0; i < actual.size() && i < expected.size(); ++i) diff |= actual[i] ^ expected[i];
    if (diff) break;
    return withSession(user, nowMs);
  }
  throw ParseError{404, 101, "Invalid username/password."};
}

HttpResponse Store::handle(const HttpRequest& request, int64_t nowMs) {
  HttpResponse response;
  auto json = [&](unsigned status, const Value& v) {
    Value out = v;
    rebaseFiles(out, baseUrl_, [this](const std::string& name) {
      return validStoredName(name) && (!files_.exists || files_.exists(dir_ + "files/" + name));
    });
    response.status = status;
    response.body = json::write(out);
  };
  try {
    resetCounters(nowMs);
    const std::vector<std::string> parts = segments(request.path);
    const std::string& method = request.method;
    const size_t n = parts.size();
    const std::string first = n ? parts[0] : "";

    if (first == "files" && n == 2 && method == "POST") {
      const std::string stored = newId() + "_" + safeFileName(parts[1]);
      if (!files_.write(dir_ + "files/" + stored, request.body)) throw ParseError{500, 1, "Cannot store the file."};
      Value out = Value::emptyObject();
      out.set("name", Value::ofString(stored));
      out.set("url", Value::ofString(baseUrl_ + "/files/data/" + stored));
      json(201, out);
      return response;
    }
    if (first == "files" && n == 3 && parts[1] == "data" && method == "GET") {
      const std::string& name = parts[2];
      std::optional<std::string> data;
      if (validStoredName(name)) data = files_.read(dir_ + "files/" + name);
      if (!data) throw ParseError{404, 101, "File not found."};
      response.body = std::move(*data);
      response.contentType = "application/octet-stream";
      return response;
    }
    if (first == "events") {
      json(200, Value::emptyObject());
      return response;
    }

    if (first == "users" && n == 1 && method == "POST") {
      json(201, signup(parseBody(request.body), nowMs));
      return response;
    }
    if (first == "login" && n == 1 && (method == "GET" || method == "POST")) {
      const Value params = method == "GET" ? queryParams(request.query) : parseBody(request.body);
      json(200, login(params["username"].str(), params["password"].str(), nowMs));
      return response;
    }
    if (first == "logout" && n == 1 && method == "POST") {
      if (Value* user = sessionUser(request.sessionToken)) {
        Value kept = Value::emptyArray();
        for (const auto& t : (*user)["_sessions"].array)
          if (t.str() != request.sessionToken) kept.array.push_back(t);
        std::vector<Value> backup = objects(kUserClass);
        user->set("_sessions", kept);
        commit(kUserClass, std::move(backup));
      }
      json(200, Value::emptyObject());
      return response;
    }
    if (first == "users" && n == 2 && parts[1] == "me" && method == "GET") {
      Value* user = sessionUser(request.sessionToken);
      if (!user) throw ParseError{400, 209, "Invalid session token."};
      Value out = visible(*user);
      out.set("sessionToken", Value::ofString(request.sessionToken));
      json(200, out);
      return response;
    }

    if (first == "batch" && n == 1 && method == "POST") {
      const Value body = parseBody(request.body);
      const Value* requests = body.find("requests");
      if (!requests || !requests->isArray()) throw ParseError{400, 107, "Invalid batch."};
      Value results = Value::emptyArray();
      for (const auto& r : requests->array) {
        Value item = Value::emptyObject();
        try {
          const std::string path = r["path"].str();
          const size_t at = path.find("classes/");
          if (at == std::string::npos) throw ParseError{400, 107, "Unsupported batch path " + path};
          const std::vector<std::string> rest = segments(path.substr(at + 8, path.find('?', at) - (at + 8)));
          if (rest.empty() || rest.size() > 2) throw ParseError{400, 107, "Unsupported batch path " + path};
          const std::string cls = className(rest[0]);
          const Value* itemBody = r.find("body");
          const Value empty = Value::emptyObject();
          const Value& b = itemBody && itemBody->isObject() ? *itemBody : empty;
          std::string m = r["method"].str();
          for (char& c : m) c = static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
          unsigned status = 200;
          if (m == "POST" && rest.size() == 1) item.set("success", createObject(cls, b, nowMs, status));
          else if (m == "PUT" && rest.size() == 2) item.set("success", updateObject(cls, rest[1], b, request.sessionToken, nowMs));
          else if (m == "DELETE" && rest.size() == 2) item.set("success", deleteObject(cls, rest[1]));
          else throw ParseError{400, 107, "Unsupported batch operation " + m + " " + path};
        } catch (const ParseError& e) {
          item.set("error", errorBody(e.code, e.message));
        } catch (const QueryError& e) {
          item.set("error", errorBody(102, e.message));
        }
        results.array.push_back(item);
      }
      json(200, results);
      return response;
    }

    // Objects: /classes/<class>[/<id>], and /users[/<id>] for the user class.
    std::string cls, id;
    if (first == "classes" && (n == 2 || n == 3)) {
      cls = className(parts[1]);
      if (n == 3) id = parts[2];
    } else if (first == "users" && (n == 1 || n == 2)) {
      cls = kUserClass;
      if (n == 2) id = parts[1];
    } else {
      throw ParseError{404, 101, "Not found."};
    }

    if (id.empty() && method == "GET") {
      json(200, findObjects(cls, queryParams(request.query)));
    } else if (id.empty() && method == "POST") {
      const Value body = parseBody(request.body);
      if (body["_method"].str() == "GET") {
        json(200, findObjects(cls, body));
      } else if (fixedClass(cls)) {
        Value out = Value::emptyObject();
        out.set("objectId", Value::ofString(newId()));
        out.set("createdAt", Value::ofString(isoDate(nowMs)));
        json(201, out);
      } else {
        unsigned status = 201;
        Value out = createObject(cls, body, nowMs, status);
        json(status, out);
      }
    } else if (!id.empty() && method == "GET") {
      for (const auto& object : objects(cls)) {
        if (object["objectId"].str() == id) {
          json(200, visible(object));
          return response;
        }
      }
      throw notFound();
    } else if (!id.empty() && method == "PUT") {
      json(200, updateObject(cls, id, parseBody(request.body), request.sessionToken, nowMs));
    } else if (!id.empty() && method == "DELETE" && first == "classes") {
      json(200, deleteObject(cls, id));
    } else {
      throw ParseError{404, 101, "Not found."};
    }
  } catch (const ParseError& e) {
    response.contentType = "application/json; charset=utf-8";
    json(e.status, errorBody(e.code, e.message));
  } catch (const QueryError& e) {
    response.contentType = "application/json; charset=utf-8";
    json(400, errorBody(102, e.message));
  }
  return response;
}

}  // namespace mod::parse

// Unit tests of the platform-independent parts of the mod (JSON reader, file names, YouTube data).
// Native build:
//   g++ -std=c++17 -Isrc test/unit.cpp src/json.cpp src/names.cpp src/youtube_data.cpp -o unit && ./unit

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <string>
#include <vector>

#include "json.h"
#include "names.h"
#include "parse_octane.h"
#include "parse_query.h"
#include "network_config.h"
#include "parse_store.h"
#include "track_hash.h"
#include "audio_info.h"
#include "youtube_data.h"

static int g_failures = 0;
#define CHECK(cond, what)                                   \
  do {                                                      \
    if (!(cond)) {                                          \
      ++g_failures;                                         \
      printf("FAIL - %s (line %d)\n", what, __LINE__);      \
    } else {                                                \
      printf("ok   - %s\n", what);                          \
    }                                                       \
  } while (0)

using mod::json::Value;

// Synthetic ParseOctane.dll: the address slot between its neighbouring strings.
static std::string fakeParseOctane(const std::string& url, bool withAfter = true) {
  std::string slot = url;
  slot.resize(32, '\0');
  return std::string("MZ\x90\0junk", 8) + std::string("system\0\0", 8) + slot +
         (withAfter ? std::string("User\0", 5) : std::string("Xser\0", 5)) + "more junk";
}

static void parseOctaneTests() {
  CHECK(!mod::parseoctane::findSlot(std::string("system\0\0http", 12)), "slot: truncated file rejected");
  namespace po = mod::parseoctane;
  std::string dll = fakeParseOctane("https://parseapi.back4app.com");
  const size_t size = dll.size();
  CHECK(po::findSlot(dll).has_value(), "original DLL: slot found");
  CHECK(po::patch(dll, "http://127.0.0.1:5146"), "original DLL: patched");
  CHECK(po::readUrl(dll) == "http://127.0.0.1:5146", "patched address read back");
  CHECK(dll.size() == size, "size unchanged");
  CHECK(dll.substr(*po::findSlot(dll) + 21, 11) == std::string(11, '\0'), "rest of the slot zeroed");

  std::string other = fakeParseOctane("http://other.example.com:8080");
  CHECK(po::findSlot(other).has_value() && po::readUrl(other) == "http://other.example.com:8080",
        "already patched DLL: slot found from the markers");

  std::string none = "no markers here at all";
  CHECK(!po::findSlot(none).has_value(), "unknown file: no slot");
  CHECK(!po::patch(none, "http://127.0.0.1:5146") && none == "no markers here at all", "unknown file left untouched");

  std::string bad = fakeParseOctane("https://parseapi.back4app.com", false);
  CHECK(!po::findSlot(bad).has_value(), "unexpected layout: no slot");

  std::string again = fakeParseOctane("https://parseapi.back4app.com");
  CHECK(!po::patch(again, "http://abcdefghijklmnopqrst.ex:1"), "32-character address refused");
  CHECK(!po::patch(again, "http://a/b"), "address with a path refused");
  CHECK(po::readUrl(again) == "https://parseapi.back4app.com", "refused patch leaves the DLL unchanged");
}

static Value parsed(const std::string& text) {
  Value v;
  std::string error;
  if (!mod::json::parse(text, v, error)) printf("bad test JSON: %s\n", error.c_str());
  return v;
}

static bool where(const std::string& object, const std::string& condition) {
  return mod::parse::matches(parsed(object), parsed(condition));
}

static std::string ids(const Value& found) {
  std::string out;
  for (const Value& r : found["results"].array) out += r["objectId"].str() + ",";
  return out;
}

static void parseQueryTests() {
  using mod::json::write;
  CHECK(write(parsed(R"({"a":[1,2.5,-3,true,null,"x\"y"],"b":{}})")) == R"({"a":[1,2.5,-3,true,null,"x\"y"],"b":{}})",
        "json write round trip");
  CHECK(write(parsed("123456789012")) == "123456789012", "large integer written without exponent");
  Value obj = parsed(R"({"a":1})");
  obj.set("b", parsed("2"));
  obj.set("a", parsed("3"));
  obj.erase("b");
  CHECK(write(obj) == R"({"a":3})", "set replaces, erase removes");

  const std::string score = R"({"objectId":"s1","Score":500,"Name":"Bob","Tags":["a","b"],"Track":{"__type":"Pointer","className":"Track","objectId":"t1"},"Day":{"__type":"Date","iso":"2026-12-01T00:00:00.000Z"}})";
  CHECK(where(score, R"({"Name":"Bob"})") && !where(score, R"({"Name":"bob"})"), "equality is case-sensitive");
  CHECK(where(score, R"({"Tags":"a"})") && !where(score, R"({"Tags":"c"})"), "equality on an array means contains");
  CHECK(where(score, R"({"Score":{"$gt":100,"$lte":500}})") && !where(score, R"({"Score":{"$lt":500}})"),
        "$gt $lte $lt");
  CHECK(where(score, R"({"Score":{"$gte":500}})") && where(score, R"({"Score":{"$ne":1}})"), "$gte $ne");
  CHECK(where(score, R"({"Name":{"$in":["Al","Bob"]}})") && !where(score, R"({"Name":{"$nin":["Bob"]}})"),
        "$in $nin");
  CHECK(where(score, R"({"Tags":{"$all":["b","a"]}})") && !where(score, R"({"Tags":{"$all":["a","z"]}})"), "$all");
  CHECK(where(score, R"({"Name":{"$exists":true},"Gone":{"$exists":false}})"), "$exists");
  CHECK(where(score, R"({"Name":{"$regex":"^b","$options":"i"}})") && !where(score, R"({"Name":{"$regex":"^b"}})"),
        "$regex with options");
  CHECK(where(score, R"({"Track":{"__type":"Pointer","className":"Track","objectId":"t1"}})"), "pointer equality");
  CHECK(where(score, R"({"Day":{"$lt":{"__type":"Date","iso":"2026-12-02T00:00:00.000Z"}}})"), "date comparison");
  CHECK(where(score, R"({"$or":[{"Name":"Al"},{"Score":500}]})") && !where(score, R"({"$and":[{"Name":"Bob"},{"Score":1}]})"),
        "$or $and");
  CHECK(!where(score, R"({"Missing":{"$lt":5}})"), "comparison on a missing field fails");
  bool threw = false;
  try {
    where(score, R"({"Score":{"$near":1}})");
  } catch (const mod::parse::QueryError&) {
    threw = true;
  }
  CHECK(threw, "unknown operator rejected");

  std::vector<Value> rows;
  for (int i = 0; i < 120; ++i) {
    rows.push_back(parsed("{\"objectId\":\"o" + std::to_string(i) + "\",\"Score\":" + std::to_string(i % 3) +
                          ",\"N\":" + std::to_string(i) +
                          ",\"createdAt\":\"2026-01-01T00:00:00.000Z\",\"Big\":\"x\"}"));
  }
  std::vector<const Value*> all;
  for (const Value& r : rows) all.push_back(&r);
  mod::parse::FindOptions o;
  Value found = mod::parse::find(all, o);
  CHECK(found["results"].size() == 100 && found["count"].isNull(), "default limit 100, no count");
  Value w = parsed(R"({"Score":2})");
  o.where = &w;
  o.order = "-N";
  o.limit = 2;
  o.skip = 1;
  o.count = true;
  o.keys = "Score";
  found = mod::parse::find(all, o);
  CHECK(found["count"].num() == 40, "count of every match");
  CHECK(ids(found) == "o116,o113,", "order, skip and limit");
  CHECK(found["results"].at(0)["Big"].isNull() && found["results"].at(0)["Score"].num() == 2 &&
            !found["results"].at(0)["createdAt"].isNull(),
        "keys keep objectId, createdAt and updatedAt");
  mod::parse::FindOptions two;
  two.order = "Score,-objectId";
  two.limit = 1;
  CHECK(ids(mod::parse::find(all, two)) == "o99,", "order on two keys");

  Value object = parsed(R"({"objectId":"x","Plays":2,"List":["a"],"Gone":1})");
  mod::parse::applyUpdate(object, parsed(R"({"Plays":{"__op":"Increment","amount":3},"New":{"__op":"Increment"},)"
                                         R"("Gone":{"__op":"Delete"},"List":{"__op":"AddUnique","objects":["a","b"]},)"
                                         R"("objectId":"hack","_secret":1,"Name":"N"})"));
  CHECK(write(object) == R"({"objectId":"x","Plays":5,"List":["a","b"],"New":1,"Name":"N"})",
        "update operations");
  mod::parse::applyUpdate(object, parsed(R"({"List":{"__op":"Remove","objects":["a"]}})"));
  mod::parse::applyUpdate(object, parsed(R"({"List":{"__op":"Add","objects":["b"]}})"));
  CHECK(write(object["List"]) == R"(["b","b"])", "Remove then Add");
}

static void fileUrlTests() {
  using mod::network::rewriteFileUrls;
  CHECK(rewriteFileUrls(R"({"a":{"__type":"File","name":"n","url":"https://x.example/f/n"}})", 5146) ==
            R"({"a":{"__type":"File","name":"n","url":"http://127.0.0.1:5146/_file?u=https%3A%2F%2Fx.example%2Ff%2Fn"}})",
        "file objects point to the relay");
  CHECK(rewriteFileUrls(R"({"results":[{"G":{"__type":"File","url":"http://s/files/data/g"}}]})", 5146) ==
            R"({"results":[{"G":{"__type":"File","url":"http://127.0.0.1:5146/_file?u=http%3A%2F%2Fs%2Ffiles%2Fdata%2Fg"}}]})",
        "file objects nested in results");
  CHECK(rewriteFileUrls(R"({"name":"n","url":"http://s/files/data/n"})", 5146) ==
            R"({"name":"n","url":"http://127.0.0.1:5146/_file?u=http%3A%2F%2Fs%2Ffiles%2Fdata%2Fn"})",
        "upload answer points to the relay");
  const std::string other = R"({"name":"n","url":"http://s/x","Plays":3})";
  CHECK(rewriteFileUrls(other, 5146) == other, "url outside a file object left alone");
  CHECK(rewriteFileUrls("not json {", 5146) == "not json {", "non-JSON body unchanged");
  const std::string relayed = R"({"f":{"__type":"File","url":"http://127.0.0.1:5146/_file?u=x"}})";
  CHECK(rewriteFileUrls(relayed, 5146) == relayed, "relay URLs are not rewritten twice");
}

static void chooseServerTests() {
  using mod::network::chooseServer;
  using mod::network::NetworkSettings;
  using mod::network::ProbeResult;
  NetworkSettings n;
  n.servers = {L"https://a", L"https://b"};
  const ProbeResult up{true, 200, R"({"results":[{"Ver":100}]})"};
  const ProbeResult down{false, 0, ""};
  CHECK(chooseServer(n, {up, up}) == 0, "both answer: the first of the list wins");
  CHECK(chooseServer(n, {ProbeResult{true, 503, "{}"}, ProbeResult{true, 200, R"({"results":[]})"}}) == 1,
        "first fails: the second is used");
  CHECK(chooseServer(n, {ProbeResult{true, 200, "<html>Cloudflare</html>"}, down}) == -1,
        "HTML answer is not a server: offline");
  CHECK(chooseServer(n, {ProbeResult{true, 200, R"({"error":"x"})"}, down}) == -1, "answer without results: offline");
  n.offline = false;
  CHECK(chooseServer(n, {down, down}) == -2, "none answers, offline off: game left alone");
  n.offline = true;
  n.offlineOnly = true;
  CHECK(chooseServer(n, {up, up}) == -1, "offline only: offline even if a server answers");
  NetworkSettings empty;
  CHECK(chooseServer(empty, {}) == -1, "no server: offline");
}

static mod::parse::FileAccess nativeFiles() {
  mod::parse::FileAccess f;
  f.read = [](const std::string& path) -> std::optional<std::string> {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
  };
  f.write = [](const std::string& path, const std::string& data) {
    const std::string tmp = path + ".tmp";
    {
      std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
      if (!out) return false;
      out << data;
    }
    return std::rename(tmp.c_str(), path.c_str()) == 0;
  };
  f.rename = [](const std::string& from, const std::string& to) { return std::rename(from.c_str(), to.c_str()) == 0; };
  return f;
}

static std::string tempDir() {
  char pattern[] = "/tmp/riff-offline-XXXXXX";
  std::string dir = mkdtemp(pattern);
  mkdir((dir + "/files").c_str(), 0700);
  return dir + "/";
}

static mod::parse::Store offlineStore(const std::string& dir) {
  return mod::parse::Store(dir, "http://127.0.0.1:5146", nativeFiles(),
                           [](const std::string& p, const std::string& salt) { return salt + "#" + p; });
}

static void offlineStoreTests() {
  using mod::parse::HttpRequest;
  const int64_t day1 = 1765530000000;  // 2025-12-12 (a Friday), 09:00 UTC
  const std::string dir = tempDir();
  auto store = offlineStore(dir);
  auto call = [&](const std::string& method, const std::string& target, const std::string& body = "",
                  const std::string& token = "", int64_t now = 1765530000000) {
    HttpRequest r;
    r.method = method;
    const size_t q = target.find('?');
    r.path = target.substr(0, q);
    if (q != std::string::npos) r.query = target.substr(q + 1);
    r.body = body;
    r.sessionToken = token;
    return store.handle(r, now);
  };

  auto created = call("POST", "/classes/Score", R"({"Score":10,"SongID":"t1"})");
  const std::string id = parsed(created.body)["objectId"].str();
  CHECK(created.status == 201 && id.size() == 10 && parsed(created.body)["createdAt"].str() == "2025-12-12T09:00:00.000Z",
        "offline: object created");
  auto got = call("GET", "/classes/Score/" + id);
  CHECK(got.status == 200 && parsed(got.body)["Score"].num() == 10, "offline: object read back");
  auto put = call("PUT", "/classes/Score/" + id, R"({"Score":{"__op":"Increment","amount":5}})");
  CHECK(put.status == 200 && parsed(put.body)["Score"].num() == 15 && parsed(put.body)["updatedAt"].isString(),
        "offline: increment returns the new value");
  auto query = call("POST", "/classes/Score", R"({"_method":"GET","where":"{\"SongID\":\"t1\"}"})");
  CHECK(query.status == 200 && parsed(query.body)["results"].size() == 1, "offline: query sent as POST _method GET");
  auto viaGet = call("GET", "/classes/Score?where=%7B%22SongID%22%3A%22nope%22%7D&count=1");
  CHECK(parsed(viaGet.body)["results"].size() == 0 && parsed(viaGet.body)["count"].num() == 0,
        "offline: query string decoded");
  auto batch = call("POST", "/batch",
                    R"({"requests":[{"method":"POST","path":"/1/classes/Ghost","body":{"A":1}},)"
                    R"({"method":"PUT","path":"/1/classes/Ghost/missing","body":{"A":2}}]})");
  CHECK(parsed(batch.body).at(0)["success"]["objectId"].isString() &&
            parsed(batch.body).at(1)["error"]["code"].num() == 101,
        "offline: batch with a success and an error");
  CHECK(call("DELETE", "/classes/Score/" + id).status == 200 && call("GET", "/classes/Score/" + id).status == 404,
        "offline: delete");

  auto signup = call("POST", "/users", R"({"username":"steam_1","password":"pw","Name":"Bob"})");
  const std::string token = parsed(signup.body)["sessionToken"].str();
  CHECK(signup.status == 201 && !token.empty(), "offline: signup");
  CHECK(parsed(call("POST", "/users", R"({"username":"steam_1","password":"x"})").body)["code"].num() == 202,
        "offline: duplicate user refused");
  CHECK(parsed(call("GET", "/login?username=steam_1&password=bad").body)["code"].num() == 101, "offline: bad password");
  auto login = call("GET", "/login?username=steam_1&password=pw");
  CHECK(login.status == 200 && parsed(login.body)["Name"].str() == "Bob" &&
            parsed(login.body)["_hashed_password"].isNull(),
        "offline: login, private fields hidden");
  CHECK(parsed(call("GET", "/users/me", "", token).body)["username"].str() == "steam_1", "offline: users/me");
  CHECK(parsed(call("GET", "/users/me").body)["code"].num() == 209, "offline: users/me without session");

  auto config = call("GET", "/classes/Configuration");
  CHECK(parsed(config.body)["results"].at(0)["TrackConversionCost"].num() == 0, "offline: track conversion is free");
  auto news = call("GET", "/classes/News");
  bool ascii = !news.body.empty();
  for (unsigned char c : news.body) ascii &= c < 128;
  CHECK(ascii && parsed(news.body)["results"].at(0)["en"].str().find("offline") != std::string::npos,
        "offline: news in plain ASCII");
  CHECK(parsed(call("GET", "/classes/Version").body)["results"].at(0)["Ver"].num() == 100, "offline: version");

  auto upload = call("POST", "/files/run.ghost", "GHOST\x01" "DATA");
  const std::string url = parsed(upload.body)["url"].str();
  CHECK(upload.status == 201 && url.rfind("http://127.0.0.1:5146/files/data/", 0) == 0, "offline: file stored");
  auto file = call("GET", url.substr(std::string("http://127.0.0.1:5146").size()));
  CHECK(file.status == 200 && file.body == "GHOST\x01" "DATA" && file.contentType == "application/octet-stream",
        "offline: file read back");
  CHECK(call("GET", "/files/data/..%2Fsecret").status == 404, "offline: file names cannot leave the folder");
  auto longUpload = call("POST", "/files/" + std::string(90, 'n'), "LONG");
  const std::string longUrl = parsed(longUpload.body)["url"].str();
  CHECK(call("GET", longUrl.substr(std::string("http://127.0.0.1:5146").size())).body == "LONG",
        "offline: file with a long name read back");
  auto ghost = call("POST", "/classes/GhostRun",
                    R"({"G":{"__type":"File","name":"x","url":"http://127.0.0.1:5147/files/data/x"}})");
  auto ghostBack = call("GET", "/classes/GhostRun/" + parsed(ghost.body)["objectId"].str());
  CHECK(parsed(ghostBack.body)["G"]["url"].str() == "http://127.0.0.1:5146/files/data/x",
        "offline: stored file URLs follow the relay's current port");
  auto rejected = call("PUT", "/classes/GhostRun/" + parsed(ghost.body)["objectId"].str(),
                       R"({"N":{"__op":"Increment","amount":1},"x":{"__op":"Bad"}})");
  auto afterRejected = call("GET", "/classes/GhostRun/" + parsed(ghost.body)["objectId"].str());
  CHECK(rejected.status == 400 && parsed(afterRejected.body)["N"].isNull(), "offline: rejected update changes nothing");

  call("POST", "/classes/Track", R"({"Title":"T","PlaysDaily":5,"PlaysWeekly":7})", "", day1);
  auto again = offlineStore(dir);
  HttpRequest r;
  r.method = "GET";
  r.path = "/classes/Track";
  auto tracks = again.handle(r, day1 + 24LL * 3600 * 1000);  // Saturday: new day, same week
  CHECK(parsed(tracks.body)["results"].size() == 1, "offline: data kept on disk");
  CHECK(parsed(tracks.body)["results"].at(0)["PlaysDaily"].num() == 0 &&
            parsed(tracks.body)["results"].at(0)["PlaysWeekly"].num() == 7,
        "offline: daily counter reset, weekly kept");

  {
    std::ofstream bad(dir + "Broken.json");
    bad << "[{\"a\":";
  }
  r.path = "/classes/Broken";
  auto broken = again.handle(r, day1);
  std::ifstream kept(dir + "Broken.json.bad");
  CHECK(broken.status == 200 && parsed(broken.body)["results"].size() == 0 && kept.good(),
        "offline: unreadable class file kept aside, class empty");
  r.path = "/classes/..%2Fx";
  CHECK(again.handle(r, day1).status == 400, "offline: invalid class name refused");

  // A write that fails is not acknowledged, and changes nothing in memory.
  mod::parse::FileAccess failing = nativeFiles();
  failing.write = [](const std::string&, const std::string&) { return false; };
  mod::parse::Store readOnly(tempDir(), "http://127.0.0.1:5146", failing,
                             [](const std::string& p, const std::string& salt) { return salt + "#" + p; });
  HttpRequest w;
  w.method = "POST";
  w.path = "/classes/Score";
  w.body = R"({"Score":1})";
  auto notSaved = readOnly.handle(w, day1);
  w.method = "GET";
  w.body.clear();
  CHECK(notSaved.status == 500 && parsed(readOnly.handle(w, day1).body)["results"].size() == 0,
        "offline: failed save reported, nothing kept");
  w.method = "POST";
  w.path = "/users";
  w.body = R"({"username":"u","password":"p"})";
  CHECK(readOnly.handle(w, day1).status == 500 && readOnly.handle(w, day1).status == 500,
        "offline: failed signup reported, no half-created account");

  {
    HttpRequest c;
    c.method = "POST";
    c.path = "/classes/_Installation";
    c.body = R"({"deviceType":"embedded","installationId":"x"})";
    CHECK(offlineStore(tempDir()).handle(c, day1).status == 201, "offline: the game's installation is recorded");
  }

  // Only this store's files follow the relay's port.
  {
    const std::string ownDir = tempDir();
    mod::parse::FileAccess withExists = nativeFiles();
    withExists.exists = [](const std::string& path) { return std::ifstream(path).good(); };
    mod::parse::Store store(ownDir, "http://127.0.0.1:5146", withExists,
                            [](const std::string& p, const std::string& salt) { return salt + "#" + p; });
    HttpRequest c;
    c.method = "POST";
    c.path = "/classes/GhostRun";
    c.body = R"({"G":{"__type":"File","name":"x","url":"http://127.0.0.1:5200/files/data/other"}})";
    auto created = store.handle(c, day1);
    HttpRequest g;
    g.method = "GET";
    g.path = "/classes/GhostRun/" + parsed(created.body)["objectId"].str();
    CHECK(parsed(store.handle(g, day1).body)["G"]["url"].str() == "http://127.0.0.1:5200/files/data/other",
          "offline: a file URL of another local service is kept");
  }

  // A class file that exists but cannot be read is not taken as empty, nor overwritten.
  {
    const std::string lockedDir = tempDir();
    {
      std::ofstream f(lockedDir + "Score.json");
      f << R"([{"objectId":"keep","Score":9}])";
    }
    mod::parse::FileAccess locked = nativeFiles();
    locked.read = [](const std::string& path) -> std::optional<std::string> {
      if (path.find("Score.json") != std::string::npos) return std::nullopt;
      return nativeFiles().read(path);
    };
    locked.exists = [](const std::string& path) { return std::ifstream(path).good(); };
    mod::parse::Store store(lockedDir, "http://127.0.0.1:5146", locked,
                            [](const std::string& p, const std::string& salt) { return salt + "#" + p; });
    HttpRequest c;
    c.method = "POST";
    c.path = "/classes/Score";
    c.body = R"({"Score":1})";
    const int status = static_cast<int>(store.handle(c, day1).status);
    std::ifstream back(lockedDir + "Score.json");
    std::stringstream text;
    text << back.rdbuf();
    CHECK(status == 500 && text.str().find("keep") != std::string::npos,
          "offline: unreadable class file refused, not overwritten");
  }

  // A counter reset that cannot be saved fails the request and is tried again.
  for (const char* failing_file : {"Track.json", "_meta.json"}) {
    const std::string resetDir = tempDir();
    offlineStore(resetDir).handle(
        [] {
          HttpRequest c;
          c.method = "POST";
          c.path = "/classes/Track";
          c.body = R"({"Title":"T","PlaysDaily":5})";
          return c;
        }(),
        day1);
    bool fail = true;
    mod::parse::FileAccess flaky = nativeFiles();
    auto realWrite = flaky.write;
    flaky.write = [&fail, realWrite, failing_file](const std::string& path, const std::string& data) {
      if (fail && path.size() >= strlen(failing_file) &&
          path.compare(path.size() - strlen(failing_file), std::string::npos, failing_file) == 0) {
        return false;
      }
      return realWrite(path, data);
    };
    mod::parse::Store store(resetDir, "http://127.0.0.1:5146", flaky,
                            [](const std::string& p, const std::string& salt) { return salt + "#" + p; });
    HttpRequest g;
    g.method = "GET";
    g.path = "/classes/Track";
    const int64_t day2 = day1 + 24LL * 3600 * 1000;
    const bool refused = store.handle(g, day2).status == 500;
    fail = false;
    auto after = store.handle(g, day2);
    auto reloaded = offlineStore(resetDir).handle(g, day2);
    auto resetTo0 = [](const mod::parse::HttpResponse& res) {
      const auto body = parsed(res.body);
      return res.status == 200 && body["results"].size() == 1 && body["results"].at(0)["Title"].str() == "T" &&
             body["results"].at(0)["PlaysDaily"].isNumber() && body["results"].at(0)["PlaysDaily"].num() == 0;
    };
    CHECK(refused && resetTo0(after) && resetTo0(reloaded),
          (std::string("offline: failed counter reset (") + failing_file + ") refused, then done on the next request")
              .c_str());
  }
}

static void trackHashTests() {
  using namespace mod::trackhash;
  const std::string sha(64, 'a'), other(64, 'b');
  CHECK(parsed(addAudioHash(R"({"Artist":"A","Title":"T"})", sha))["AudioSha256"].str() == sha,
        "track hash: created track carries the hash");
  CHECK(parsed(addAudioHash(R"({"Title":"T","AudioSha256":"kept"})", sha))["AudioSha256"].str() == "kept",
        "track hash: existing hash kept");

  // Lookup results of an untagged song: other files dropped, this file first, unhashed kept.
  Value f = parsed(filterLookup(R"({"results":[{"objectId":"old"},{"objectId":"o","AudioSha256":")" + other +
                                    R"("},{"objectId":"me","AudioSha256":")" + sha + R"("}]})",
                                sha));
  CHECK(f["results"].size() == 2 && f["results"].at(0)["objectId"].str() == "me" &&
            f["results"].at(1)["objectId"].str() == "old",
        "track hash: lookup keeps this file's track first, then the track without a hash");
  f = parsed(filterLookup(R"({"results":[{"objectId":"old"}]})", sha));
  CHECK(f["results"].size() == 1 && f["results"].at(0)["objectId"].str() == "old",
        "track hash: legacy track without a hash still found");
  f = parsed(filterLookup(R"({"results":[{"objectId":"o","AudioSha256":")" + other + R"("}]})", sha));
  CHECK(f["results"].size() == 0, "track hash: another file's track dropped");
  CHECK(filterLookup(R"({"error":"x"})", sha) == R"({"error":"x"})", "track hash: error body unchanged");
  CHECK(filterLookup("not json", sha) == "not json", "track hash: invalid body unchanged");

  // Requests of the game, as the relay sees them.
  int computed = 0;
  auto shaOf = [&]() { ++computed; return sha; };
  std::string query = "where=%7B%22Artist%22%3A%22%22%2C%22TitleStripped%22%3A%22x%22%7D&limit=1";
  const std::string sentQuery = query;
  std::string body;
  CHECK(applyToRequest("GET", "/classes/Track", query, body, shaOf) == sha && query == sentQuery,
        "track hash: untagged lookup sent unchanged, results to filter");
  query = "where=%7B%22TitleStripped%22%3A%22x%22%7D";
  CHECK(applyToRequest("GET", "/classes/Track", query, body, shaOf) == sha, "track hash: lookup without artist");
  query = "where=%7B%22Artist%22%3A%22Daft%20Punk%22%2C%22TitleStripped%22%3A%22x%22%7D";
  CHECK(applyToRequest("GET", "/classes/Track", query, body, shaOf).empty(), "track hash: tagged lookup untouched");
  body = R"({"_method":"GET","where":"{\"Artist\":\"\",\"TitleStripped\":\"x\"}"})";
  const std::string sentBody = body;
  query.clear();
  CHECK(applyToRequest("POST", "/classes/Track", query, body, shaOf) == sha && body == sentBody,
        "track hash: POST lookup sent unchanged, results to filter");
  body = R"({"_method":"GET","where":{"TitleStripped":"x"}})";
  CHECK(applyToRequest("POST", "/classes/Track", query, body, shaOf) == sha,
        "track hash: POST lookup with an object where");
  body = R"({"Artist":"","Title":"x"})";
  CHECK(applyToRequest("POST", "/classes/Track", query, body, shaOf).empty() && parsed(body)["AudioSha256"].str() == sha,
        "track hash: create rewritten");
  computed = 0;
  body = R"({"Score":1})";
  applyToRequest("POST", "/classes/Score", query, body, shaOf);
  query = "where=%7B%22objectId%22%3A%22x%22%7D";
  CHECK(applyToRequest("GET", "/classes/Track", query, body, shaOf).empty() && computed == 0 &&
            body == R"({"Score":1})",
        "track hash: other requests untouched, no hash computed");
  auto none = []() { return std::string(); };
  body = R"({"Title":"x"})";
  applyToRequest("POST", "/classes/Track", query, body, none);
  CHECK(body == R"({"Title":"x"})", "track hash: nothing added without a recent audio file");
}

// FLAC file start: "fLaC", STREAMINFO header, then the sample rate in bits 80..99 of STREAMINFO.
static std::string flacHeader(unsigned rate, unsigned channels = 2) {
  std::string h = "fLaC";
  h += std::string("\x00\x00\x00\x22", 4);  // STREAMINFO, 34 bytes
  std::string info(34, '\0');
  info[10] = static_cast<char>(rate >> 12);
  info[11] = static_cast<char>(rate >> 4);
  info[12] = static_cast<char>((rate & 15) << 4 | (channels - 1) << 1);  // + channel bits
  return h + info;
}

static std::string wavHeader(unsigned rate, unsigned channels = 2) {
  auto le32 = [](unsigned v) { return std::string{char(v), char(v >> 8), char(v >> 16), char(v >> 24)}; };
  std::string fmt = std::string("\x01\x00", 2) + std::string{char(channels), '\0'} + le32(rate) + le32(rate * 4) + std::string("\x04\x00\x10\x00", 4);
  return "RIFF" + le32(100) + "WAVE" + "LIST" + le32(4) + "INFO" + "fmt " + le32(16) + fmt + "data" + le32(0);
}

static void audioInfoTests() {
  auto sampleRate = [](const auto& source) { return mod::audio::format(source).rate; };
  using mod::audio::format;
  CHECK(format(flacHeader(44100, 1)).channels == 1 && format(flacHeader(96000, 1)).rate == 96000,
        "format: mono FLAC");
  CHECK(format(flacHeader(96000)).channels == 2, "format: stereo FLAC");
  CHECK(format(flacHeader(48000, 6)).channels == 6, "format: 5.1 FLAC");
  CHECK(format(wavHeader(22050, 1)).channels == 1 && format(wavHeader(22050, 1)).rate == 22050, "format: mono WAV");
  CHECK(format(wavHeader(44100)).channels == 2, "format: stereo WAV");
  CHECK(format("\xff\xfb\x90\x64 mp3 frame").channels == 0, "format: MP3 unknown");
  CHECK(sampleRate(flacHeader(96000)) == 96000, "sample rate: 96 kHz FLAC");
  std::string id3 = std::string("ID3\x04\x00\x00\x00\x00\x08\x00", 10) + std::string(1024, 'x');  // 1024-byte tag
  CHECK(sampleRate(id3 + flacHeader(96000)) == 96000, "sample rate: FLAC after an ID3 tag");
  CHECK(sampleRate(flacHeader(44100)) == 44100, "sample rate: 44.1 kHz FLAC");
  CHECK(sampleRate(wavHeader(44100)) == 44100, "sample rate: 44.1 kHz WAV (after another chunk)");
  CHECK(sampleRate(wavHeader(192000)) == 192000, "sample rate: 192 kHz WAV");
  CHECK(sampleRate("\xff\xfb\x90\x64 mp3 frame") == 0, "sample rate: MP3 unknown");
  CHECK(sampleRate(flacHeader(96000).substr(0, 18)) == 0, "sample rate: truncated FLAC");
  CHECK(sampleRate(wavHeader(96000).substr(0, 30)) == 0, "sample rate: truncated WAV");
  CHECK(sampleRate("") == 0, "sample rate: empty");
  CHECK(sampleRate(std::string("RIFF\x0c\x00\x00\x00WAVEJUNK\xf8\xff\xff\xff", 20)) == 0,
        "sample rate: oversized WAV chunk rejected");
  {
    // The next chunk is looked for past the 4 GiB chunk (64-bit offset), not back at byte 12.
    const std::string junk("RIFF\x0c\x00\x00\x00WAVEJUNK\xf8\xff\xff\xff", 20);
    std::vector<uint64_t> offsets;
    const auto found = format([&](uint64_t offset, size_t size) {
      offsets.push_back(offset);
      return offset >= junk.size() ? std::string() : junk.substr(static_cast<size_t>(offset), size);
    });
    CHECK(found.rate == 0 && offsets.size() == 4 && offsets[2] == 12 && offsets[3] == 12 + 8 + 0xfffffff8ull,
          "format: next WAV chunk looked for after the oversized one");
  }
  // Metadata larger than any fixed prefix: the reader seeks past it.
  std::string bigList = wavHeader(96000);
  bigList.insert(12, std::string("LIST\x00\x18\x01\x00", 8) + std::string(70 * 1024, 'm'));
  int reads = 0;
  CHECK(sampleRate([&](uint64_t offset, size_t size) {
          ++reads;
          return offset >= bigList.size() ? std::string() : bigList.substr(offset, size);
        }) == 96000 && reads < 10,
        "sample rate: WAV with a 70 KiB chunk before fmt, read in a few small reads");
}

int main() {
  Value v;
  std::string error;
  bool ok = mod::json::parse(
      R"({"Items":[{"Id":"a1","Name":"Café \"Live\"","RunTimeTicks":2240029000,"Ok":true,"N":null},)"
      R"({"Id":"a2","Name":"🎵 Notes","Size":1.5e3}],"TotalRecordCount":2})",
      v, error);
  CHECK(ok, "valid document parsed");
  CHECK(v["Items"].size() == 2, "array size");
  CHECK(v["Items"].at(0)["Name"].str() == "Caf\xC3\xA9 \"Live\"", "\\u escape and quote");
  CHECK(v["Items"].at(1)["Name"].str() == "\xF0\x9F\x8E\xB5 Notes", "surrogate pair");
  CHECK(v["Items"].at(0)["RunTimeTicks"].num() == 2240029000.0, "large number");
  CHECK(v["Items"].at(1)["Size"].num() == 1500, "exponent");
  CHECK(v["Items"].at(0)["Missing"]["Deep"].isNull(), "missing members are null");
  CHECK(v["Items"].at(5)["Id"].str("x") == "x", "out of range element");
  CHECK(!mod::json::parse("{\"a\":[1,2}", v, error) && !error.empty(), "invalid document rejected");
  CHECK(!mod::json::parse("{} x", v, error), "trailing data rejected");
  CHECK(mod::json::parse(" [ ] ", v, error) && v.isArray() && v.size() == 0, "empty array");
  CHECK(mod::json::quote("a\"b\\c\n\x01") == "\"a\\\"b\\\\c\\n\\u0001\"", "quote");

  using mod::names::sanitize;
  CHECK(sanitize(L"AC/DC: \"Live\"?", false) == L"AC_DC_ _Live__", "forbidden characters");
  CHECK(sanitize(L"CON", false) == L"CON_", "reserved name");
  CHECK(sanitize(L"Trailing dots...", false) == L"Trailing dots", "trailing dots");
  CHECK(sanitize(L"  a \t b  ", false) == L"a _ b", "spaces collapsed, tab replaced");
  std::wstring longName = std::wstring(300, L'x') + L".flac";
  CHECK(sanitize(longName, true).size() == 100 && sanitize(longName, true).substr(95) == L".flac",
        "long file name keeps its extension");

  std::vector<std::wstring> list = {L"Song.mp3", L"song.mp3", L"Folder", L"folder"};
  mod::names::makeUnique(list, {true, true, false, false});
  CHECK(list[1] == L"song (2).mp3" && list[3] == L"folder (2)", "duplicates numbered");

  {
    using mod::names::isPlayerSong;
    const std::wstring game = L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Riff Racer\\";
    const std::vector<std::wstring> songs = {game + L"riffracer-reborn-cache\\", game + L"riffracer-reborn-youtube\\"};
    CHECK(!isPlayerSong(game + L"audio\\music\\frontend\\titletheme.ogg", game, songs), "menu music is no song");
    CHECK(!isPlayerSong(L"c:/program files (x86)/steam/steamapps/common/riff racer/AUDIO/x.ogg", game, songs),
          "game sound by another spelling is no song");
    CHECK(!isPlayerSong(L"\\\\?\\" + game + L"audio\\x.ogg", game, songs), "game sound with \\\\?\\ prefix is no song");
    CHECK(isPlayerSong(L"\\\\?\\" + game + L"riffracer-reborn-cache\\a.flac", game, songs),
          "cache song with \\\\?\\ prefix is a song");
    CHECK(isPlayerSong(L"C:\\Users\\me\\Music\\song.flac", game, songs), "song outside the game folder");
    CHECK(isPlayerSong(game + L"riffracer-reborn-cache\\jellyfin-1.flac", game, songs), "song of the cache");
    CHECK(isPlayerSong(game + L"riffracer-reborn-youtube\\abc.mp3", game, songs), "song from YouTube");
    CHECK(isPlayerSong(L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Riff Racer 2\\song.mp3", game, songs),
          "folder whose name starts like the game's is not the game's");
    CHECK(isPlayerSong(L"D:\\song.mp3", L"", songs), "unknown game folder excludes nothing");
  }

  // --- YouTube data -----------------------------------------------------------------
  namespace yt = mod::youtube;
  yt::Listing listing;
  ok = yt::parseListing(
      R"({"_type":"playlist","id":"Canalla","title":"Canalla","extractor":"youtube:search","entries":[)"
      R"({"id":"abc","title":"Canalla","channel":"Romeo Santos","duration":224.0},)"
      R"({"id":"live1","title":"Radio","channel":"X","duration":0,"live_status":"is_live"},)"
      R"({"id":"nodur","title":"Unknown","channel":"X","duration":null},)"
      R"({"id":"-dash","title":"Je suis un noob","uploader":"Mokotz","duration":181.5}]})",
      listing, error);
  CHECK(ok && listing.videos.size() == 2, "search: live and duration-less entries dropped");
  CHECK(listing.title.empty(), "search: the query is not kept as a title");
  CHECK(listing.videos.size() == 2 && listing.videos[0].id == "abc" && listing.videos[0].duration == 224.0,
        "search: first video");
  CHECK(listing.videos.size() == 2 && listing.videos[1].channel == "Mokotz", "channel falls back to uploader");
  ok = yt::parseListing(
      R"({"_type":"playlist","title":"Road trip","entries":[{"id":"a","title":"T","channel":"C","duration":10},)"
      R"({"id":"b","title":"Soon","channel":"C","duration":10,"live_status":"is_upcoming"},)"
      R"({"id":"c","title":"T2","channel":"C","duration":10,"is_live":true}]})",
      listing, error);
  CHECK(ok && listing.title == "Road trip" && listing.videos.size() == 1, "playlist: title, upcoming and live dropped");
  ok = yt::parseListing(R"({"entries":[{"id":"..\\x","title":"T","duration":10},{"id":"ok_1-","title":"T","duration":10}]})",
                        listing, error);
  CHECK(ok && listing.videos.size() == 1 && listing.videos[0].id == "ok_1-", "invalid video id dropped");
  CHECK(!yt::validId("") && !yt::validId("a/b") && !yt::validId(std::string(65, 'a')) && yt::validId("-x_Y9"),
        "video id rules");
  CHECK(!yt::parseListing("{\"entries\":[", listing, error) && !error.empty(), "invalid yt-dlp output rejected");
  CHECK(!yt::parseListing("[]", listing, error) && !error.empty(), "output without entries rejected");

  yt::Video canalla{"x", "Canalla", "Romeo Santos", 224};
  CHECK(yt::fileName(canalla) == L"Romeo Santos - Canalla.mp3", "file name");
  CHECK(yt::fileName({"x", "AC/DC: \"Live\"?", "", 1}) == L"AC_DC_ _Live__.mp3", "file name sanitised, no channel");
  CHECK(yt::fileName({"x", "\xEC\x95\x88\xEB\x85\x95", "C", 1}) == L"C - \uC548\uB155.mp3", "file name from UTF-8");
  CHECK(yt::playlistFileName(canalla, 0, 12) == L"01 - Romeo Santos - Canalla.mp3", "playlist name, 2 digits");
  CHECK(yt::playlistFileName(canalla, 99, 120).rfind(L"100 - ", 0) == 0, "playlist name, 3 digits");
  CHECK(yt::playlistFileName(canalla, 4, 120).rfind(L"005 - ", 0) == 0, "playlist name, padded");
  CHECK(yt::estimatedSize(canalla) == 5376000, "estimated size");

  std::vector<yt::Video> stored = {canalla, {"-dash", "Je suis\tun noob", "Mokotz", 181.5}};
  int64_t storedAt = 0;
  std::string storedTitle;
  std::vector<yt::Video> back;
  ok = yt::parseStoredVideos(yt::serializeVideos(1765500000, "Road\ttrip", stored), storedAt, storedTitle, back);
  CHECK(ok && storedAt == 1765500000 && storedTitle == "Road trip", "stored results: time and title");
  CHECK(back.size() == 2 && back[1].id == "-dash" && back[1].title == "Je suis un noob" && back[1].duration == 181.5,
        "stored results: videos");
  CHECK(!yt::parseStoredVideos("garbage", storedAt, storedTitle, back), "stored results: invalid file rejected");
  yt::Video renamed = canalla;
  renamed.title = "Canalla (Live)";
  std::vector<yt::Video> index = yt::parseIndex(yt::indexLine(canalla) + "garbage\n" + yt::indexLine(renamed));
  CHECK(index.size() == 1 && index[0].title == "Canalla (Live)", "index: malformed lines skipped, last line wins");

  CHECK(yt::sha256For("AB12  yt-dlp.exe\ncd34 *ffmpeg.zip\n", "ffmpeg.zip") == "cd34", "checksum with *");
  CHECK(yt::sha256For("AB12  yt-dlp.exe\r\n", "yt-dlp.exe") == "ab12", "checksum lowercased, CRLF");
  CHECK(yt::sha256For("AB12  yt-dlp.exe\n", "yt-dlp") == "", "checksum absent");

  CHECK(yt::quoteArg(L"ytsearch20:say \"hi\" \\") == L"\"ytsearch20:say \\\"hi\\\" \\\\\"", "argument quoted");
  CHECK(yt::quoteArg(L"C:\\a b\\") == L"\"C:\\a b\\\\\"", "trailing backslash doubled");
  CHECK(yt::quoteArg(L"plain") == L"plain", "plain argument untouched");
  CHECK(yt::quoteArg(L"") == L"\"\"", "empty argument");
  CHECK(yt::watchUrl("-abc") == "https://www.youtube.com/watch?v=-abc", "watch URL");

  // Fetch command: tagged MP3, the URL last after "--".
  const std::wstring fetch = yt::fetchCommand(L"C:\\t\\yt-dlp.exe", L"C:\\t", L"C:\\y\\tmp\\%(id)s.%(ext)s", "-abc");
  CHECK(fetch.rfind(L"C:\\t\\yt-dlp.exe ", 0) == 0, "fetch command starts with yt-dlp");
  CHECK(fetch.find(L" -x --audio-format mp3 --audio-quality 192K --ffmpeg-location C:\\t ") != std::wstring::npos,
        "fetch command converts to MP3 with ffmpeg");
  CHECK(fetch.find(L" --embed-metadata --parse-metadata \"title:(?P<artist>.+?) - (?P<title>.+)\" ") !=
            std::wstring::npos,
        "fetch command embeds the tags, artist from the title");
  CHECK(fetch.find(L" --replace-in-metadata title (?i)") != std::wstring::npos, "fetch command cleans the title");
  CHECK(fetch.find(L" \"artist,uploader,channel,creator\"") == std::wstring::npos &&
            fetch.find(L" artist,uploader,channel,creator \" - Topic$\" \"\" ") != std::wstring::npos,
        "fetch command removes \" - Topic\" from the artist");
  CHECK(fetch.find(L" --parse-metadata :(?P<meta_description>) ") != std::wstring::npos,
        "fetch command drops the description");
  const std::wstring tail = L" -o C:\\y\\tmp\\%(id)s.%(ext)s -- https://www.youtube.com/watch?v=-abc";
  CHECK(fetch.size() > tail.size() && fetch.compare(fetch.size() - tail.size(), tail.size(), tail) == 0,
        "fetch command ends with the output and the URL after --");

  // Tags of fetched songs.
  CHECK(yt::hasArtistTag(std::string("ID3\x04\x00\x00\x00\x00\x01\x00TPE1\x00\x00\x00\x0a", 18)), "ID3 tag with an artist");
  CHECK(!yt::hasArtistTag("ID3\x04\x00\x00\x00\x00\x00\x23TSSE"), "ID3 tag without an artist");
  CHECK(!yt::hasArtistTag("\xff\xfb\x90\x64TPE1"), "no ID3 tag");
  CHECK(!yt::hasArtistTag(""), "empty file");
  CHECK(yt::pendingFolderName(true) != yt::pendingFolderName(false) &&
            yt::failedFolderName(false).find(L"riffracer-reborn.log") != std::wstring::npos,
        "placeholder folder names");

  // YouTube addresses typed in the search.
  CHECK(yt::videoIdFromUrl("https://www.youtube.com/watch?v=dQw4w9WgXcQ") == "dQw4w9WgXcQ", "watch address");
  CHECK(yt::videoIdFromUrl(" youtube.com/watch?feature=share&v=dQw4w9WgXcQ#t=10 ") == "dQw4w9WgXcQ",
        "watch address without scheme, v not first");
  CHECK(yt::videoIdFromUrl("https://youtu.be/dQw4w9WgXcQ?si=abc") == "dQw4w9WgXcQ", "youtu.be address");
  CHECK(yt::videoIdFromUrl("https://m.youtube.com/shorts/dQw4w9WgXcQ") == "dQw4w9WgXcQ", "shorts address");
  CHECK(yt::videoIdFromUrl("https://music.youtube.com/watch?v=dQw4w9WgXcQ&list=RDAMVM") == "dQw4w9WgXcQ",
        "YouTube Music address");
  CHECK(yt::videoIdFromUrl("daft punk").empty(), "words are no address");
  CHECK(yt::videoIdFromUrl("https://example.com/watch?v=dQw4w9WgXcQ").empty(), "other site");
  CHECK(yt::videoIdFromUrl("https://www.youtube.com/watch?v=../../x").empty(), "invalid id");
  CHECK(yt::videoIdFromUrl("https://www.youtube.com/playlist?list=PLx").empty(), "playlist has no video");
  CHECK(yt::isPlaylistUrl("https://www.youtube.com/playlist?list=PLx"), "playlist address");
  CHECK(!yt::isPlaylistUrl("https://www.youtube.com/watch?v=dQw4w9WgXcQ"), "video is no playlist");
  CHECK(!yt::isPlaylistUrl("list=PLx"), "words are no playlist");
  CHECK(yt::videoUrl("abc") == "https://www.youtube.com/watch?v=abc", "video address");
  {
    yt::Listing single;
    std::string error;
    bool ok = yt::parseListing(
        R"({"_type":"video","id":"dQw4w9WgXcQ","title":"Never","channel":"Rick","duration":213})", single, error);
    CHECK(ok && single.title == "Never" && single.videos.size() == 1 && single.videos[0].id == "dQw4w9WgXcQ" &&
              single.videos[0].channel == "Rick",
          "single video listing");
    ok = yt::parseListing(R"({"id":"live9","title":"Live","duration":null,"is_live":true})", single, error);
    CHECK(ok && single.videos.empty() && single.title == "Live", "single live video is left out");
  }

  parseOctaneTests();
  parseQueryTests();
  fileUrlTests();
  chooseServerTests();
  offlineStoreTests();
  trackHashTests();
  audioInfoTests();

  printf("%d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}

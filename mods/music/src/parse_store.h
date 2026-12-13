// Offline server of the mod: the Parse API the game uses, answered from files on this PC.
// Port of server/src/parse (index.ts, counters.ts, responses.ts), same semantics: the game
// was tested against that server. Portable (no Windows calls): file access is injected, so
// it is unit-tested natively.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "json.h"

namespace mod::parse {

struct HttpRequest {
  std::string method;
  std::string path;   // without the query string
  std::string query;  // without "?"
  std::string body;
  std::string sessionToken;  // X-Parse-Session-Token
};

struct HttpResponse {
  unsigned status = 200;
  std::string body;
  std::string contentType = "application/json; charset=utf-8";
};

struct FileAccess {
  // Content of a file, or nothing when it does not exist or cannot be read.
  std::function<std::optional<std::string>(const std::string& path)> read;
  // Writes a whole file, atomically (a reader never sees half of it).
  std::function<bool(const std::string& path, const std::string& data)> write;
  // Renames a file, replacing the target (used to keep an unreadable class file aside).
  std::function<bool(const std::string& from, const std::string& to)> rename;
  // Optional: does the file exist. A class file that exists but cannot be read (too large,
  // locked) fails the request instead of being taken as empty and overwritten.
  std::function<bool(const std::string& path)> exists;
};

class Store {
 public:
  // `dir`: UTF-8, trailing separator; files go to dir + "files/". `baseUrl`: e.g.
  // http://127.0.0.1:5146, used in the URLs of uploaded files. `hashPassword(password, salt)`
  // returns a hex digest.
  Store(std::string dir, std::string baseUrl, FileAccess files,
        std::function<std::string(const std::string& password, const std::string& salt)> hashPassword);

  HttpResponse handle(const HttpRequest& request, int64_t nowMs);

 private:
  std::vector<json::Value>& objects(const std::string& cls);
  bool save(const std::string& cls);
  // Saves a changed class; on failure puts `backup` back and throws (500): no change is
  // acknowledged that would be lost at the next launch, nor applied twice when retried.
  void commit(const std::string& cls, std::vector<json::Value>&& backup);
  std::string newId();
  void resetCounters(int64_t nowMs);

  json::Value findObjects(const std::string& cls, const json::Value& params);
  json::Value createObject(const std::string& cls, const json::Value& body, int64_t nowMs, unsigned& status);
  json::Value updateObject(const std::string& cls, const std::string& id, const json::Value& body,
                           const std::string& token, int64_t nowMs);
  json::Value deleteObject(const std::string& cls, const std::string& id);
  json::Value signup(const json::Value& body, int64_t nowMs);
  json::Value login(const std::string& username, const std::string& password, int64_t nowMs);
  json::Value* sessionUser(const std::string& token);
  json::Value withSession(json::Value& user, int64_t nowMs);

  std::string dir_;
  std::string baseUrl_;
  FileAccess files_;
  std::function<std::string(const std::string&, const std::string&)> hash_;
  std::map<std::string, std::vector<json::Value>> classes_;
  std::mt19937_64 random_;
};

// ISO 8601 date with milliseconds, UTC (2026-12-12T17:20:00.000Z).
std::string isoDate(int64_t ms);

}  // namespace mod::parse

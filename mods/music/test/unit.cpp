// Unit tests of the platform-independent parts of the mod (JSON reader, file names).
// Native build: g++ -std=c++17 -Isrc test/unit.cpp src/json.cpp src/names.cpp -o unit && ./unit

#include <cstdio>
#include <string>
#include <vector>

#include "json.h"
#include "names.h"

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

  printf("%d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}

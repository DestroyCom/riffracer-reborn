// Minimal HTTP client (WinHTTP) for the music routes of the server.
#pragma once

#include <string>

namespace mod::http {

struct Result {
  bool ok = false;      // transport succeeded and status is 200
  unsigned status = 0;  // HTTP status, 0 on transport error
  std::string error;    // description when !ok
};

// GET <server>/music/<route>?path=<path> and returns the body.
Result get(const std::wstring& route, const std::wstring& path, std::string& body);

// GET <server>/music/<route>?path=<path> and writes the body to `file` (created or replaced).
Result download(const std::wstring& route, const std::wstring& path, const std::wstring& file);

}  // namespace mod::http

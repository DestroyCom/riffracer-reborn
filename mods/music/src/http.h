// Minimal HTTP client (WinHTTP), used for the Jellyfin server of the player
// and the music routes of a Riff Racer Reborn server.
#pragma once

#include <string>

namespace mod::http {

struct Result {
  bool ok = false;      // transport succeeded and status is 2xx
  unsigned status = 0;  // HTTP status, 0 on transport error
  std::string error;    // description when !ok
};

struct Request {
  std::wstring url;            // absolute URL, query string included
  std::wstring method = L"GET";
  std::wstring headers;        // "Name: value\r\n" lines
  std::string body;            // sent as is (POST)
};

// Sends the request and returns the body.
Result fetch(const Request& request, std::string& body);

// Sends the request and writes the body to `file` (created or replaced; deleted on failure).
Result download(const Request& request, const std::wstring& file);

// Raw exchange for the relay: every status, and the response Content-Type.
struct Exchange {
  bool sent = false;        // a response was received (any status)
  unsigned status = 0;
  std::string contentType;  // response Content-Type ("" when absent)
  std::string error;        // description when !sent
};
// `timeoutMs` bounds each phase (connect, send, receive).
Exchange exchange(const Request& request, std::string& body, unsigned timeoutMs = 30000);

// Percent-encodes a UTF-8 string for a URL query or path segment.
std::wstring encode(const std::wstring& s);

}  // namespace mod::http

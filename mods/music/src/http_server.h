// Small HTTP/1.1 server helpers shared by the settings page (web.cpp) and the relay
// (relay.cpp): one request per connection, answered with "Connection: close".
#pragma once

#include <winsock2.h>

#include <map>
#include <string>

namespace mod::httpd {

struct Request {
  std::string method;
  std::string path;   // without the query string
  std::string query;  // without "?"
  std::map<std::string, std::string> headers;  // names in lowercase
  std::string body;
};

// Reads one request. Answers "100 Continue" when the client asks for it (.NET does on POST).
bool readRequest(SOCKET s, Request& r, size_t maxBody);

void sendAll(SOCKET s, const std::string& data);

std::string lowerAscii(std::string s);
std::string percentDecode(const std::string& s);
std::string percentEncode(const std::string& s);
// Value of `name` in a query string ("" when absent).
std::string queryParam(const std::string& query, const std::string& name);

// Listens on 127.0.0.1, on the first free port from `first` to `first + 9` (0 when none).
SOCKET listenLoopback(unsigned first, unsigned& chosen);

// Accepts connections forever, each one handled by `client` on a thread of its own
// (the SOCKET is passed as the thread parameter).
void acceptLoop(SOCKET listener, LPTHREAD_START_ROUTINE client);

}  // namespace mod::httpd

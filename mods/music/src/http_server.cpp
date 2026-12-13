#include "http_server.h"

#include <ws2tcpip.h>

#include <cctype>
#include <cstdlib>

namespace mod::httpd {

namespace {

constexpr size_t kMaxHeader = 16 * 1024;

std::string trimAscii(const std::string& s) {
  size_t a = s.find_first_not_of(" \t");
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t");
  return s.substr(a, b - a + 1);
}

}  // namespace

std::string lowerAscii(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

bool readRequest(SOCKET s, Request& r, size_t maxBody) {
  std::string data;
  char buffer[16 * 1024];
  size_t end;
  while ((end = data.find("\r\n\r\n")) == std::string::npos) {
    if (data.size() > kMaxHeader) return false;
    int n = recv(s, buffer, sizeof buffer, 0);
    if (n <= 0) return false;
    data.append(buffer, static_cast<size_t>(n));
  }
  size_t lineEnd = data.find("\r\n");
  const std::string first = data.substr(0, lineEnd);
  size_t sp1 = first.find(' '), sp2 = first.rfind(' ');
  if (sp1 == std::string::npos || sp2 == sp1) return false;
  r.method = first.substr(0, sp1);
  std::string target = first.substr(sp1 + 1, sp2 - sp1 - 1);
  size_t q = target.find('?');
  r.path = target.substr(0, q);
  if (q != std::string::npos) r.query = target.substr(q + 1);

  size_t at = lineEnd + 2;
  while (at < end) {
    size_t next = data.find("\r\n", at);
    const std::string line = data.substr(at, next - at);
    at = next + 2;
    size_t colon = line.find(':');
    if (colon == std::string::npos) continue;
    r.headers[lowerAscii(trimAscii(line.substr(0, colon)))] = trimAscii(line.substr(colon + 1));
  }

  size_t length = 0;
  auto cl = r.headers.find("content-length");
  if (cl != r.headers.end()) length = strtoul(cl->second.c_str(), nullptr, 10);
  if (length > maxBody) return false;
  r.body = data.substr(end + 4);
  auto expect = r.headers.find("expect");
  if (expect != r.headers.end() && lowerAscii(expect->second) == "100-continue" && r.body.size() < length) {
    sendAll(s, "HTTP/1.1 100 Continue\r\n\r\n");
  }
  while (r.body.size() < length) {
    int n = recv(s, buffer, sizeof buffer, 0);
    if (n <= 0) return false;
    r.body.append(buffer, static_cast<size_t>(n));
  }
  r.body.resize(length);
  return true;
}

void sendAll(SOCKET s, const std::string& data) {
  size_t sent = 0;
  while (sent < data.size()) {
    int n = send(s, data.data() + sent, static_cast<int>(data.size() - sent), 0);
    if (n <= 0) return;
    sent += static_cast<size_t>(n);
  }
}

std::string percentDecode(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '+') {
      out += ' ';
    } else if (s[i] == '%' && i + 2 < s.size() && isxdigit(static_cast<unsigned char>(s[i + 1])) &&
               isxdigit(static_cast<unsigned char>(s[i + 2]))) {
      out += static_cast<char>(strtoul(s.substr(i + 1, 2).c_str(), nullptr, 16));
      i += 2;
    } else {
      out += s[i];
    }
  }
  return out;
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

std::string queryParam(const std::string& query, const std::string& name) {
  size_t at = 0;
  while (at <= query.size()) {
    size_t end = query.find('&', at);
    if (end == std::string::npos) end = query.size();
    const std::string pair = query.substr(at, end - at);
    size_t eq = pair.find('=');
    if (percentDecode(pair.substr(0, eq)) == name) return eq == std::string::npos ? "" : percentDecode(pair.substr(eq + 1));
    at = end + 1;
  }
  return "";
}

SOCKET listenLoopback(unsigned first, unsigned& chosen) {
  chosen = 0;
  for (unsigned p = first; p < first + 10; ++p) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return INVALID_SOCKET;
    BOOL exclusive = TRUE;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof exclusive);
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<u_short>(p));
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0 && listen(s, 32) == 0) {
      chosen = p;
      return s;
    }
    closesocket(s);
  }
  return INVALID_SOCKET;
}

void acceptLoop(SOCKET listener, LPTHREAD_START_ROUTINE client) {
  for (;;) {
    SOCKET c = accept(listener, nullptr, nullptr);
    if (c == INVALID_SOCKET) {
      Sleep(100);
      continue;
    }
    HANDLE thread = CreateThread(nullptr, 0, client, reinterpret_cast<void*>(static_cast<UINT_PTR>(c)), 0, nullptr);
    if (thread) {
      CloseHandle(thread);
    } else {
      closesocket(c);
    }
  }
}

}  // namespace mod::httpd

#include "http.h"

#include <windows.h>
#include <winhttp.h>

#include <functional>

#include "common.h"

namespace mod::http {

namespace {

std::string urlEncode(const std::string& s) {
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

struct Handle {
  HINTERNET h = nullptr;
  ~Handle() {
    if (h) WinHttpCloseHandle(h);
  }
};

// Sends the request and passes each chunk of the body to `sink` (returns false to abort).
Result request(const std::wstring& route, const std::wstring& path,
               const std::function<bool(const char*, DWORD)>& sink) {
  ReentryGuard guard;
  Result result;
  const Config& cfg = config();

  URL_COMPONENTS url = {};
  url.dwStructSize = sizeof(url);
  wchar_t host[256] = {}, basePath[1024] = {};
  url.lpszHostName = host;
  url.dwHostNameLength = 256;
  url.lpszUrlPath = basePath;
  url.dwUrlPathLength = 1024;
  if (!WinHttpCrackUrl(cfg.serverUrl.c_str(), 0, 0, &url)) {
    result.error = "invalid server url";
    return result;
  }

  std::wstring target = std::wstring(basePath) + L"/music/" + route + L"?path=" +
                        fromUtf8(urlEncode(toUtf8(path)));

  Handle session{WinHttpOpen(L"RiffRacerReborn-Music/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                             WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
  if (!session.h) {
    result.error = "WinHttpOpen failed";
    return result;
  }
  WinHttpSetTimeouts(session.h, 10000, 10000, 30000, 120000);

  Handle connection{WinHttpConnect(session.h, host, url.nPort, 0)};
  Handle req{connection.h ? WinHttpOpenRequest(connection.h, L"GET", target.c_str(), nullptr, WINHTTP_NO_REFERER,
                                               WINHTTP_DEFAULT_ACCEPT_TYPES,
                                               url.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
                          : nullptr};
  if (!req.h) {
    result.error = "cannot open request";
    return result;
  }

  std::wstring headers = L"Authorization: Bearer " + cfg.token + L"\r\n";
  if (!WinHttpSendRequest(req.h, headers.c_str(), static_cast<DWORD>(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(req.h, nullptr)) {
    result.error = "server unreachable (error " + std::to_string(GetLastError()) + ")";
    return result;
  }

  DWORD status = 0, size = sizeof(status);
  WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                      &status, &size, WINHTTP_NO_HEADER_INDEX);
  result.status = status;

  char buffer[64 * 1024];
  for (;;) {
    DWORD read = 0;
    if (!WinHttpReadData(req.h, buffer, sizeof(buffer), &read)) {
      result.error = "connection lost while reading the response";
      return result;
    }
    if (read == 0) break;
    if (status == 200 && !sink(buffer, read)) {
      result.error = "cannot write the downloaded data";
      return result;
    }
  }

  if (status != 200) {
    result.error = "HTTP " + std::to_string(status);
    return result;
  }
  result.ok = true;
  return result;
}

}  // namespace

Result get(const std::wstring& route, const std::wstring& path, std::string& body) {
  body.clear();
  return request(route, path, [&](const char* data, DWORD n) {
    body.append(data, n);
    return true;
  });
}

Result download(const std::wstring& route, const std::wstring& path, const std::wstring& file) {
  ReentryGuard guard;
  HANDLE out = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (out == INVALID_HANDLE_VALUE) {
    Result r;
    r.error = "cannot create cache file";
    return r;
  }
  Result r = request(route, path, [&](const char* data, DWORD n) {
    DWORD written = 0;
    return WriteFile(out, data, n, &written, nullptr) && written == n;
  });
  CloseHandle(out);
  if (!r.ok) DeleteFileW(file.c_str());
  return r;
}

}  // namespace mod::http

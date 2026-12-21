#include "http.h"

#include <windows.h>
#include <winhttp.h>

#include <cctype>
#include <functional>

#include "common.h"

namespace mod::http {

namespace {

struct Handle {
  HINTERNET h = nullptr;
  ~Handle() {
    if (h) WinHttpCloseHandle(h);
  }
};

struct Options {
  bool anyStatus = false;           // pass the body of every status to the sink
  unsigned timeoutMs = 0;           // 0: default timeouts
  std::string* contentType = nullptr;
};

// Sends the request and passes each chunk of the body to `sink` (returns false to abort).
Result send(const Request& request, const std::function<bool(const char*, DWORD)>& sink,
            const Options& options = Options()) {
  ReentryGuard guard;
  Result result;

  URL_COMPONENTS url = {};
  url.dwStructSize = sizeof(url);
  url.dwHostNameLength = static_cast<DWORD>(-1);
  url.dwUrlPathLength = static_cast<DWORD>(-1);
  url.dwExtraInfoLength = static_cast<DWORD>(-1);
  if (!WinHttpCrackUrl(request.url.c_str(), 0, 0, &url) || !url.lpszHostName) {
    result.error = "invalid url";
    return result;
  }
  std::wstring host(url.lpszHostName, url.dwHostNameLength);
  std::wstring target = std::wstring(url.lpszUrlPath ? url.lpszUrlPath : L"", url.dwUrlPathLength) +
                        std::wstring(url.lpszExtraInfo ? url.lpszExtraInfo : L"", url.dwExtraInfoLength);
  if (target.empty()) target = L"/";

  Handle session{WinHttpOpen(L"RiffRacerReborn-Music/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                             WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
  if (!session.h) {
    result.error = "WinHttpOpen failed";
    return result;
  }
  if (options.timeoutMs) {
    const int t = static_cast<int>(options.timeoutMs);
    WinHttpSetTimeouts(session.h, t, t, t, t);
  } else {
    WinHttpSetTimeouts(session.h, 10000, 10000, 30000, 120000);
  }

  Handle connection{WinHttpConnect(session.h, host.c_str(), url.nPort, 0)};
  Handle req{connection.h ? WinHttpOpenRequest(connection.h, request.method.c_str(), target.c_str(), nullptr,
                                               WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                               url.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
                          : nullptr};
  if (!req.h) {
    result.error = "cannot open request";
    return result;
  }

  void* body = request.body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(request.body.data());
  DWORD bodySize = static_cast<DWORD>(request.body.size());
  const wchar_t* headers = request.headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : request.headers.c_str();
  if (!WinHttpSendRequest(req.h, headers, static_cast<DWORD>(-1), body, bodySize, bodySize, 0) ||
      !WinHttpReceiveResponse(req.h, nullptr)) {
    result.error = "server unreachable (error " + std::to_string(GetLastError()) + ")";
    return result;
  }

  DWORD status = 0, size = sizeof(status);
  WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                      &status, &size, WINHTTP_NO_HEADER_INDEX);
  result.status = status;
  const bool success = status >= 200 && status < 300;
  if (options.contentType) {
    wchar_t type[256];
    DWORD typeSize = sizeof(type);
    if (WinHttpQueryHeaders(req.h, WINHTTP_QUERY_CONTENT_TYPE, WINHTTP_HEADER_NAME_BY_INDEX, type, &typeSize,
                            WINHTTP_NO_HEADER_INDEX)) {
      *options.contentType = toUtf8(std::wstring(type, typeSize / sizeof(wchar_t)));
    }
  }
  const bool keep = success || options.anyStatus;

  char buffer[64 * 1024];
  for (;;) {
    DWORD read = 0;
    if (!WinHttpReadData(req.h, buffer, sizeof(buffer), &read)) {
      result.error = "connection lost while reading the response";
      return result;
    }
    if (read == 0) break;
    if (keep && !sink(buffer, read)) {
      result.error = "cannot write the downloaded data";
      return result;
    }
  }

  if (!success) {
    result.error = "HTTP " + std::to_string(status);
    return result;
  }
  result.ok = true;
  return result;
}

}  // namespace

Result fetch(const Request& request, std::string& body) {
  body.clear();
  return send(request, [&](const char* data, DWORD n) {
    body.append(data, n);
    return true;
  });
}

Result download(const Request& request, const std::wstring& file) {
  ReentryGuard guard;
  HANDLE out = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (out == INVALID_HANDLE_VALUE) {
    Result r;
    r.error = "cannot create cache file";
    return r;
  }
  Result r = send(request, [&](const char* data, DWORD n) {
    DWORD written = 0;
    return WriteFile(out, data, n, &written, nullptr) && written == n;
  });
  CloseHandle(out);
  if (!r.ok) DeleteFileW(file.c_str());
  return r;
}

Exchange exchange(const Request& request, std::string& body, unsigned timeoutMs) {
  body.clear();
  Exchange out;
  Options options;
  options.anyStatus = true;
  options.timeoutMs = timeoutMs;
  options.contentType = &out.contentType;
  Result r = send(
      request,
      [&](const char* data, DWORD n) {
        body.append(data, n);
        return true;
      },
      options);
  out.status = r.status;
  out.sent = r.status != 0 && (r.ok || r.error.rfind("HTTP ", 0) == 0);
  if (!out.sent) out.error = r.error;
  return out;
}

std::wstring encode(const std::wstring& s) {
  static const char hex[] = "0123456789ABCDEF";
  std::wstring out;
  for (unsigned char c : toUtf8(s)) {
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += static_cast<wchar_t>(c);
    } else {
      out += L'%';
      out += static_cast<wchar_t>(hex[c >> 4]);
      out += static_cast<wchar_t>(hex[c & 15]);
    }
  }
  return out;
}

}  // namespace mod::http

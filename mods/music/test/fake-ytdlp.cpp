// Stand-in for yt-dlp.exe (and ffmpeg.exe) in the Windows end-to-end test: answers the
// command lines of youtube_source.cpp without any network. Every call is appended to
// fake-ytdlp.log next to the executable.
//
// - --version: prints 2026.12.01;  -U: exits 0;
// - --flat-playlist -J ... ytsearch20:<q>: one result titled <q> (plus a live stream);
// - --flat-playlist -J ... <url with list=>: playlist "Road trip", 3 entries, the last with id "fail";
// - --flat-playlist -J ... watch?v=<id>: the single video <id>, titled "Linked song";
// - -o <template> ... watch?v=<id>: writes <id>.mp3 ("ID3fake-<id>", "ID3TPE1fake-<id>" with
//   --embed-metadata, as if tagged with an artist); id "fail" writes fail.webm and exits 1;
// - as ffmpeg.exe, -i <in> ... -ar 44100 ... <out>: writes "RESAMPLED:" + the input to <out>;
// - with FAKE_YTDLP_FAIL set in the environment: every call fails (YouTube unreachable).

#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

static std::string utf8(const std::wstring& s) {
  if (s.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
  std::string out(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n, nullptr, nullptr);
  return out;
}

static std::string jsonQuote(const std::string& s) {
  std::string out = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    out += c;
  }
  return out + "\"";
}

static std::string idFor(const std::string& query) {
  unsigned h = 2166136261u;
  for (unsigned char c : query) h = (h ^ c) * 16777619u;
  char id[16];
  snprintf(id, sizeof id, "s%08x", h);
  return id;
}

static void writeFileUtf8(const std::wstring& path, const std::string& content) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) return;
  DWORD written;
  WriteFile(f, content.data(), static_cast<DWORD>(content.size()), &written, nullptr);
  CloseHandle(f);
}

static void out(const std::string& s) {
  DWORD written;
  WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s.data(), static_cast<DWORD>(s.size()), &written, nullptr);
}

int main() {
  int argc = 0;
  wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  std::vector<std::wstring> args(argv + 1, argv + argc);

  wchar_t exe[MAX_PATH];
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  std::wstring dir(exe);
  dir.erase(dir.find_last_of(L"\\/") + 1);
  std::string line;
  for (const auto& a : args) line += "[" + utf8(a) + "] ";
  HANDLE log = CreateFileW((dir + L"fake-ytdlp.log").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (log != INVALID_HANDLE_VALUE) {
    line += "\r\n";
    DWORD written;
    WriteFile(log, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    CloseHandle(log);
  }

  auto has = [&](const wchar_t* flag) {
    for (const auto& a : args)
      if (a == flag) return true;
    return false;
  };
  const std::string target = args.empty() ? "" : utf8(args.back());

  if (has(L"--version")) {
    out("2026.12.01\n");
    return 0;
  }
  if (has(L"-U")) return 0;
  if (has(L"-ar")) {
    std::wstring input;
    for (size_t i = 0; i + 1 < args.size(); ++i)
      if (args[i] == L"-i") input = args[i + 1];
    HANDLE in = CreateFileW(input.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (in == INVALID_HANDLE_VALUE) return 1;
    std::string data(1 << 20, '\0');
    DWORD got = 0;
    ReadFile(in, &data[0], static_cast<DWORD>(data.size()), &got, nullptr);
    CloseHandle(in);
    data.resize(got);
    writeFileUtf8(args.back(), "RESAMPLED:" + data);
    return 0;
  }
  if (GetEnvironmentVariableW(L"FAKE_YTDLP_FAIL", nullptr, 0) > 0) return 1;

  if (has(L"--flat-playlist")) {
    if (target.rfind("ytsearch20:", 0) == 0) {
      std::string q = target.substr(11);
      out("{\"_type\":\"playlist\",\"extractor\":\"youtube:search\",\"title\":" + jsonQuote(q) +
          ",\"entries\":[{\"id\":" + jsonQuote(idFor(q)) + ",\"title\":" + jsonQuote(q) +
          ",\"channel\":\"Fake Channel\",\"duration\":200.0},"
          "{\"id\":\"live1\",\"title\":\"Radio\",\"channel\":\"X\",\"duration\":null,\"live_status\":\"is_live\"}]}\n");
      return 0;
    }
    if (target.find("list=") != std::string::npos) {
      out("{\"_type\":\"playlist\",\"title\":\"Road trip\",\"entries\":["
          "{\"id\":\"pl1\",\"title\":\"First\",\"channel\":\"Band\",\"duration\":100},"
          "{\"id\":\"pl2\",\"title\":\"Second\",\"channel\":\"Band\",\"duration\":110},"
          "{\"id\":\"fail\",\"title\":\"Broken\",\"channel\":\"Band\",\"duration\":120}]}\n");
      return 0;
    }
    size_t v = target.find("watch?v=");
    if (v != std::string::npos) {
      out("{\"_type\":\"video\",\"id\":" + jsonQuote(target.substr(v + 8)) +
          ",\"title\":\"Linked song\",\"channel\":\"Linker\",\"duration\":180}\n");
      return 0;
    }
    return 1;
  }

  // Fetch: -o <dir>\%(id)s.%(ext)s ... https://www.youtube.com/watch?v=<id>
  std::wstring templ;
  for (size_t i = 0; i + 1 < args.size(); ++i)
    if (args[i] == L"-o") templ = args[i + 1];
  size_t v = target.find("watch?v=");
  if (templ.empty() || v == std::string::npos) return 2;
  std::string id = target.substr(v + 8);
  std::wstring wid(id.begin(), id.end());
  auto output = [&](const wchar_t* ext) {
    std::wstring path = templ;
    path.replace(path.find(L"%(id)s"), 6, wid);
    path.replace(path.find(L"%(ext)s"), 7, ext);
    return path;
  };
  if (id == "fail") {
    writeFileUtf8(output(L"webm"), "partial");
    return 1;
  }
  writeFileUtf8(output(L"mp3"), std::string(has(L"--embed-metadata") ? "ID3TPE1" : "ID3") + "fake-" + id);
  return 0;
}

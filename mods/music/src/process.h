// Hidden child processes (yt-dlp, tar): no console window, output captured.
#pragma once

#include <windows.h>

#include <string>

namespace mod::process {

struct Result {
  bool started = false;
  bool timedOut = false;
  DWORD exitCode = 0;
  std::string out;  // standard output (bytes as written by the process)
};

// Runs `commandLine` (program and arguments, already quoted) without a window
// (CREATE_NO_WINDOW), with the environment of the game plus PYTHONUTF8=1. Standard output
// is captured, standard error discarded. The process is killed after `timeoutMs`.
Result run(const std::wstring& commandLine, DWORD timeoutMs);

}  // namespace mod::process

#include "process.h"

#include <vector>

#include "common.h"

namespace mod::process {

namespace {

// Environment of the game with PYTHONUTF8=1 (yt-dlp then writes UTF-8 whatever the code page).
std::vector<wchar_t> environment() {
  std::vector<wchar_t> block;
  LPWCH current = GetEnvironmentStringsW();
  if (current) {
    for (const wchar_t* p = current; *p; p += wcslen(p) + 1) {
      std::wstring entry(p);
      if (lower(entry).rfind(L"pythonutf8=", 0) == 0) continue;
      block.insert(block.end(), entry.begin(), entry.end());
      block.push_back(L'\0');
    }
    FreeEnvironmentStringsW(current);
  }
  const std::wstring added = L"PYTHONUTF8=1";
  block.insert(block.end(), added.begin(), added.end());
  block.push_back(L'\0');
  block.push_back(L'\0');
  return block;
}

void drain(HANDLE pipe, std::string& out) {
  DWORD available = 0;
  while (PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr) && available > 0) {
    char buffer[8192];
    DWORD got = 0;
    if (!ReadFile(pipe, buffer, sizeof buffer, &got, nullptr) || got == 0) return;
    out.append(buffer, got);
  }
}

}  // namespace

Result run(const std::wstring& commandLine, DWORD timeoutMs) {
  ReentryGuard guard;
  Result result;
  SECURITY_ATTRIBUTES inherit = {sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
  HANDLE readPipe = nullptr, writePipe = nullptr;
  if (!CreatePipe(&readPipe, &writePipe, &inherit, 0)) return result;
  SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
  HANDLE nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
                           OPEN_EXISTING, 0, nullptr);

  STARTUPINFOW startup = {};
  startup.cb = sizeof startup;
  startup.dwFlags = STARTF_USESTDHANDLES;
  startup.hStdInput = nul;
  startup.hStdOutput = writePipe;
  startup.hStdError = nul;
  PROCESS_INFORMATION info = {};
  std::wstring mutableLine = commandLine;
  std::vector<wchar_t> env = environment();
  // The process and the ones it starts (ffmpeg, started by yt-dlp) run in a job: on a
  // timeout the whole tree is stopped, and closing the job stops anything left over.
  HANDLE job = CreateJobObjectW(nullptr, nullptr);
  if (job) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits);
  }
  BOOL started = CreateProcessW(nullptr, &mutableLine[0], nullptr, nullptr, TRUE,
                                CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED, env.data(), nullptr,
                                &startup, &info);
  CloseHandle(writePipe);
  if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
  if (!started) {
    log(L"cannot start a process (error %lu)", GetLastError());
    if (job) CloseHandle(job);
    CloseHandle(readPipe);
    return result;
  }
  if (job && !AssignProcessToJobObject(job, info.hProcess)) {
    log(L"cannot put a process in a job (error %lu): its children are not stopped on a timeout", GetLastError());
    CloseHandle(job);
    job = nullptr;
  }
  ResumeThread(info.hThread);
  result.started = true;

  const DWORD start = GetTickCount();
  for (;;) {
    drain(readPipe, result.out);
    if (WaitForSingleObject(info.hProcess, 50) == WAIT_OBJECT_0) break;
    if (GetTickCount() - start > timeoutMs) {
      result.timedOut = true;
      if (job) {
        TerminateJobObject(job, 1);
        // Waits until every process of the job has ended, so that their files are closed.
        for (int i = 0; i < 100; ++i) {
          JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting = {};
          if (!QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &accounting, sizeof accounting,
                                         nullptr) ||
              accounting.ActiveProcesses == 0) {
            break;
          }
          Sleep(50);
        }
      } else {
        TerminateProcess(info.hProcess, 1);
      }
      WaitForSingleObject(info.hProcess, 5000);
      break;
    }
  }
  drain(readPipe, result.out);
  GetExitCodeProcess(info.hProcess, &result.exitCode);
  CloseHandle(info.hThread);
  CloseHandle(info.hProcess);
  if (job) CloseHandle(job);
  CloseHandle(readPipe);
  return result;
}

}  // namespace mod::process

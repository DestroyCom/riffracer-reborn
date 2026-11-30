// Proxy for xinput1_3.dll.
//
// The game imports xinput1_3.dll by ordinal. Windows loads the copy placed next
// to Game.exe first, which is how this mod gets loaded. Every XInput call is
// forwarded, by ordinal, to the real system DLL.

#include <windows.h>

#include "common.h"

namespace {

HMODULE g_real = nullptr;
INIT_ONCE g_once = INIT_ONCE_STATIC_INIT;

BOOL CALLBACK loadReal(PINIT_ONCE, PVOID, PVOID*) {
  wchar_t dir[MAX_PATH];
  UINT n = GetSystemDirectoryW(dir, MAX_PATH);
  for (const wchar_t* name : {L"\\xinput1_3.dll", L"\\xinput1_4.dll", L"\\xinput9_1_0.dll"}) {
    std::wstring path = std::wstring(dir, n) + name;
    g_real = LoadLibraryW(path.c_str());
    if (g_real) {
      mod::log(L"XInput forwarded to %ls", path.c_str());
      break;
    }
  }
  if (!g_real) mod::log(L"no system XInput DLL found: controllers are disabled");
  return TRUE;
}

FARPROC real(WORD ordinal, const char* name) {
  InitOnceExecuteOnce(&g_once, loadReal, nullptr, nullptr);
  if (!g_real) return nullptr;
  FARPROC p = GetProcAddress(g_real, MAKEINTRESOURCEA(ordinal));
  return p ? p : GetProcAddress(g_real, name);
}

constexpr DWORD kNotConnected = ERROR_DEVICE_NOT_CONNECTED;

}  // namespace

#define FORWARD(ordinal, name) \
  reinterpret_cast<decltype(&name)>(reinterpret_cast<void*>(real(ordinal, #name)))

extern "C" {

DWORD WINAPI XInputGetState(DWORD user, void* state) {
  auto f = FORWARD(2, XInputGetState);
  return f ? f(user, state) : kNotConnected;
}

DWORD WINAPI XInputSetState(DWORD user, void* vibration) {
  auto f = FORWARD(3, XInputSetState);
  return f ? f(user, vibration) : kNotConnected;
}

DWORD WINAPI XInputGetCapabilities(DWORD user, DWORD flags, void* caps) {
  auto f = FORWARD(4, XInputGetCapabilities);
  return f ? f(user, flags, caps) : kNotConnected;
}

void WINAPI XInputEnable(BOOL enable) {
  auto f = FORWARD(5, XInputEnable);
  if (f) f(enable);
}

DWORD WINAPI XInputGetDSoundAudioDeviceGuids(DWORD user, GUID* render, GUID* capture) {
  auto f = FORWARD(6, XInputGetDSoundAudioDeviceGuids);
  return f ? f(user, render, capture) : kNotConnected;
}

DWORD WINAPI XInputGetBatteryInformation(DWORD user, BYTE type, void* info) {
  auto f = FORWARD(7, XInputGetBatteryInformation);
  return f ? f(user, type, info) : kNotConnected;
}

DWORD WINAPI XInputGetKeystroke(DWORD user, DWORD reserved, void* keystroke) {
  auto f = FORWARD(8, XInputGetKeystroke);
  return f ? f(user, reserved, keystroke) : kNotConnected;
}

DWORD WINAPI XInputGetStateEx(DWORD user, void* state) {
  auto f = FORWARD(100, XInputGetStateEx);
  return f ? f(user, state) : kNotConnected;
}

}  // extern "C"

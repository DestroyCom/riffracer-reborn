// Entry point of the music mod (xinput1_3.dll).

#include <windows.h>

#include "common.h"
#include "hooks.h"
#include "vfs.h"

#ifndef MOD_VERSION
#define MOD_VERSION "dev"
#endif

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
  if (reason != DLL_PROCESS_ATTACH) return TRUE;
  DisableThreadLibraryCalls(instance);

  mod::loadConfig(instance);
  const mod::Config& cfg = mod::config();
  mod::log(L"Riff Racer Reborn music mod %hs loaded", MOD_VERSION);

  if (!cfg.enabled()) {
    mod::log(L"riffracer-reborn.ini: [server] url and token are required, music drive disabled");
    return TRUE;
  }

  mod::vfs::init();
  if (mod::hooks::install()) {
    mod::log(L"music drive %lc: -> %ls", cfg.driveLetter, cfg.serverUrl.c_str());
  } else {
    mod::log(L"hooks not installed, music drive disabled");
  }
  return TRUE;
}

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
    mod::log(L"riffracer-reborn.ini: no music source ([jellyfin] url and user, or [server] url and token), "
             L"music drive disabled");
    return TRUE;
  }
  // Credentials (password, API key, token) are never written to the log.
  if (cfg.jellyfinEnabled()) {
    mod::log(L"Jellyfin: %ls, user \"%ls\", %ls", cfg.jellyfinUrl.c_str(), cfg.jellyfinUser.c_str(),
             cfg.jellyfinApiKey.empty() ? L"password" : L"API key");
  }
  if (cfg.serverEnabled()) mod::log(L"server music: %ls", cfg.serverUrl.c_str());

  mod::vfs::init();
  if (mod::hooks::install()) {
    mod::log(L"music drive %lc: ready", cfg.driveLetter);
  } else {
    mod::log(L"hooks not installed, music drive disabled");
  }
  return TRUE;
}

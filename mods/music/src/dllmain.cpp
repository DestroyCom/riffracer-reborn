// Entry point of the music mod (xinput1_3.dll).

#include <windows.h>

#include "common.h"
#include "hooks.h"
#include "relay.h"
#include "vfs.h"
#include "web.h"

#ifndef MOD_VERSION
#define MOD_VERSION "dev"
#endif

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
  if (reason != DLL_PROCESS_ATTACH) return TRUE;
  DisableThreadLibraryCalls(instance);

  mod::loadConfig(instance);
  const mod::Config& cfg = mod::config();
  mod::log(L"Riff Racer Reborn music mod %hs loaded", MOD_VERSION);

  // The drive is always there: its "Settings" folder opens the settings page,
  // even before any music source is configured.
  mod::vfs::init();
  if (mod::hooks::install()) {
    mod::log(L"music drive %lc: ready", cfg.driveLetter);
  } else {
    mod::log(L"hooks not installed, music drive disabled");
  }
  // Relay between the game and its server (see relay.h): the hooks redirect ParseOctane.dll to it.
  mod::relay::start();
  // Settings page, served from a thread of its own (it starts once DllMain has returned).
  mod::web::start();
  return TRUE;
}

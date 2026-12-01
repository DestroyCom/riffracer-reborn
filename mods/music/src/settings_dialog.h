// Settings window of the music mod, opened from the "Settings" folder of the music drive.
#pragma once

namespace mod::settings {

// Window title and control ids, also used by the Windows test harness.
constexpr const wchar_t* kWindowTitle = L"Riff Racer Reborn - Music settings";
enum ControlId : int {
  kJellyfinUrl = 101,
  kJellyfinUser = 102,
  kJellyfinPassword = 103,
  kJellyfinApiKey = 104,
  kServerUrl = 105,
  kServerToken = 106,
  kStatus = 110,
  kTest = 120,
  kSave = 121,
  kCancel = 122,
};

// Shows the settings window and waits until it is closed. Returns true if new settings were saved.
// Does nothing (returns false) if the window is already open or was closed less than a few seconds ago:
// the game lists a folder several times in a row.
bool show();

}  // namespace mod::settings

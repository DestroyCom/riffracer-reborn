// Relay between the game and its server.
//
// The game reads its server address from ParseOctane.dll. When the game opens that file, the
// hooks hand it a copy whose address is http://127.0.0.1:<relay port> (the original is never
// written). The relay forwards every request of the game to the server chosen by the mod,
// over HTTP or HTTPS.
#pragma once

#include <optional>
#include <string>

namespace mod::relay {

// Starts the relay on a thread of its own: listens, then prepares the copy of ParseOctane.dll.
void start();

// Path of the copy of ParseOctane.dll to hand to the game, or nothing when the game must keep
// its own (relay off, ReRiff installed, unknown file...). Waits for the relay to be ready (5 s at most).
std::optional<std::wstring> parseOctaneCopy();

// Called by the hooks when the game opens an audio file for reading (full path of the file
// on disk, the local copy for the virtual drive). Its SHA-256 goes on the next tracks.
void audioFileOpened(const std::wstring& path);

// Listening port, 0 when the relay is off.
unsigned port();

// For the settings page: {"mode":"starting|server|offline|off","active":URL,"probes":[{"server","result"}]}.
std::string stateJson();

}  // namespace mod::relay

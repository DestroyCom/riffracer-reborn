# Music mod

Adds a drive to the Riff Racer file browser with your own Jellyfin music library, and optionally the music shared by a Riff Racer Reborn server. A song selected on this drive is downloaded to a local cache, then analysed by the game as a local file.

**Status: experimental.** Tested on Windows by the CI with a test program that uses the same functions as the game. The drive has been validated with the game through a server; the direct Jellyfin connection is tested by the CI only.

## How it works

```
Game.exe ── file browser ──► xinput1_3.dll (this mod) ──► your Jellyfin server
                                                     └──► Riff Racer Reborn server (optional, shared music)
```

- The game loads `xinput1_3.dll` (controller support) from its own folder first. The mod is named after this DLL, forwards every controller call to the Windows DLL, and installs hooks on the Windows file functions.
- The drive (`R:` by default) appears in the list of drives. Its folders are listed from your Jellyfin server, queried directly by the mod: your credentials stay on your computer, and a Jellyfin server reachable only on your local network works.
- When the game opens a song, the mod downloads it into `riffracer-reborn-cache\` next to the game, then hands the local file to the game. Later openings use the cache.
- Optionally, a Riff Racer Reborn server can share its host's library (`GET /music/list`, `GET /music/file`, protected by a token). Its folders appear next to yours; a folder whose name is already used gets ` (server)` appended.

## Jellyfin account

The mod signs in as a Jellyfin user, with either:

- the **password** of the user: any user can do it; or
- an **API key** (Jellyfin Dashboard → API Keys): only administrators can create one.

The password and the key are only sent to your Jellyfin server and are never written to the log. Prefer `https://` when the Jellyfin server is reached over the Internet.

## Shared music (server hosts)

A host can share a library with the players of a Riff Racer Reborn server:

| Variable | Description |
|---|---|
| `MUSIC_TOKEN` | Shared secret required by the `/music` routes. Long random value, e.g. `openssl rand -hex 32` |
| `JELLYFIN_URL` | Jellyfin server address, as reachable from the Riff Racer Reborn server |
| `JELLYFIN_API_KEY` | Jellyfin API key (Dashboard → API Keys) |
| `JELLYFIN_USER` | Jellyfin user whose library and playlists are shared |

Anyone holding the token can browse and download the shared library.

## Drive layout

```
R:\Jellyfin\                      your Jellyfin server
├── Artists\<artist>\<album (year)>\<NN - title>.<ext>
├── Albums\<artist - album>\<NN - title>.<ext>
├── Playlists\<playlist>\<artist - title>.<ext>
└── Recently added\<artist - title>.<ext>
R:\Jellyfin (server)\             library shared by the server, same layout (optional)
R:\Settings\                      opens the settings window (always present)
```

MP3, FLAC, WAV and Ogg Vorbis files are served unchanged. Other formats (AAC, Opus...) are transcoded to MP3 by Jellyfin.

## Installation

1. Download `riffracer-reborn-music-mod.zip` from the `/mods` page of the server (same version as the server), or from the [latest release](https://github.com/DestroyCom/riffracer-reborn/releases/latest/download/riffracer-reborn-music-mod.zip).
2. Copy `xinput1_3.dll` into the game folder, next to `Game.exe`.
3. Start the game. The music drive appears in the file browser. Open `R:\Settings` to fill in your Jellyfin server (see below).

Instead of step 3, `riffracer-reborn.ini.example` can be copied next to the DLL as `riffracer-reborn.ini` and filled in by hand.

**Linux / Steam Deck (Proton):** add `WINEDLLOVERRIDES="xinput1_3=n,b" %command%` to the launch options of the game, otherwise Proton uses its built-in `xinput1_3.dll`.

## Settings window

Opening the `Settings` folder of the drive in the game's file browser shows a settings window:

- Jellyfin address, user, password or API key;
- address and music token of a Riff Racer Reborn server (optional);
- **Test** checks the connection, **Save** writes `riffracer-reborn.ini` and applies the settings without restarting the game.

The game waits while the window is open, as with a message box. In exclusive fullscreen the game is minimised while the window is shown, as with Alt+Tab. The window is in French when Windows is in French, in English otherwise.

## Configuration

`riffracer-reborn.ini`, next to the DLL (written by the settings window, or by hand):

| Section | Key | Default | Description |
|---|---|---|---|
| `jellyfin` | `url` | | Address of your Jellyfin server (`http://` or `https://`) |
| `jellyfin` | `user` | | Jellyfin user whose library and playlists are shown |
| `jellyfin` | `password` | *(empty)* | Password of the user |
| `jellyfin` | `api_key` | | API key, used instead of the password when set |
| `server` | `url` | | Address of a Riff Racer Reborn server sharing music (optional) |
| `server` | `token` | | Value of `MUSIC_TOKEN` on that server |
| `drive` | `letter` | `R` | Drive letter. Must not be used by a real drive |
| `cache` | `max_size_mb` | `2048` | Maximum size of the cache; the least recently played songs are removed first |

A source is used when it is complete (`[jellyfin]` with `url` and `user`, `[server]` with `url` and `token`). Without any source the drive only contains `Settings`.

## Troubleshooting

`riffracer-reborn.log`, next to the DLL, records the configuration, every listing and download, and errors.

| Symptom | Check |
|---|---|
| No log file | The DLL is not loaded: file name, folder, Proton launch option |
| `no music source yet` | Nothing configured: open `R:\Settings` in the game, or fill `riffracer-reborn.ini` |
| `Jellyfin: wrong user name or password` | `user` and `password` in `[jellyfin]` |
| `Jellyfin user "..." not found` | `user` does not exist on the server (API key mode) |
| `Jellyfin ...: HTTP 401` | API key revoked or wrong |
| `server unreachable` | Address and port of the Jellyfin server or of the Riff Racer Reborn server, firewall |
| `server music unavailable: HTTP 401` | Token different from `MUSIC_TOKEN` |

## Uninstallation

Delete `xinput1_3.dll`, `riffracer-reborn.ini`, `riffracer-reborn.log` and the `riffracer-reborn-cache` folder from the game folder.

## Building

32-bit Windows DLL, built with MinGW-w64 (from Linux or Windows) and CMake:

```bash
cmake -S mods/music -B mods/music/build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build mods/music/build
```

| Path | Content |
|---|---|
| `src/dllmain.cpp` | Entry point: configuration, hooks |
| `src/xinput.cpp`, `src/xinput1_3.def` | Forwarding of the XInput functions (same ordinals as the Windows DLL) |
| `src/hooks.cpp` | Hooks on the file functions (`FindFirstFileW`, `CreateFileW`, `GetFileAttributesW`...) |
| `src/vfs.cpp` | Virtual drive: tree of the sources, listings, cache, downloads |
| `src/jellyfin.cpp` | Jellyfin source: sign-in, folders, direct or transcoded downloads |
| `src/server_source.cpp` | Music shared by a Riff Racer Reborn server |
| `src/json.cpp`, `src/names.cpp` | JSON reader, file names valid on Windows |
| `src/http.cpp` | HTTP client (WinHTTP) |
| `test/` | Unit tests (native), Windows test program and fake servers, run by the CI (`.github/workflows/mod-music.yml`) |
| `third_party/minhook/` | [MinHook](https://github.com/TsudaKageyu/minhook) 1.3.4 (BSD 2-Clause) |

# Music mod

Adds a drive to the Riff Racer file browser that contains the music of a Riff Racer Reborn server: Jellyfin library first, other sources (YouTube) planned. A song selected on this drive is downloaded to a local cache, then analysed by the game as a local file.

**Status: experimental.** Tested on Windows by the CI with a test program that uses the same functions as the game; not yet validated with the game itself.

## How it works

```
Game.exe ── file browser ──► xinput1_3.dll (this mod) ──► Riff Racer Reborn server ──► Jellyfin
```

- The game loads `xinput1_3.dll` (controller support) from its own folder first. The mod is named after this DLL, forwards every controller call to the Windows DLL, and installs hooks on the Windows file functions.
- The drive (`R:` by default) appears in the list of drives. Its folders are listed by the server (`GET /music/list`).
- When the game opens a song, the mod downloads it (`GET /music/file`) into `riffracer-reborn-cache\` next to the game, then hands the local file to the game. Later openings use the cache.
- The mod only knows the server. Music sources are implemented on the server, so a new source does not require a new version of the mod.

## Server requirements

A Riff Racer Reborn server with a music source and a token:

| Variable | Description |
|---|---|
| `MUSIC_TOKEN` | Shared secret required by the `/music` routes. Long random value, e.g. `openssl rand -hex 32` |
| `JELLYFIN_URL` | Jellyfin server address, as reachable from the Riff Racer Reborn server |
| `JELLYFIN_API_KEY` | Jellyfin API key (Dashboard → API Keys) |
| `JELLYFIN_USER` | Jellyfin user whose library and playlists are exposed |

Anyone holding the token can browse and download the exposed library.

## Drive layout (Jellyfin)

```
R:\Jellyfin\
├── Artists\<artist>\<album (year)>\<NN - title>.<ext>
├── Albums\<artist - album>\<NN - title>.<ext>
├── Playlists\<playlist>\<artist - title>.<ext>
└── Recently added\<artist - title>.<ext>
```

MP3, FLAC, WAV and Ogg Vorbis files are served unchanged. Other formats (AAC, Opus...) are transcoded to MP3 by Jellyfin.

## Installation

1. Download `riffracer-reborn-music-mod.zip` from the `/mods` page of the server (same version as the server), or from the [latest release](https://github.com/DestroyCom/riffracer-reborn/releases/latest/download/riffracer-reborn-music-mod.zip).
2. Copy `xinput1_3.dll` into the game folder, next to `Game.exe`.
3. Copy `riffracer-reborn.ini.example` next to it as `riffracer-reborn.ini` and set `url` and `token`.
4. Start the game. The music drive appears in the file browser.

**Linux / Steam Deck (Proton):** add `WINEDLLOVERRIDES="xinput1_3=n,b" %command%` to the launch options of the game, otherwise Proton uses its built-in `xinput1_3.dll`.

## Configuration

`riffracer-reborn.ini`, next to the DLL:

| Section | Key | Default | Description |
|---|---|---|---|
| `server` | `url` | *(required)* | Address of the Riff Racer Reborn server (`http://` or `https://`) |
| `server` | `token` | *(required)* | Value of `MUSIC_TOKEN` on the server |
| `drive` | `letter` | `R` | Drive letter. Must not be used by a real drive |
| `cache` | `max_size_mb` | `2048` | Maximum size of the cache; the least recently played songs are removed first |

Without `url` or `token`, the drive is disabled and the DLL only forwards controller calls.

## Troubleshooting

`riffracer-reborn.log`, next to the DLL, records the configuration, every listing and download, and errors.

| Symptom | Check |
|---|---|
| No log file | The DLL is not loaded: file name, folder, Proton launch option |
| `[server] url and token are required` | `riffracer-reborn.ini` missing or incomplete |
| `list "" failed: HTTP 401` | Token different from `MUSIC_TOKEN` |
| `list "" failed: HTTP 404` | No music source configured on the server |
| `server unreachable` | Server address, firewall, reverse proxy |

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
| `src/vfs.cpp` | Virtual drive: listings, cache, downloads |
| `src/http.cpp` | HTTP client (WinHTTP) |
| `test/` | Windows test program and fake servers, run by the CI (`.github/workflows/mod-music.yml`) |
| `third_party/minhook/` | [MinHook](https://github.com/TsudaKageyu/minhook) 1.3.4 (BSD 2-Clause) |

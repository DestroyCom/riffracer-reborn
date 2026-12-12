# Music mod

Adds a drive to the Riff Racer file browser with your own Jellyfin music library, optionally the music shared by a Riff Racer Reborn server, and optionally YouTube searches and playlists. A song selected on this drive is downloaded to a local cache, then analysed by the game as a local file.

**Status: experimental.** Tested on Windows by the CI with a test program that uses the same functions as the game. The drive has been validated with the game through a server; the direct Jellyfin connection is tested by the CI only.

## How it works

```
Game.exe ── file browser ──► xinput1_3.dll (this mod) ──► your Jellyfin server
                                                     ├──► Riff Racer Reborn server (optional, shared music)
                                                     └──► yt-dlp + ffmpeg on this PC (optional, YouTube)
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

## YouTube (optional)

**Off by default.** Downloading from YouTube is against YouTube's terms of service. The mod only does it if you enable it yourself, for your own use, on your own PC; the Riff Racer Reborn server is never involved.

- Enable it with the **YouTube** box of the settings window (or `enabled=1` in `[youtube]`).
- The first time, the mod downloads [yt-dlp](https://github.com/yt-dlp/yt-dlp) and an [ffmpeg build](https://github.com/yt-dlp/FFmpeg-Builds) (about 100 MB once extracted) from their official GitHub releases into `riffracer-reborn-tools\`. Each file is checked against the SHA-256 sums published with the release; a file that does not match is deleted. yt-dlp updates itself once a day, or with the **Update** button of the settings window.
- The game stops (image and sound) while it waits for the drive, so YouTube is queried in the background: when the game starts, the mod installs the tools and refreshes the saved searches and playlists. A search or playlist whose results are not there yet shows a `Searching - come back in a moment` folder: go back and open it again a few seconds later. After a failure it shows `Search failed - see riffracer-reborn.log` for 30 seconds, then tries again.
- `YouTube\Search\New search` opens a search window: type a query, the 20 first videos are shown and the query is saved as a folder of `YouTube\Search\`.
- Playlists are added in the settings window (address containing `list=`) and appear under their title in `YouTube\Playlists\` (under their address until fetched). Private playlists and videos are not supported.
- A song is downloaded as MP3 (192 kbit/s) and kept in `riffracer-reborn-youtube\`: these songs are not removed by the cache size limit, and are listed in `YouTube\Downloaded\`. Lives, premieres and videos without a duration are left out.
- Songs carry their ID3 tags, which the game uses to identify them (shared tracks, leaderboards): artist and title, taken from `Artist - Title` video titles, else from YouTube's music data or the channel (`Artist - Topic` channels give `Artist`). `(Official Video)`, `[Clip officiel]`, `(Lyrics)`, `(HD)` and the like are removed from the title. Songs downloaded by earlier versions of the mod, without tags, are downloaded again when opened.
- The first songs of a search or playlist (3, `prefetch` in `[youtube]`) are downloaded in the background as soon as it is listed, into `riffracer-reborn-youtube\prefetch\`: opening them is immediate. They move to `riffracer-reborn-youtube\` when opened; those never opened are deleted after a week. Other songs are downloaded when the game opens them, and the game waits for them (about 10 seconds).
- Search and playlist results are stored, refreshed in the background after a day, and reused when YouTube cannot be reached.
- No YouTube account, no cookies: nothing is sent to YouTube but the searches and playlist addresses you saved, and the videos you open or list (the first ones of each listing are downloaded in advance).
- **Windows only for now.** Under Proton the YouTube folder may not work yet.

## Drive layout

```
R:\Jellyfin\                      your Jellyfin server
├── Artists\<artist>\<album (year)>\<NN - title>.<ext>
├── Albums\<artist - album>\<NN - title>.<ext>
├── Playlists\<playlist>\<artist - title>.<ext>
└── Recently added\<artist - title>.<ext>
R:\Jellyfin (server)\             library shared by the server, same layout (optional)
R:\YouTube\                       YouTube, when enabled
├── Search\New search\            opens the search window; then the results of the last search
├── Search\<query>\<channel - title>.mp3
├── Playlists\<playlist>\<NN - channel - title>.mp3
└── Downloaded\<channel - title>.mp3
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
- YouTube: the opt-in box, the version of the tools (**Update**), the saved searches and playlists (**Remove**, **Add**). Saving with YouTube enabled installs the tools first if they are missing;
- **Test** checks the connection, **Save** writes `riffracer-reborn.ini` and applies the settings without restarting the game.

The game waits while the window is open, as with a message box. The window is shown above the game and in the taskbar; in exclusive fullscreen the game is minimised while the window is shown, as with Alt+Tab, and comes back when it is closed. The window is in French when Windows is in French, in English otherwise.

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
| `youtube` | `enabled` | `0` | `1` shows `R:\YouTube` (see [YouTube](#youtube-optional)) |
| `youtube` | `search1`, `search2`... | | Saved searches (numbered from 1, no gap) |
| `youtube` | `playlist1`, `playlist2`... | | Playlist addresses (numbered from 1, no gap) |
| `youtube` | `prefetch` | `3` | First songs of each search or playlist downloaded in advance (0 to 20; `0` downloads only the songs the game opens) |
| `youtube` | `tools_url` | *(GitHub)* | Other location of `yt-dlp.exe`, `SHA2-256SUMS`, `ffmpeg.zip` and `checksums.sha256` (tests) |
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
| `YouTube tools installation failed: ... checksum mismatch` | A download was corrupted or altered: it was deleted and is retried 5 minutes later |
| `tar.exe not found` | The ffmpeg archive is extracted with `tar.exe`, part of Windows 10 and later |
| `yt-dlp failed (exit code 1)` | YouTube changed: press **Update** in the settings window, or the video is private or removed |
| `stored results used` | YouTube unreachable: the stored results are shown |
| `Search failed - see riffracer-reborn.log` folder | The lines `YouTube "s/q/..."` or `YouTube "p/..."` of the log give the reason (tools, yt-dlp); tried again 30 seconds later |
| `fetching "..." again (outdated copy)` | A song downloaded without tags by an earlier version is downloaded again with its tags |

## Uninstallation

Delete `xinput1_3.dll`, `riffracer-reborn.ini`, `riffracer-reborn.log` and the `riffracer-reborn-cache`, `riffracer-reborn-youtube` and `riffracer-reborn-tools` folders from the game folder.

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
| `src/youtube_source.cpp`, `src/youtube_data.cpp` | YouTube source: listings and downloads through yt-dlp, results and index files |
| `src/youtube_tools.cpp`, `src/process.cpp` | Installation (checked downloads) and update of yt-dlp and ffmpeg, hidden processes |
| `src/settings_dialog.cpp`, `src/search_dialog.cpp` | Settings and YouTube search windows |
| `src/json.cpp`, `src/names.cpp` | JSON reader, file names valid on Windows |
| `src/http.cpp` | HTTP client (WinHTTP) |
| `test/` | Unit tests (native), Windows test program and fake servers, run by the CI (`.github/workflows/mod-music.yml`) |
| `third_party/minhook/` | [MinHook](https://github.com/TsudaKageyu/minhook) 1.3.4 (BSD 2-Clause) |

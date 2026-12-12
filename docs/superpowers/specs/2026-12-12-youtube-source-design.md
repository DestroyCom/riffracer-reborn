# YouTube music source (music mod): design

Status: approved in conversation, 2026-12-12.

## Intent

The README lists "YouTube in game" as Planned. The server is used by its owner and a few friends. What matters is YouTube's catalogue: many songs exist only as YouTube videos (not on streaming platforms, not downloadable elsewhere), so without this the players could never race on them. Durability matters too: once a song has been fetched, it must stay playable even if the video disappears.

## Goals

- From the game's file browser, search YouTube and pick a result as a song.
- Paste YouTube playlists and browse them as folders.
- Every fetched song stays on the player's PC and stays listed, playable offline.
- Nothing to install by hand besides the mod.

## Non-goals

- Live streams, private videos, signed-in YouTube accounts (age-restricted or members-only videos).
- Proton/Wine (Steam Deck, Linux): Windows first. The YouTube source only has to work on Windows for now; Proton is looked at later.
- A text field drawn inside the game (an overlay hooking DirectX). Possible later if the window turns out to be a real nuisance.
- Server-side downloading or a cache shared between players.

## Anti-goals

- Enabled by default. The repository and the image are public: downloading from YouTube is against YouTube's terms of service, so the source is off until the player turns it on, and the documentation says so plainly.
- Freezing the game with no feedback for a long time, or leaving console windows popping up.
- Losing a fetched song to the existing cache trimming.

## Constraints

- The mod is a 32-bit Windows DLL (`xinput1_3.dll`) built with MinGW. See `mods/music/README.md`. The rest of the mod also runs under Proton; YouTube targets Windows only for now, but must not break the mod there (when the tools cannot run, the YouTube folder shows the error, as other sources do).
- The game only decodes MP3, FLAC, WAV and Ogg Vorbis; YouTube serves Opus/WebM and AAC/M4A, so a conversion is required.
- The game's file browser shows folder and file names only and has no text input; it waits while the mod works (as for `R:\Settings` and Jellyfin downloads).
- Naming rules of `docs/IN-GAME.md` (ASCII, Windows-valid names, `<Channel> - <Title>.mp3`, `NN - ` prefixes in playlists).

## Approaches considered

1. **Server-side** (yt-dlp + ffmpeg in the Docker image, served through the shared-source routes `/music/...`): nothing on the players' PCs and a shared cache, but a bigger image, datacenter IPs often blocked by YouTube, and the server would distribute the files.
2. **Mod-side (chosen by the owner)**: each player's mod runs yt-dlp and ffmpeg on their own PC. The game reads the file locally anyway; each player downloads from their own home IP; no load on the server. Cost: about 100 MB of tools per player (downloaded automatically) and more C++.
3. **Legal catalogue instead (Jamendo API)**: rejected by the owner, the point is YouTube's catalogue.

## Design

### Drive layout

Shown only when the YouTube source is enabled.

```
R:\YouTube\
  Search\
    New search\                opens the search window; then lists the results of that search
    <query>\                   one folder per saved search
      <Channel> - <Title>.mp3
  Playlists\
    <Playlist title>\          one folder per playlist URL saved in the settings
      NN - <Channel> - <Title>.mp3
  Downloaded\                  every song fetched so far, playable offline
    <Channel> - <Title>.mp3
```

### Search

- Listing `New search` opens a small window over the game (same mechanism as `R:\Settings`: owned by the game window, game disabled while it is open; the game is minimised in exclusive fullscreen). One text field, Search and Cancel buttons, a "Searching..." state.
- The query is saved in `riffracer-reborn.ini` and becomes a folder under `Search\`. The listing of `New search` returns the results of the search just made, so the player sees them without going back.
- 20 results per search (`ytsearch20:`, flat extraction: id, title, channel, duration). Live streams and items without a duration are dropped.
- Results are kept on disk with the search, so folders list instantly and offline; a search is re-run when its results are older than 24 hours and the network is available.
- Saved searches can be removed from the settings window.

### Playlists

- The settings window gets a field to add a YouTube playlist URL, and a list to remove them. Stored in the ini.
- A playlist folder lists the playlist's entries in order, refreshed like searches.

### Fetching a song

- When the game opens a song, the mod runs yt-dlp with a hidden window (`CREATE_NO_WINDOW`): best audio stream, converted to MP3 by ffmpeg, written to a temporary file then moved in place. Timeout and errors are logged in `riffracer-reborn.log`, as for Jellyfin.
- The size reported to the game before download is estimated from the duration (as `Item.size` already allows).
- Fetched songs go to a separate folder, `riffracer-reborn-youtube\` next to the game (`<videoId>.mp3` plus an index file with title, channel, duration and date). This folder is **not** subject to `[cache] max_size_mb` trimming: that is what makes `Downloaded\` durable. A song already present is never fetched again, even if the video is gone.

### Tools

- `yt-dlp.exe` and `ffmpeg.exe` are downloaded by the mod into `riffracer-reborn-tools\` next to the game, from their official GitHub releases (yt-dlp: `yt-dlp/yt-dlp`; ffmpeg: a Windows build published on GitHub such as `yt-dlp/FFmpeg-Builds`), and checked against the SHA-256 checksums published with the release.
- Download happens when the player enables YouTube in the settings window (with progress shown there), or at first use if the tools are missing.
- yt-dlp updates itself (`-U`) at most once a day, on first use; the settings window has an "Update tools" button and shows the installed version.
- ffmpeg comes as a zip. Windows 10 and later ship `tar.exe`, which extracts zip files: using it is fine for now. A zip library in `third_party/` (e.g. miniz) is the option for when Proton support is looked at.

### Settings window

New YouTube section: "Enable YouTube" checkbox (off by default) with one line on the terms of service, tools status and "Update tools", playlists (add URL, remove), saved searches (remove). Saved with the existing Save button.

### Configuration

New ini sections, written by the settings window: `[youtube] enabled=0|1`, the saved searches and the playlist URLs (format left to the builder, e.g. numbered keys). `riffracer-reborn.ini.example` and the README configuration table are updated.

### Documentation

- `mods/music/README.md`: YouTube section (what it does, terms-of-service warning, disk usage, folders to delete on uninstall: `riffracer-reborn-tools\`, `riffracer-reborn-youtube\`).
- `docs/architecture.md`: the constraint "each source must comply with the terms of service" gets the exception: the YouTube source is opt-in, off by default, and the player's choice.
- README features table: YouTube in game → Experimental once shipped.

### Tests

Unit tests for naming and the search/playlist result parsing (yt-dlp JSON), and a Windows test (CI) with a fake `yt-dlp.exe` that writes a known file, covering search, listing, fetching, the `Downloaded` folder and cache isolation. No test hits YouTube.

## Left to the builder

- Exact yt-dlp command lines and output parsing.
- Ini format for the lists, file names of the stored results and index.
- Choice of the ffmpeg build (must be a reputable GitHub release with published checksums).
- Whether listing `New search` can return results directly in practice; if the game does not re-list the folder, fall back to showing the new folder under `Search\`.

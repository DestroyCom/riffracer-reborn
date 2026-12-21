# Architecture

## Overview

```
                 ┌───────────────────────────── Player PC ─────────────────────────────┐
                 │                                                                     │
                 │  Riff Racer (Game.exe)                                              │
                 │   ├── ParseOctane.dll  ──── game API (HTTP) ───────────┐            │
                 │   └── mods/ (planned)  ──── mod API (HTTP) ────────────┤            │
                 │                                                        │            │
                 └────────────────────────────────────────────────────────┼────────────┘
                                                                          ▼
                                                   ┌──────── server/ (Docker) ────────┐
                 Browser ── website ─────────────► │  modules: parse, web, ...        │
                                                   └──────────────────────────────────┘
```

| Directory | Role | Language |
|---|---|---|
| `server/` | Hosted server: game API, website, and the server side of mods | TypeScript (Node 22, Fastify) |
| `mods/` | Code running **inside the game**, on the player PC (DLL) | C++ (the game is a 32-bit Windows executable) |
| `docs/` | Documentation | Markdown |

## Server modules

The server is split into **modules** (`server/src/<module>/index.ts`). Each module registers its routes and reads its own configuration section.

| Module | Role |
|---|---|
| `parse` | Parse-compatible API used by the game: objects stored in SQLite (`DATA_DIR/parse.sqlite`, see `store.ts`), files (tracks, ghosts) in `DATA_DIR/files`; Configuration, Version and News answered by the server; daily and weekly play counters reset at the end of each UTC day and week; on-demand import of tracks and scores from the archive of the original servers (`archive.ts`, on unless `ARCHIVE_IMPORT=false`) |
| `leaderboards` | Read-only JSON API for the website (`/api/leaderboards`, `/api/players/:id`), computed from the stored scores, tracks, game profiles and ghosts. Game constants (cars, paints, driver levels) are in `game-data.ts` |
| `web` | Website: project page (`/`), `ParseOctane.dll` patcher (`/connect`), mods (`/mods`), tracks (`/tracks`), leaderboards (`/leaderboards`), player profiles (`/players/<id>`) |
| `music` | Optional library shared with the players of the music mod (`/music/list`, `/music/file`); players connect their own Jellyfin directly from the mod |
| `backup` | Optional weekly public backups of the game data on the Internet Archive (`server/src/backup`, `GET /api/backup`), enabled by `IA_ACCESS_KEY` / `IA_SECRET_KEY` |

### Adding a module

1. Create `server/src/<name>/index.ts`:
   ```ts
   import type { ServerModule } from "../module.js";

   export const myModule: ServerModule = {
     name: "my-module",
     enabled: (config) => Boolean(config.myModule.url), // optional
     register(app, config) {
       app.get("/my-module/status", async () => ({ ok: true }));
     },
   };
   ```
2. Add its configuration section to `server/src/config.ts` (read from environment variables).
3. Add it to the list in `server/src/modules.ts`.
4. Document its variables in the README and in `docker-compose.yml`.
5. Add tests in `server/test/`.

Rule: **a module never depends on another module.** Shared code goes to the root of `server/src/` (for example `store.ts`, the store of game objects, opened by the first module that uses it).

## Website

Static files in `server/src/web/public/`, served by the `web` module:

| File | Role |
|---|---|
| `index.html` | Project page |
| `connect.html` | `ParseOctane.dll` patcher; the server injects `PUBLIC_URL` into it |
| `mods.html` | Mods page; the server injects its address, music sources and the availability of the mod archive (`/*SERVER_INFO*/null`) |
| `tracks.html` | Tracks converted by the players, with search, genre filter and sort, loaded from `/api/leaderboards` |
| `leaderboards.html` | Leaderboards: tracks, players and ranking of a track (`#track/<id>`), loaded from `/api/leaderboards`. Old `#player/<id>` links redirect to `/players/<id>` |
| `players.html` | Player profile, loaded from `/api/players/<id>` (response shape documented at the top of its script) |
| `style.css` | Shared styles |
| `i18n.js` | Shared translation helper (English, French) |
| `patch-dll.js` | Patch logic, shared by the page, the command-line script and the tests |

Pages reference assets with a content hash (`/style.css?v=<hash>`) and are sent with `Cache-Control: no-cache`, so that a CDN never mixes versions. The Docker image builds the music mod and serves it at `/downloads/riffracer-reborn-music-mod.zip`.

No build step and no external resource: the pages work on any self-hosted instance. Tokens and components are described in [DESIGN.md](DESIGN.md).

## Game mods: music sources

Goal: selecting, in the game, a song that is not stored on the player PC (Jellyfin library, YouTube, etc.), with nothing to install except the mod.

### Design

The game lists folders and opens audio files (MP3, OGG, FLAC, WAV) with its own file browser. A mod (DLL loaded by the game) adds a virtual drive to this browser. When a song is selected, the mod downloads it to a local cache, and the game analyses it as usual.

Two kinds of sources:

- **Personal sources, in the mod (C++, `mods/music`)**: the player's own Jellyfin server, configured in `riffracer-reborn.ini` and queried directly by the mod. The player's credentials stay on their computer, and a Jellyfin server reachable only on the player's local network works. Sources: `mods/music/src/jellyfin.cpp`. YouTube is also a personal source: searches, playlists and downloads run on the player's PC with yt-dlp and ffmpeg (`mods/music/src/youtube_source.cpp`).
- **Shared sources, on the server (TypeScript, `server/src/music`)**: a library shared by the host with the players of a server (`GET /music/list`, `GET /music/file`, protected by `MUSIC_TOKEN`). Its folders appear on the drive next to the personal sources. Sources that need server-side processing (conversion) belong here.

```
Game ─► mod (DLL) ─► player's Jellyfin                       (personal)
                 └─► GET /music/... ─► server ─► "jellyfin"   (shared, optional)
                                              └─► ...
```

Both sides use the same drive layout and the same naming rules (Windows-valid names, case-insensitive de-duplication): `server/src/music/tree.ts` on the server, `mods/music/src/names.cpp` in the mod.

Adding a shared source means implementing the `MusicSource` interface (`server/src/music/source.ts`) in `server/src/music/sources/<name>.ts` and registering it in `server/src/music/sources/index.ts`:
- `list(key)`: content of a folder (artists, albums, playlists, search results...);
- `open(key)`: audio file of a song, in a format decoded by the game (MP3, FLAC, WAV, Ogg Vorbis).

Adding a personal source means implementing `mod::sources::Source` (`mods/music/src/sources.h`) in the mod. The mod implementation is described in [mods/music](../mods/music).

Constraints:
- **Credentials**: the player's credentials (Jellyfin password or API key) are only sent to the player's Jellyfin server and never written to the mod log. Credentials of shared sources stay on the server.
- **Terms of service**: downloading from YouTube is against YouTube's terms of service. The YouTube source is therefore opt-in and off by default, runs only on the player's PC (never on a server, never for other players), uses no account and supports no private content. The tools are downloaded from their official releases and checked against the published SHA-256 sums.
- **Mod loading**: the game loads `XINPUT1_3.dll` from its own folder first. A DLL with this name placed next to `Game.exe` is therefore loaded automatically and forwards controller calls to the Windows DLL. Steam file verification does not remove it, since it is not part of the game.

### Game servers (relay of the mod)

The mod hooks `CreateFileW`/`CreateFileA`: when the game opens its `ParseOctane.dll` for reading, it gets a copy (`%LOCALAPPDATA%\RiffRacerReborn\ParseOctane-<hash>\`, same file dates, which the .NET loader requires) whose address slot holds `http://127.0.0.1:5146`. Behind that address, the relay (`mods/music/src/relay.cpp`) forwards each request to the server chosen at launch (first of `[network]` that answers `GET /classes/Version`, HTTPS allowed since WinHTTP does the TLS), rewriting Parse file URLs so that ghosts are fetched through it. When none answers, `mods/music/src/parse_store.cpp` answers instead: a C++ port of `server/src/parse` storing JSON files on the player's PC. The relay adds `AudioSha256` to the tracks the game creates (`track_hash.cpp`). It stays off when ReRiff is installed (it rewrites `ParseOctane.dll` itself).

## Game constraints

- **Server address in `ParseOctane.dll`**: 31 characters maximum, `http://` only. See `server/src/web/public/patch-dll.js` (and `mods/music/src/parse_octane.cpp`, same rules, for the mod's copy).
- **Game network client**: .NET Framework 4.5 (2015). Modern HTTPS is not supported: the server must be reachable over plain HTTP.
- **In-game news panel**: plain text only, no accented characters.
- **Game files** (`*.dll`, `Game.exe`...) belong to their publisher and must never be committed.

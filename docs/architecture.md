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
| `parse` | Parse-compatible API used by the game: objects stored in SQLite (`DATA_DIR/parse.sqlite`, see `store.ts`), files (tracks, ghosts) in `DATA_DIR/files`; Configuration, Version and News answered by the server; daily and weekly play counters reset at the end of each UTC day and week |
| `leaderboards` | Read-only JSON API for the website (`/api/leaderboards`), computed from the stored scores and tracks |
| `web` | Website: project page (`/`), `ParseOctane.dll` patcher (`/connect`), mods (`/mods`), tracks (`/tracks`), leaderboards (`/leaderboards`) |
| `music` | Music sources for the music mod (`/music/list`, `/music/file`) |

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
| `leaderboards.html` | Leaderboards: tracks, players, ranking of a track (`#track/<id>`) and scores of a player (`#player/<id>`), loaded from `/api/leaderboards` |
| `style.css` | Shared styles |
| `i18n.js` | Shared translation helper (English, French) |
| `patch-dll.js` | Patch logic, shared by the page, the command-line script and the tests |

Pages reference assets with a content hash (`/style.css?v=<hash>`) and are sent with `Cache-Control: no-cache`, so that a CDN never mixes versions. The Docker image builds the music mod and serves it at `/downloads/riffracer-reborn-music-mod.zip`.

No build step and no external resource: the pages work on any self-hosted instance. Tokens and components are described in [DESIGN.md](DESIGN.md).

## Game mods: music sources

Goal: selecting, in the game, a song that is not stored on the player PC (Jellyfin library, YouTube, etc.), with nothing to install except the mod.

### Design

The game lists folders and opens audio files (MP3, OGG, FLAC, WAV) with its own file browser. A mod (DLL loaded by the game) adds a virtual drive to this browser. When a song is selected, the mod downloads it to a local cache, and the game analyses it as usual.

Each new music source must not require changes to the C++ code. Responsibilities are split as follows:

- **The mod (C++, `mods/`)** is small and generic. It requests the list of folders and songs from the server, downloads the selected file and hands it to the game. It does not know where the music comes from.
- **The server (TypeScript)** implements each source: Jellyfin connection, YouTube search, conversion to MP3... Each source is a server module.

```
Game ─► mod (DLL) ─► GET /music/...  ─► server ─► "jellyfin" module
                                              └─► "youtube" module
                                              └─► ...
```

Adding a music source therefore means implementing the `MusicSource` interface (`server/src/music/source.ts`) in `server/src/music/sources/<name>.ts` and registering it in `server/src/music/sources/index.ts`:
- `list(key)`: content of a folder (artists, albums, playlists, search results...);
- `open(key)`: audio file of a song, in a format decoded by the game (MP3, FLAC, WAV, Ogg Vorbis).

Name sanitisation (Windows rules), de-duplication, path resolution and caching are handled by `server/src/music/tree.ts`, common to every source. The mod implementation is described in [mods/music](../mods/music).

Constraints:
- **Credentials**: service credentials (Jellyfin API key, etc.) stay on the server and are never sent to the game.
- **Terms of service**: each source must comply with the terms of the service it uses. For YouTube in particular, this must be checked before any implementation.
- **Mod loading**: the game loads `XINPUT1_3.dll` from its own folder first. A DLL with this name placed next to `Game.exe` is therefore loaded automatically and forwards controller calls to the Windows DLL. Steam file verification does not remove it, since it is not part of the game.

## Game constraints

- **Server address in `ParseOctane.dll`**: 31 characters maximum, `http://` only. See `server/src/web/public/patch-dll.js`.
- **Game network client**: .NET Framework 4.5 (2015). Modern HTTPS is not supported: the server must be reachable over plain HTTP.
- **In-game news panel**: plain text only, no accented characters.
- **Game files** (`*.dll`, `Game.exe`...) belong to their publisher and must never be committed.

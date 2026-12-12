# Several servers and offline play (mod): design

Status: approved by the owner, 2026-12-12.

## Intent

Today a player chooses a server by patching `ParseOctane.dll` (`/connect`), once per server, and Steam file verification undoes it. The owner wants three things, in this order:

1. **Durability.** If Riff Racer Reborn stops, or its server is down, players must keep playing, including creating new tracks. The project must not become a single point of failure, as Parse and later rebane's server were.
2. **Several servers without repatching.** Reborn by default, plus any other compatible server (rebane's archive, a ReRiff or LAN server, a friend's instance), chosen from the mod.
3. **The small extras seen in ReRiff** that fit the mod: scrobbling, song identity by file hash, high sample rate files.

## Goals

- With the mod installed, the game talks to the server(s) of the mod's list, whatever address is written in `ParseOctane.dll` (original, patched for Reborn, patched for another server). No file of the game is modified on disk.
- A list of servers, in order, edited on the mod's settings page. At launch, the first one that answers is used.
- When none answers (or when the player chooses it), an **offline server inside the mod**: the game sees an online, free-conversion server; tracks, scores, ghosts and profile are stored on the player's PC.
- Modern HTTPS to the servers (the relay uses WinHTTP): with the mod, a server no longer needs plain HTTP or the 31-character address limit.
- Scrobbling of races to Last.fm and ListenBrainz.
- Each track created through the mod carries the SHA-256 of its audio file.
- Audio files above 44.1 kHz are handed to the game resampled to 44.1 kHz.

## Non-goals

- Synchronising offline data to a server later (scores, tracks and ghosts made offline stay offline). Possible follow-up: an export/import on the settings page.
- Switching server in the middle of a session (object ids and session tokens belong to one server). A change on the settings page applies at the next launch.
- CJK fonts: ReRiff patches the engine's font atlases, far deeper than this mod goes. Players who need them are pointed to ReRiff.
- Replacing `/connect`: players without the mod still patch their DLL, and the page stays.
- Proton/Steam Deck validation: must not break there, checked later (as for YouTube).

## Anti-goals

- Writing to the game folder's original files (`ParseOctane.dll`, `Parse.dll`...). Uninstalling the mod must give back the game exactly as it was.
- A game that hangs at startup because a server is slow: probing is bounded (a few seconds in total).
- Silently mixing data of two servers.
- Copying RiffRacer-Offline (no licence): ideas only, credited.

## Constraints

- One DLL: the game only loads our code through `xinput1_3.dll`. The relay lives in the same DLL as the music mod (it becomes the "Riff Racer Reborn mod", the music drive being one of its features). Each feature can be turned off in `riffracer-reborn.ini`.
- `Game.exe` is a C++/CLI mixed-mode executable; `ParseOctane.dll` is a plain .NET assembly loaded by the CLR the first time managed code needs it, long after `xinput1_3.dll` is loaded (it is a native import of `Game.exe`). The server address is a 32-byte ASCII slot in `ParseOctane.dll` (`server/src/web/public/patch-dll.js`). A DLL patched by `/connect` loads fine, so the CLR does not reject a modified `ParseOctane.dll`.
- The game's Parse client: .NET 4.5 `HttpWebRequest`, no modern TLS, which is why it must talk to `http://127.0.0.1` here.
- The offline server must behave like `server/src/parse` (query operators, update operations, batch, users, files, fixed Configuration/Version/News) since the game was tested against it.
- ReRiff is MIT (reuse allowed with its notice, GPL-3 compatible); RiffRacer-Offline has no licence (inspiration only).

## Approaches considered

### How the game is pointed at the mod

1. **Redirect the opening of `ParseOctane.dll` (chosen).** The mod already hooks `CreateFileW`. When the game (the CLR) opens `<game>\ParseOctane.dll`, the mod opens instead a copy it generated, identical except for the address slot: `http://127.0.0.1:<relay port>`. The copy lives in `%LOCALAPPDATA%\RiffRacerReborn\` and is regenerated when the original changes. Works with any `ParseOctane.dll` the patcher recognises; nothing on disk changes in the game folder.
2. **Patch the slot in memory** after the CLR maps the file (hook on `MapViewOfFile`, then write into the copy-on-write view). Same result, more fragile (timing, protections). Kept as plan B if (1) fails on a real Windows.
3. **Redirect sockets** (hook `connect`/`getaddrinfo` to send the game's server to 127.0.0.1). Needs the DLL to already point to a plain HTTP server; fails with the original DLL (HTTPS). Rejected.
4. **Replace `Parse.dll`** with an in-process implementation (RiffRacer-Offline's way). Overwrites game files and re-signs assemblies; offline only. Rejected (anti-goals).

### Offline fallback

1. **Offline server in the relay (chosen):** the relay answers the game itself from a local store, using the same Parse semantics as `server/src/parse`, ported to C++. One code path for the game whatever the mode.
2. Ship Reborn's Node server to players: needs Node or a 50 MB bundle and a process to manage. Rejected.

## Design

### Relay

- Listens on `127.0.0.1:<port>` (`[network] port`, default 5146, next free one up to +9 like the settings page). Separate from the settings page listener: the game's requests carry none of its anti-CSRF headers.
- **ReRiff installed:** ReRiff rewrites `ParseOctane.dll` so that it asks `ReRiff.ClientConfig.dll` for its server, and already has its own server list and fallback. When `ReRiff.ClientConfig.dll` is next to `Game.exe` (or the slot is not found), the relay stays off and the DLL is not redirected; the music drive keeps working. The owner does not want to compete head-on with ReRiff.
- If the relay cannot listen, the DLL is not redirected and the game uses the address in its own DLL, as without the mod.
- Forwards to the active server with WinHTTP: method, path, query, body, `Content-Type` and every `X-Parse-*` header; returns status, `Content-Type` and body.
- File URLs: in responses, every Parse file URL (`{"__type":"File","url":...}` and the `/files/<name>` upload answer) is rewritten to `http://127.0.0.1:<port>/_file?u=<encoded URL>`, which the relay fetches. So the game never needs to reach the server itself (HTTPS, other hosts).
- Logs one line per request (method, path, status, duration), never session tokens or bodies.

### Server list and choice at launch

`riffracer-reborn.ini`:

```ini
[network]
; 0: the mod leaves the game's server alone (the address written in ParseOctane.dll).
enabled=1
port=5146
; Servers, in order of preference. The first that answers at launch is used.
server1=https://riffracer.stroyco.eu
; server2=http://riffapi.hobune.stream
; Offline server on this PC when no server answers (1), or never (0).
offline=1
; Only the offline server, even if a server answers.
offline_only=0
```

- Defaults: the Reborn server, then offline.
- At launch, the relay probes every server **in parallel** with `GET /classes/Version` (headers of the game's Parse app id, 3 s timeout). The first server **in list order** that answers 200 with a `results` array wins. Probing starts in `DllMain`'s thread start, so it runs while the game boots; a game request arriving before the choice waits for it (3 s at most).
- The choice holds for the session. The settings page shows the active server (or "offline"), the result of each probe, lets the player edit and reorder the list, and says that changes apply at the next launch.
- If the active server stops answering during the session, requests fail as they would without the mod (the game already handles an unreachable server); the log says so.

### Offline server

- Store: `%LOCALAPPDATA%\RiffRacerReborn\offline\`, one JSON file per class (written atomically: temporary file then replace), files in `files\`. Loaded at first use, kept in memory, saved after each change.
- Same behaviour as `server/src/parse`: find (where with `$lt $lte $gt $gte $ne $in $nin $all $exists $regex $or $and`, Date and Pointer values, order, limit, skip, keys, count), get, create, update (`Increment Delete Add AddUnique Remove`), delete, `/batch`, `POST` with `_method: GET`, `/users` signup, `/login`, `/logout`, `/users/me`, `/files`, `/events`. Daily and weekly play counters reset as in `counters.ts`.
- Fixed answers: `Configuration` with `TrackConversionCost` 0 (track creation is free offline), `Version`, and a `News` item saying in English that the game is in offline mode and scores stay on this PC (plain text, no accents, see `docs/IN-GAME.md`).
- Passwords: salted SHA-256 via Windows BCrypt (local store, single player: no need for scrypt).
- C++ port in `mods/music/src/parse_*.cpp`, unit-tested in `test/unit.cpp` with the cases of `server/test` that apply.

### Extras from ReRiff

- **Scrobbling.** The relay sees the race: an update of a `Track` incrementing `Plays` (race start, "now playing"), then a `Score` creation for that track (race finished, scrobble with the start time). Artist and title come from the `Track` object (from the answers already relayed, or fetched). Works with any server and offline.
  - ListenBrainz: the player pastes their user token on the settings page.
  - Last.fm: each player enters their own Last.fm API key and secret on the settings page (owner's decision, as in ReRiff; the page links to Last.fm's API account form), then web authentication from the settings page (`last.fm/api/auth` → callback on the settings page → `auth.getSession`); session key stored in the ini.
  - Off by default; failures are logged and retried once later in the session, never shown in game.
- **Audio hash.** The hooks already see the audio files the game opens (local or `R:`). When the game creates a `Track`, the relay adds `AudioSha256`: the SHA-256 of the last audio file it opened (computed in the background, cached by path, size and date). Servers store it as any other field. For untagged files (empty artist), the relay adds `AudioSha256` to the game's `Track` lookup, so two different untagged songs no longer share a leaderboard (ReRiff's rule).
- **High sample rate.** When the game opens a FLAC or WAV above 44.1 kHz, the hook hands it a 44.1 kHz copy made with ffmpeg in the cache (ffmpeg downloaded and checked as for YouTube, without yt-dlp, after the player agrees on the settings page). Without ffmpeg, the file is handed as is and the log says why. Songs of the `R:` drive are asked already at 44.1 kHz from Jellyfin when the format allows.

### Documentation and site

- `mods/music/README.md` (renamed "Riff Racer Reborn mod" in its title), `riffracer-reborn.ini.example`, `docs/architecture.md`: relay, server list, offline, extras.
- `/connect` and `/mods` pages: with the mod, no patching needed; offline play explained.
- Credits (README and site footer): ReRiff (MIT) for the server list with probing and local fallback, race scrobbling, hash identity and 44.1 kHz resampling ideas; RiffRacer-Offline for showing that offline track creation is possible. Any ReRiff code reused keeps its MIT notice in `mods/music/third_party/`.

### Order of work

1. **Proof first:** redirection of `ParseOctane.dll` + relay forwarding to one server. Wine harness test with a fake `ParseOctane.dll`, then a test build run by the owner on Windows with the real game. If the CLR does not go through `CreateFileW`, switch to plan B before anything else.
2. Server list, probing, settings page.
3. Offline server.
4. Scrobbling, audio hash, resampling.

## Left to the builder

- Exact WinHTTP settings, thread model of the relay (one thread per connection, as `web.cpp`).
- Which `server/test` cases are ported to the C++ unit tests.
- Exact settings page layout, following `docs/DESIGN.md`.

## To verify on the owner's PC

- The CLR opens `ParseOctane.dll` through `CreateFileW` (step 1).
- The `Track`/`Score` sequence the relay relies on for scrobbling (log of one race).
- That the game mis-analyses FLAC/WAV above 44.1 kHz (ReRiff's issue #2) before shipping the resampling.

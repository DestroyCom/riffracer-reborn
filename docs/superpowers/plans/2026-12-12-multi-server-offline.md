# Several Servers and Offline Play Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Let the mod point the game at a list of servers without patching any game file, fall back to an offline server inside the mod, and add race scrobbling, audio hashes and 44.1 kHz resampling.

**Architecture:** The `CreateFileW` hook hands the CLR a generated copy of `ParseOctane.dll` whose address slot is `http://127.0.0.1:<relay port>`. A relay (own listener, one thread per connection like `web.cpp`) forwards each game request to the server chosen at launch (WinHTTP, HTTPS allowed), or answers it from an offline Parse store that ports `server/src/parse`. Portable logic (slot patching, server choice, Parse queries and store, race detection, scrobble payloads, audio headers) lives in files without Windows calls and is unit-tested natively; Windows plumbing stays thin and is tested by the Windows harness.

**Tech Stack:** C++17, MinGW-w64 i686, Win32 (WinHTTP via `http.cpp`, Winsock, BCrypt), CMake; tests: `test/unit.cpp` (native), `test/harness.cpp` + `test/fake-server.mts` on `windows-latest` (`.github/workflows/mod-music.yml`), plus a small C# program compiled on the runner with .NET Framework's `csc.exe` to prove the CLR path.

**Spec:** `docs/superpowers/specs/2026-12-12-multi-server-offline-design.md`

## Global Constraints

- No file of the game folder is written. Generated copy: `%LOCALAPPDATA%\RiffRacerReborn\ParseOctane-<first 16 hex of the original's SHA-256>.dll`.
- Relay: `127.0.0.1` only, `[network] port` default 5146, next free port up to +9. Slot value: `http://127.0.0.1:<port>` (no trailing `/`, at most 31 characters, same slot rules as `server/src/web/public/patch-dll.js`).
- No redirect (game left alone, music drive still on) when: `[network] enabled=0`, the relay cannot listen, the slot is not found, or `ReRiff.ClientConfig.dll` is next to `Game.exe`. Each case logged once.
- `[network]` keys: `enabled` (1), `port` (5146), `server1`..`serverN` (default `server1=https://riffracer.stroyco.eu`), `offline` (1), `offline_only` (0).
- Probe: `GET <server>/classes/Version`, all servers in parallel, 3 s timeout each; winner = first in list order answering 200 with a JSON `results` array; none → offline if `offline=1`, else no redirect. Game requests wait for the choice (3 s max). The choice is fixed for the session.
- Offline store: `%LOCALAPPDATA%\RiffRacerReborn\offline\<Class>.json` + `files\`; `Configuration.TrackConversionCost` = 0; News text plain ASCII, no accents.
- Log: one line per relayed request (method, path without query, status, ms). Never session tokens, bodies, Last.fm/ListenBrainz secrets.
- Scrobbling off by default; each player's own Last.fm API key and secret; ListenBrainz user token.
- Track field added by the relay: `AudioSha256` (lowercase hex).
- Resampling: FLAC and WAV above 44,100 Hz only, with ffmpeg, after the player's consent on the settings page.
- Settings page texts in English and French, tokens of `docs/DESIGN.md`.
- Credits: ReRiff (MIT) and RiffRacer-Offline (ideas only, no code) in `mods/music/README.md` and the site footer.

## Review Focus

1. A `ParseOctane.dll` already patched by `/connect` to another server, or the original one: the copy is generated from either (slot found through the known URLs or the markers), and regenerated when the original changes (different hash), never served stale.
2. The game opening `ParseOctane.dll` with a relative path, another case (`parseoctane.DLL`), or `\\?\` prefix: still redirected; any other file named `ParseOctane.dll` outside the game folder: not redirected.
3. A server that answers the probe with HTML (Cloudflare error page, captive portal) or a 200 without `results`: not chosen.
4. Upstream returning 4xx/5xx with a Parse error body: status and body reach the game unchanged (the SDK reads `code`/`error`).
5. Offline store file truncated or invalid JSON (crash during write): the class starts empty, the bad file is kept as `<Class>.json.bad`, the game keeps running.

---

## File Structure

| File | Responsibility |
|---|---|
| `src/parse_octane.h/.cpp` (create) | Portable: find and patch the address slot (port of `patch-dll.js`) |
| `src/network_config.h/.cpp` (create) | Portable: `[network]` settings, server choice from probe results |
| `src/relay.h/.cpp` (create) | Windows: listener, forwarding, file URL rewrite, probe, routing to offline |
| `src/parse_query.h/.cpp` (create) | Portable: port of `server/src/parse/query.ts` |
| `src/parse_store.h/.cpp` (create) | Portable: offline store (classes, users, files, counters) and the Parse routes (port of `server/src/parse/index.ts`) |
| `src/race.h/.cpp` (create) | Portable: race start/end detection from relayed exchanges, Last.fm signature and ListenBrainz payload |
| `src/scrobble.cpp` (create) | Windows: sending scrobbles, Last.fm web auth |
| `src/audio_info.h/.cpp` (create) | Portable: sample rate from FLAC/WAV headers |
| `src/json.h/.cpp` (modify) | Add a writer and object setters |
| `src/http.h/.cpp` (modify) | Raw exchange returning every status and the response `Content-Type` |
| `src/hooks.cpp` (modify) | `ParseOctane.dll` redirect, last audio file opened, resampled file redirect |
| `src/common.h/.cpp`, `src/web.cpp`, `src/web_page.cpp` (modify) | Settings, page sections |
| `test/unit.cpp`, `test/harness.cpp`, `test/fake-server.mts`, `test/clr-probe/` (modify/create) | Tests |

---

### Task 1: Patch the address slot (portable)

**Files:** Create `mods/music/src/parse_octane.h/.cpp`; modify `test/unit.cpp`, `CMakeLists.txt`, unit build line in `.github/workflows/mod-music.yml`.

**Interfaces:** Produces `namespace mod::parseoctane { std::optional<size_t> findSlot(const std::string& dll); bool patch(std::string& dll, const std::string& url); std::string readUrl(const std::string& dll); }` (`patch` returns false when the URL breaks `checkUrl` rules or the slot is missing).

- [ ] **Step 1: Failing tests** in `unit.cpp`, on a synthetic DLL `junk + "system\0\0" + slot(32) + "User\0" + junk`:
  - slot holding `https://parseapi.back4app.com` → found, `patch(dll,"http://127.0.0.1:5146")` true, `readUrl` == `"http://127.0.0.1:5146"`, bytes after the URL in the slot are 0, size unchanged.
  - slot holding `http://other.example.com:8080` (already patched) → found via markers.
  - no markers → `findSlot` empty, `patch` false, dll untouched.
  - marker present but no `User\0` after the slot → empty (unexpected structure).
  - `patch` with a 32-character URL or `http://a/b` → false.
- [ ] **Step 2:** Run the unit build (`g++ -std=c++17 -Wall -Wextra -Werror -Imods/music/src -o unit mods/music/test/unit.cpp mods/music/src/json.cpp mods/music/src/names.cpp mods/music/src/youtube_data.cpp mods/music/src/parse_octane.cpp && ./unit`; later tasks append their portable files to this line), expect compile failure.
- [ ] **Step 3:** Implement, mirroring `patch-dll.js` (`KNOWN_URLS`, markers, `checkUrl` regex `^https?://[A-Za-z0-9.-]+(:\d{1,5})?$`, 31 max).
- [ ] **Step 4:** Unit tests pass. Add the file to `CMakeLists.txt` and to the unit line of the workflow.
- [ ] **Step 5:** Commit `Mod: find and patch the server address of ParseOctane.dll`.

### Task 2: Redirect ParseOctane.dll and relay to one server (the proof)

**Files:** Create `src/relay.h/.cpp`, `test/clr-probe/ParseOctane.cs`, `test/clr-probe/Probe.cs`; modify `src/hooks.cpp`, `src/http.h/.cpp`, `src/dllmain.cpp`, `src/common.h/.cpp` (`[network] enabled, port, server1`), `test/harness.cpp`, `test/fake-server.mts`, workflow.

**Interfaces:**
- Consumes Task 1.
- Produces `namespace mod::relay { void start(); /* listens, then prepares the copy */ std::optional<std::wstring> parseOctaneCopy(); /* path of the generated copy once ready, empty when no redirect */ unsigned port(); }`.
- Produces `mod::http::Exchange exchange(const Request&, std::string& body)` with `struct Exchange { bool sent; unsigned status; std::string contentType; std::string error; }`: any method, any status, request headers passed through.

- [ ] **Step 1: Failing harness checks** (`harness.cpp`, new section run when `ParseOctane.dll` exists next to the harness): copy of the fixture DLL (Task 1's synthetic layout, written by the harness before `LoadLibrary`) opened with `CreateFileW(L"ParseOctane.dll")`, `CreateFileW(dir + L"PARSEOCTANE.dll")` and `\\?\` + full path → content's slot reads `http://127.0.0.1:5146`; the file on disk is unchanged (after the run, the workflow compares it with the bytes the harness wrote); `GET http://127.0.0.1:5146/classes/Version` returns the fake server's body; `PUT /classes/Track/x` with a JSON body returns the fake server's 404 Parse error body and status 404; a `ParseOctane.dll` in a subfolder is not redirected. `fake-server.mts` gets minimal `/classes/Version` (200 `{"results":[{"Ver":100}]}`) and `/classes/Track/:id` (404 `{"code":101,"error":"Object not found."}`) routes on the existing port.
- [ ] **Step 2: Failing CLR proof.** `test/clr-probe/ParseOctane.cs`: assembly `ParseOctane` with `public static class Slot { public static readonly byte[] Bytes = { ...synthetic layout... }; }` (array initializer data is stored verbatim in the image). `Probe.cs`: P/Invoke `LoadLibraryW("xinput1_3.dll")` first, then call a `[MethodImpl(NoInlining)]` method that reads `Slot.Bytes` and prints the URL; exit 0 when it is `http://127.0.0.1:5146`. Workflow (Windows job): compile both with `C:\Windows\Microsoft.NET\Framework\v4.0.30319\csc.exe` (`/target:library`, then `/r:ParseOctane.dll /platform:x86`), run from `work/`.
- [ ] **Step 3:** Run the Windows job, expect both to fail.
- [ ] **Step 4: Implement.** In `hooks.cpp`'s `CreateFileW`/`CreateFileA` detours: when the full path (`GetFullPathNameW`, `\\?\` stripped, case-insensitive) equals `<Game.exe folder>\ParseOctane.dll` and `relay::parseOctaneCopy()` has a value, open the copy instead with the caller's flags. `relay::start()` from `DllMain` (after hooks): bind first (port range), then read the original under `ReentryGuard`, skip when `ReRiff.ClientConfig.dll` exists, patch, write the copy only if missing (name from the hash). Forwarding: keep method, path, query, body, `Content-Type`, `X-Parse-*`; return status, `Content-Type`, body; `Connection: close`.
- [ ] **Step 5:** Windows job green (harness + CLR probe). Log line on success: `ParseOctane.dll redirected to the relay (http://127.0.0.1:5146)`.
- [ ] **Step 6:** Commit `Mod: the game talks to a local relay, ParseOctane.dll untouched`, push, and post the CI build artifact to the owner for a test with the real game (expected log lines, how to check the game reaches the server). **Stop here until the owner reports.** If the real game is not redirected: implement plan B (patch the slot in the view returned by `MapViewOfFile`/`NtMapViewOfSection` for a section created from a `ParseOctane.dll` handle) and repeat this step.

### Task 3: File URLs through the relay

**Files:** Modify `src/relay.cpp`, `test/harness.cpp`, `test/fake-server.mts`.

**Interfaces:** Produces `std::string mod::relay::rewriteFileUrls(const std::string& json, unsigned port)` (portable helper placed in `network_config.cpp` so the unit test can reach it).

- [ ] **Step 1: Failing tests.** Unit: `{"a":{"__type":"File","name":"n","url":"https://x.example/f/n"}}` → url becomes `http://127.0.0.1:5146/_file?u=https%3A%2F%2Fx.example%2Ff%2Fn`; upload answer `{"name":"n","url":"http://s/files/data/n"}` rewritten; a `url` field outside a File object and outside an upload answer left alone; non-JSON body returned unchanged. Harness: `POST /files/g.ghost` through the relay, then `GET` the returned URL → same bytes.
- [ ] **Step 2:** Run, expect failure.
- [ ] **Step 3:** Implement (rewrite on responses whose `Content-Type` is JSON; `/_file` fetches the decoded URL only if it is `http(s)`).
- [ ] **Step 4:** Tests pass. **Step 5:** Commit `Mod relay: game files fetched through the relay`.

### Task 4: Server list, probing, settings page

**Files:** Create `src/network_config.h/.cpp`; modify `src/common.*` (move `[network]` there), `src/relay.cpp`, `src/web.cpp`, `src/web_page.cpp`, `riffracer-reborn.ini.example`, tests.

**Interfaces:** Produces `struct NetworkSettings { bool enabled=true; unsigned port=5146; std::vector<std::wstring> servers; bool offline=true; bool offlineOnly=false; }`; `struct ProbeResult { unsigned status; std::string body; bool sent; }`; `int chooseServer(const NetworkSettings&, const std::vector<ProbeResult>&)` → index of the server, `-1` = offline, `-2` = no redirect; `mod::relay::State relay::state()` (`active` URL or `offline`, per-server probe text) for the page; `GET /api/network`, `POST /api/network` (saves, "applies at next launch").

- [ ] **Step 1: Failing unit tests** for `chooseServer`: second server answers first but first answers too → 0; first 503, second 200 `{"results":[]}` → 1; HTML 200 → skipped; all fail with offline=1 → -1, offline=0 → -2; `offlineOnly` → -1 without looking at results; empty list → -1.
- [ ] **Step 2:** Run, fail. **Step 3:** Implement; probes run in threads, joined with a 3 s deadline; game requests wait on an event (3 s).
- [ ] **Step 4:** Harness: ini with `server1=http://127.0.0.1:1` (closed) and `server2=` fake server → requests reach the fake server; `GET /api/network` shows server2 active. Page section "Servers" (list with up/down, add, remove, offline toggle, active server). **Step 5:** Commit `Mod: list of servers, first one answering is used`.

### Task 5: Parse queries in C++ (portable)

**Files:** Create `src/parse_query.h/.cpp`; modify `src/json.h/.cpp`, `test/unit.cpp`.

**Interfaces:** Produces `std::string json::write(const Value&)`, `Value& Value::set(const std::string& key, Value v)`, `void Value::erase(const std::string& key)`; `namespace mod::parse { struct FindOptions { const json::Value* where=nullptr; std::string order; std::optional<long> limit, skip; std::string keys; bool count=false; }; struct QueryError { std::string message; }; bool matches(const Value& obj, const Value& where); /* throws QueryError */ json::Value find(const std::vector<const Value*>& objects, const FindOptions&); void applyUpdate(Value& obj, const Value& body); }`.

- [ ] **Step 1: Failing unit tests**, porting the `server/test` cases of query semantics: every operator listed in `query.ts`, array field equality = contains, Date and Pointer normalisation, `$or`/`$and`, `order=-Score,createdAt`, default limit 100, `skip`, `keys` keeps `objectId/createdAt/updatedAt`, `count`, unknown operator → `QueryError`, `$regex` with `$options:"i"` (use `std::regex` ECMAScript, `icase`), update ops `Increment` (missing field = 0), `Delete`, `Add`, `AddUnique`, `Remove`, keys starting with `_` and `objectId/createdAt/updatedAt` ignored; `json::write` round-trips the JSON test document and writes integers without `.0`.
- [ ] **Step 2:** Fail. **Step 3:** Implement as a line-by-line port. **Step 4:** Pass. **Step 5:** Commit `Mod: Parse query engine for the offline server`.

### Task 6: Offline server

**Files:** Create `src/parse_store.h/.cpp`; modify `src/relay.cpp`, `test/unit.cpp`, `test/harness.cpp`, workflow (offline run).

**Interfaces:** Consumes Task 5. Produces `namespace mod::parse { struct HttpRequest { std::string method, path, query, body, sessionToken; }; struct HttpResponse { unsigned status; std::string body; std::string contentType = "application/json; charset=utf-8"; }; class Store { public: explicit Store(std::string dir /* UTF-8, trailing slash */, std::string baseUrl); HttpResponse handle(const HttpRequest&, int64_t nowMs); }; }` (portable: `std::fstream`, ids from a seeded `std::mt19937`, password hash injected as `std::function<std::string(const std::string&)>`; Windows passes BCrypt SHA-256 with a random salt).

- [ ] **Step 1: Failing unit tests** (temporary dir): create/get/put/delete a `Score`; `POST` with `_method:"GET"`; `/batch` mixing success and a 404 entry; signup + duplicate (202) + login (wrong password 101) + `/users/me` with and without token (209); `Configuration` → `TrackConversionCost` 0; `News` text ASCII only; files upload then `/files/data/<name>` returns bytes and the URL starts with `baseUrl`; a new `Store` on the same dir sees the data; invalid `Score.json` → class empty and `Score.json.bad` exists; `PlaysDaily` reset when the UTC day changes (port of `counters.ts`, last reset kept in `_meta.json`).
- [ ] **Step 2:** Fail. **Step 3:** Implement (atomic write: `<file>.tmp` then rename/replace; on Windows `MoveFileExW(MOVEFILE_REPLACE_EXISTING)` through a small injected function). **Step 4:** Pass.
- [ ] **Step 5:** Relay routes to `Store` when `chooseServer` gives -1. Harness offline run (`offline_only=1`): Version answered, a Track created then found by `where={"Artist":...}`, a ghost file uploaded and fetched. Workflow: fourth harness run `--offline`.
- [ ] **Step 6:** Commit `Mod: offline server when no server answers`.

### Task 7: Race scrobbling

**Files:** Create `src/race.h/.cpp`, `src/scrobble.cpp`; modify `src/relay.cpp`, `src/common.*` (`[lastfm] api_key, api_secret, session_key, enabled`; `[listenbrainz] token, enabled`), `src/web.cpp`, `src/web_page.cpp`, tests.

**Interfaces:** Produces `namespace mod::race { struct Song { std::string artist, title; double durationSec; }; class Tracker { public: void observe(const std::string& method, const std::string& path, const json::Value& requestBody, const json::Value& responseBody, int64_t nowSec); std::optional<Event> next(); }; struct Event { enum Kind { NowPlaying, Scrobble } kind; Song song; int64_t startedAt; }; std::string lastfmSignature(std::vector<std::pair<std::string,std::string>> params, const std::string& secret); /* sorted name+value pairs + secret, before MD5 */ std::string listenbrainzPayload(const Event&); }`. `Tracker` learns Track artist/title from any relayed Track object (`Artist`, `Title`; duration field if present) by objectId.

- [ ] **Step 1: Failing unit tests:** Track seen in a find answer, then `PUT /classes/Track/<id>` with `Plays: {__op:"Increment"}` → `NowPlaying`; then `POST /classes/Score` with `SongID` = that id → `Scrobble` with the start time; Score without a known track → no event; two Increments without Score → second `NowPlaying` replaces the first; signature string for `{method=auth.getSession, api_key=k, token=t}` + `s` = `api_keykmethodauth.getSessiontokents`; ListenBrainz payload `{"listen_type":"single","payload":[{"listened_at":<start>,"track_metadata":{"artist_name":...,"track_name":...}}]}`.
- [ ] **Step 2:** Fail. **Step 3:** Implement; `scrobble.cpp` sends on a worker thread (MD5 through BCrypt), one retry later in the session, Last.fm auth: page button → opens `https://www.last.fm/api/auth/?api_key=<k>&cb=http://127.0.0.1:<web port>/lastfm/callback` → callback calls `auth.getSession`, saves `session_key`.
- [ ] **Step 4:** Unit tests pass; harness: fake ListenBrainz endpoint in `fake-server.mts` (`[listenbrainz] url` key for tests only) receives one listen after the Track increment + Score sequence through the relay; secrets absent from the log (extend the existing grep).
- [ ] **Step 5:** Commit `Mod: scrobble races to Last.fm and ListenBrainz`. Ask the owner for the log of one real race to confirm the sequence.

### Task 8: Audio hash on tracks

**Files:** Modify `src/hooks.cpp` (record last audio file opened: `.mp3 .ogg .flac .wav`, real or `R:` cache path, with time), `src/relay.cpp`, `src/race.cpp` (portable rewrite helpers), tests.

**Interfaces:** Produces `void mod::hooks::lastAudioFile(std::wstring& path, int64_t& openedAtMs)`; portable `std::string race::addAudioHash(const std::string& createBody, const std::string& sha)` and `std::string race::lookupWithHash(const std::string& whereJson, const std::string& sha)` (adds `AudioSha256` only when `Artist` is missing or empty).

- [ ] **Step 1: Failing tests:** unit for both helpers (empty artist → where gains `AudioSha256`; tagged → unchanged; create body gains the field, existing field kept); harness: open a local test file, then `POST /classes/Track` through the relay → fake server receives `AudioSha256` equal to `sha256sum` of the file.
- [ ] **Step 2:** Fail. **Step 3:** Implement (hash computed in the background after open, cached by path + size + write time; reuse `sha256File` from `youtube_tools.cpp`, moved to `common.cpp`; nothing added if the file was opened more than 10 minutes before). **Step 4:** Pass. **Step 5:** Commit `Mod: tracks carry the SHA-256 of their audio file`.

### Task 9: 44.1 kHz resampling

**Files:** Create `src/audio_info.h/.cpp`; modify `src/hooks.cpp`, `src/youtube_tools.*` (install ffmpeg alone), `src/common.*` (`[audio] resample=0|1`), `src/jellyfin.cpp` (`MaxAudioSampleRate=44100` on transcoded downloads), page, tests.

**Interfaces:** Produces `unsigned mod::audio::sampleRate(const std::string& firstBytes)` (FLAC STREAMINFO after an optional ID3v2 tag, WAV `fmt ` chunk; 0 when unknown); `std::optional<std::wstring> mod::audio::resampled(const std::wstring& path)` (Windows: cached 44.1 kHz FLAC in `riffracer-reborn-cache\resampled\`, made with `ffmpeg -i <in> -ar 44100 <out>`).

- [ ] **Step 1: Failing tests:** unit — 96 kHz FLAC header → 96000, with a 1 KB ID3 tag in front → 96000, 44.1 kHz WAV → 44100, MP3 → 0, truncated → 0. Harness — `[audio] resample=1`, fake ffmpeg (extend `fake-ytdlp.cpp` to copy input to output and log args) → opening a 96 kHz test FLAC returns the cached copy and ffmpeg got `-ar 44100`; with `resample=0` the original is opened.
- [ ] **Step 2:** Fail. **Step 3:** Implement (the hook reads 64 KB under `ReentryGuard`; conversion blocks the open, like downloads; failure → original file and a log line). **Step 4:** Pass. **Step 5:** Commit `Mod: high sample rate songs resampled to 44.1 kHz`. Ask the owner to confirm the game's bug with a 96 kHz FLAC before release.

### Task 10: Documentation, site, credits

**Files:** Modify `mods/music/README.md`, `mods/README.md`, `docs/architecture.md`, `riffracer-reborn.ini.example`, `server/src/web/public/connect.html`, `mods.html`, `i18n.js` (EN/FR), site footer, root `README.md`.

- [ ] **Step 1:** Write: relay, server list, offline mode and where its data lives, ReRiff coexistence, scrobbling setup (own Last.fm key), resampling consent; `/connect`: "with the mod, no patch needed"; credits. Keep `server/test` green (`npm test` in `server/`), since pages are tested there.
- [ ] **Step 2:** Run `npm test` (server) and the unit build. **Step 3:** Commit `Docs: several servers, offline play and credits`.
- [ ] **Step 4:** Open the PR (base: the PR #1 branch while it is open, else `main`).

# YouTube Music Source Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add an opt-in YouTube source to the music mod: search and playlists browsed from the game's file browser, songs fetched by yt-dlp + ffmpeg on the player's PC and kept forever in `riffracer-reborn-youtube\`.

**Architecture:** Pure, portable logic (yt-dlp JSON parsing, names, sizes, stored files, command lines, checksums) in `youtube_data.cpp`, unit-tested natively. Windows plumbing in three files: hidden processes (`process.cpp`), tool installation (`youtube_tools.cpp`) and the source itself (`youtube_source.cpp`), plugged into the existing `Source` interface and virtual drive. Two small additions to `Source` let a source keep its files outside the trimmed cache and opt out of listing caching. The settings window gets a YouTube section; a new search window is opened from `R:\YouTube\Search\New search`.

**Tech Stack:** C++17, MinGW-w64 i686, Win32 (CreateProcessW, BCrypt for SHA-256, WinHTTP through `http.cpp`), CMake; tests: native unit test binary (`test/unit.cpp`) and the Windows end-to-end harness (`test/harness.cpp` + `test/fake-server.mts`) run by `.github/workflows/mod-music.yml`.

**Spec:** `docs/superpowers/specs/2026-12-12-youtube-source-design.md`

## Global Constraints

- YouTube is **off by default** (`[youtube] enabled=0`); the drive shows `R:\YouTube\` only when enabled.
- Windows first: tools run on Windows 10+; under Proton the YouTube folder may fail but must not break the other sources (errors logged, listing fails like an unreachable source).
- Layout: `R:\YouTube\Search\New search\`, `R:\YouTube\Search\<query>\`, `R:\YouTube\Playlists\<playlist title>\`, `R:\YouTube\Downloaded\`. File names: `<Channel> - <Title>.mp3`; in playlists `NN - <Channel> - <Title>.mp3` (2 digits, 3 above 99), through `names::sanitize` / `makeUnique`.
- 20 results per search (`ytsearch20:`); live streams and entries without a duration are dropped. Results and playlists are refreshed when older than 24 hours and served from disk otherwise (and when offline).
- Fetched songs: `riffracer-reborn-youtube\<videoId>.mp3`, listed in `riffracer-reborn-youtube\index.tsv`; never trimmed by `[cache] max_size_mb`, never fetched twice.
- Tools: `riffracer-reborn-tools\yt-dlp.exe` and `ffmpeg.exe`, downloaded from GitHub releases and checked against the release's SHA-256 file; yt-dlp updated (`-U`) at most once a day; ffmpeg extracted with Windows' `%SystemRoot%\System32\tar.exe`.
- Every process runs with `CREATE_NO_WINDOW`; nothing YouTube-related (URLs aside) goes to the log that the existing rules forbid (no secrets exist for this source).
- Size shown before download: `duration × 24,000` bytes (192 kbit/s MP3).
- UI texts in English and French, like the existing settings window.

## Review Focus

1. Search queries and titles with quotes, backslashes, `&`, non-ASCII characters (accents, Korean, emoji): the command line reaches yt-dlp intact (`quoteArg`) and output is decoded as UTF-8 (`--encoding utf-8`, `PYTHONUTF8=1`).
2. Video ids starting with `-` (valid on YouTube): always passed as `https://www.youtube.com/watch?v=<id>`, never as a bare argument.
3. Network or YouTube down when a saved search is opened: stored results are listed; a search never stored lists as an error, the rest of the drive keeps working.
4. The game listing `New search` several times in a row (it does so for every folder): the search window opens once; later listings within 5 s return the last results.
5. A failed or interrupted fetch (yt-dlp error, timeout, game closed): no partial `<id>.mp3` and no index line is left; the next opening tries again.

---

## File Structure

| File | Responsibility |
|---|---|
| `src/youtube_data.h/.cpp` (create) | Portable: parse yt-dlp JSON, display names, size estimate, `index.tsv` and stored results (de)serialisation, SHA-256 list parsing, Windows argument quoting |
| `src/process.h/.cpp` (create) | Run a hidden process, capture stdout, timeout |
| `src/youtube_tools.h/.cpp` (create) | Tool paths, install (download + verify + extract), daily update, version |
| `src/youtube_source.cpp` (create), `src/sources.h` (modify) | The YouTube `Source`; `Source::permanentFile`, `Source::cacheable` |
| `src/search_dialog.h/.cpp` (create) | "New search" window |
| `src/vfs.cpp` (modify) | `YouTube` root folder, permanent files, uncached listings |
| `src/common.h/.cpp` (modify), `riffracer-reborn.ini.example` | `[youtube]` settings |
| `src/settings_dialog.h/.cpp` (modify) | YouTube section |
| `test/unit.cpp`, `test/harness.cpp`, `test/fake-server.mts`, `test/fake-ytdlp.cpp` (create), `.github/workflows/mod-music.yml`, `CMakeLists.txt` | Tests and build |
| `mods/music/README.md`, `docs/architecture.md`, `docs/IN-GAME.md`, `README.md` | Documentation |

---

### Task 1: Portable YouTube data

**Files:**
- Create: `src/youtube_data.h`, `src/youtube_data.cpp` (only `json.h`, `names.h` and the standard library: it builds natively)
- Test: `test/unit.cpp` (append), CI unit-test compile line adds `src/youtube_data.cpp`

**Interfaces:**
- Produces (namespace `mod::youtube`):

```cpp
struct Video { std::string id; std::string title; std::string channel; double duration = 0; };
struct Listing { std::string title; std::vector<Video> videos; };   // title: playlist title, empty for a search
bool parseListing(const std::string& ytdlpJson, Listing& out, std::string& error);  // drops live (is_live true or live_status "is_live"/"is_upcoming") and duration <= 0
std::wstring fileName(const Video& v);                    // "<Channel> - <Title>.mp3", channel falls back to "uploader", then omitted
std::wstring playlistFileName(const Video& v, size_t position, size_t count);  // "NN - <Channel> - <Title>.mp3"
uint64_t estimatedSize(const Video& v);                   // duration * 24000
std::string serializeVideos(int64_t storedAtUnix, const std::string& title, const std::vector<Video>& v);  // stored results file
bool parseStoredVideos(const std::string& text, int64_t& storedAtUnix, std::string& title, std::vector<Video>& v);
std::string indexLine(const Video& v);                    // "id\tchannel\ttitle\tduration\n", tabs/newlines in fields replaced by spaces
std::vector<Video> parseIndex(const std::string& text);   // skips malformed lines, last line wins per id
std::string sha256For(const std::string& sumsFile, const std::string& fileName);  // lowercase hex, "" if absent; accepts "<hash>  <name>" and "<hash> *<name>"
std::wstring quoteArg(const std::wstring& arg);           // CommandLineToArgvW-compatible quoting
std::string watchUrl(const std::string& id);              // "https://www.youtube.com/watch?v=" + id
```

- [ ] **Step 1: Write the failing tests** in `test/unit.cpp` (same `CHECK` macro):
  - `parseListing` on a search JSON with 4 entries: normal (`id "abc"`, `title "Canalla"`, `channel "Romeo Santos"`, `duration 224.0`), one `"live_status":"is_live"`, one with `"duration":null`, one with only `"uploader":"Mokotz"` → 2 videos, second has channel "Mokotz"; a playlist JSON `{"title":"Road trip","entries":[...]}` → `title == "Road trip"`; invalid JSON → false with error.
  - `fileName({"x","Canalla","Romeo Santos",224}) == L"Romeo Santos - Canalla.mp3"`; title `AC/DC: "Live"?` is sanitised like Jellyfin names; `playlistFileName(v, 0, 12) == L"01 - Romeo Santos - Canalla.mp3"`, `playlistFileName(v, 99, 120)` starts with `L"100 - "`, `playlistFileName(v, 4, 120)` starts with `L"005 - "`.
  - `estimatedSize` of 224 s == 5'376'000.
  - Round trip `serializeVideos` → `parseStoredVideos` keeps time, title (with tab inside → space) and videos; `parseIndex(indexLine(a) + "garbage\n" + indexLine(a2))` with same id → one video, the last.
  - `sha256For("AB12  yt-dlp.exe\ncd34 *ffmpeg.zip\n", "ffmpeg.zip") == "cd34"`, absent → `""`.
  - `quoteArg(L"ytsearch20:say \"hi\" \\") == L"\"ytsearch20:say \\\"hi\\\" \\\\\""`, `quoteArg(L"plain") == L"plain"`, `quoteArg(L"") == L"\"\""`.
  - `watchUrl("-abc") == "https://www.youtube.com/watch?v=-abc"`.

- [ ] **Step 2: Run** `g++ -std=c++17 -Wall -Wextra -Werror -Imods/music/src -o unit mods/music/test/unit.cpp mods/music/src/json.cpp mods/music/src/names.cpp mods/music/src/youtube_data.cpp && ./unit` — Expected: compile error (header missing).

- [ ] **Step 3: Implement** `youtube_data.cpp`. Stored results format: first line `#<storedAtUnix>\t<title>`, then one `indexLine` per video. `names.cpp` must stay portable (it already is: check it builds natively with the new file).

- [ ] **Step 4: Run** the command of Step 2 — Expected: `0 failure(s)`.

- [ ] **Step 5: Commit** — CI unit-test step updated in `.github/workflows/mod-music.yml` to compile `youtube_data.cpp`; `git commit -m "Music mod: YouTube data helpers"`

---

### Task 2: `[youtube]` settings

**Files:**
- Modify: `src/common.h`, `src/common.cpp`, `riffracer-reborn.ini.example`

**Interfaces:**
- Produces, in `SourceSettings`:

```cpp
bool youtubeEnabled = false;
std::vector<std::wstring> youtubeSearches;   // saved queries, in order
std::vector<std::wstring> youtubePlaylists;  // playlist URLs, in order
```
  and in `Config`: `std::wstring youtubeDir` (`<modDir>riffracer-reborn-youtube\`), `std::wstring toolsDir` (`<modDir>riffracer-reborn-tools\`), `std::wstring toolsUrl` (`[youtube] tools_url`, empty by default = GitHub; set by the tests).
- Ini format: `[youtube]` `enabled=0|1`, `search1=…`, `search2=…`, `playlist1=…` (numbered from 1, read until the first missing number). `saveSourceSettings` deletes the old numbered keys, writes the new ones, keeps `tools_url`.

No behaviour is visible yet: the checks that read these settings are in Tasks 3 and 5.

- [ ] **Step 1: Implement** loading and saving in `common.cpp`; document the section (commented, `enabled=0`) in `riffracer-reborn.ini.example`.
- [ ] **Step 2: Build** `cmake --build mods/music/build` (MinGW, `-Wall -Wextra`) — Expected: no warning.
- [ ] **Step 3: Run** the workflow on the branch — Expected: existing end-to-end test still green (the settings window still writes the Jellyfin values).
- [ ] **Step 4: Commit** — `git commit -am "Music mod: [youtube] settings"`

---

### Task 3: YouTube source on the drive

**Files:**
- Create: `src/process.h/.cpp`, `src/youtube_tools.h/.cpp` (paths and daily update only here; installation is Task 4), `src/youtube_source.cpp`, `src/search_dialog.h/.cpp`, `test/fake-ytdlp.cpp`
- Modify: `src/sources.h`, `src/vfs.cpp`, `CMakeLists.txt`, `test/harness.cpp`, workflow (build `fake-ytdlp.cpp` with MinGW, copy it as `yt-dlp.exe` and `ffmpeg.exe` into `work/riffracer-reborn-tools/`)

**Interfaces:**
- Consumes: Task 1 (`parseListing`, names, stored formats, `quoteArg`, `watchUrl`), Task 2 settings.
- Produces:

```cpp
namespace mod::process {
struct Result { bool started = false; bool timedOut = false; DWORD exitCode = 0; std::string out; };
// Runs `commandLine` (already quoted) hidden (CREATE_NO_WINDOW), environment + PYTHONUTF8=1, stdout captured, stderr discarded.
Result run(const std::wstring& commandLine, DWORD timeoutMs);
}
namespace mod::youtube::tools {
std::wstring ytdlp();   // config().toolsDir + L"yt-dlp.exe"
std::wstring ffmpeg();  // config().toolsDir + L"ffmpeg.exe"
bool installed();       // both files exist
void updateIfDue();     // "yt-dlp -U" if toolsDir\last-update.txt (YYYY-MM-DD) is not today; writes today's date
std::wstring version(); // "yt-dlp --version" trimmed, empty if missing
}
// sources.h, class Source:
// A file kept outside the trimmed cache (never removed), or nullopt to use the cache.
virtual std::optional<std::wstring> permanentFile(const std::string& key) { return std::nullopt; }
// False for folders whose listing must not be cached by the drive (a folder that opens a window).
virtual bool cacheable(const std::string& key) { return true; }
std::shared_ptr<Source> createYoutube(const SourceSettings& settings);  // null unless youtubeEnabled

namespace mod::search {
constexpr const wchar_t* kWindowTitle = L"Riff Racer Reborn - YouTube search";
enum ControlId : int { kQuery = 201, kStatus = 202, kSearch = 203, kCancel = 204 };
// Modal like the settings window. `run` performs the search on a worker thread while "Searching..." is shown;
// returns the query once `run` succeeded, nullopt if cancelled. An error from `run` is shown and the window stays open.
std::optional<std::wstring> show(const std::function<bool(const std::wstring& query, std::wstring& error)>& run);
}
```

- Keys (opaque to the drive): `""` → `Search`, `Playlists`, `Downloaded`; `"s"` → `New search` (`"s/new"`) + one folder per saved query (`"s/q/<utf8 query>"`); `"p"` → one folder per playlist (`"p/<utf8 url>"`, named by the stored playlist title, URL as fallback before the first listing); `"d"` → stored songs (from `index.tsv`); files `"v/<id>"`.
- Listing a search: `yt-dlp --encoding utf-8 --no-warnings --flat-playlist -J <quoteArg("ytsearch20:" + query)>`, timeout 60 s; a playlist: same with the URL. Stored in `riffracer-reborn-youtube\results\<16-hex fnv1a of key>.txt` (Task 1 format); refresh rule in Global Constraints; on failure with stored results → stored results, logged.
- `s/new`: if the search window closed less than 5 s ago, return the last results; otherwise `search::show`; on success, append the query to the settings (`saveSourceSettings`; the drive picks it up through `vfs::reload()` after the listing returns) and return its results. `cacheable("s/new") == false`.
- Fetch: if `<youtubeDir>\<id>.mp3` exists, nothing to do. Else `yt-dlp --encoding utf-8 --no-warnings --no-playlist -f bestaudio -x --audio-format mp3 --audio-quality 192K --ffmpeg-location <toolsDir> -o <youtubeDir>\tmp\%(id)s.%(ext)s <watchUrl(id)>`, timeout 10 minutes; on success move `tmp\<id>.mp3` to `<youtubeDir>\<id>.mp3`, then append `indexLine`; always delete `tmp\<id>.*`. `permanentFile("v/<id>")` = `<youtubeDir>\<id>.mp3`.
- `vfs.cpp`: root lists `YouTube` after `Jellyfin` when the source exists (same name-collision rule as server folders); `localCopy` uses `permanentFile` when set (no hash name, no `trimCache`); `children` does not store listings whose `cacheable` is false; `tools::updateIfDue()` on a background thread at the first YouTube listing of the session. When tools are missing, listings of `R:\YouTube\…` fail with a logged error (installation comes in Task 4).

- [ ] **Step 1: Write `test/fake-ytdlp.cpp`**: `--version` → `2026.12.01`; `-U` → exit 0; `--flat-playlist -J … ytsearch20:<q>` → search JSON, first entry titled `<q>`, plus one live entry; an URL containing `list=` → playlist `Road trip` with 3 entries; a `watch?v=<id>` URL with `-o` → writes `<dir>\<id>.mp3` = `ID3fake-<id>`, except id `fail` → writes `<dir>\fail.webm` then exits 1. Each call appends its arguments to `fake-ytdlp.log` next to the exe.

- [ ] **Step 2: Failing harness tests** (`youtubeDrive()`; the ini gains `[youtube] enabled=1`, `search1=Canalla`, `playlist1=https://www.youtube.com/playlist?list=PLtest`):
  - `R:\` contains `YouTube`; `R:\YouTube` contains `Search`, `Playlists`, `Downloaded`.
  - `R:\YouTube\Search\Canalla\*`: 1 file (live entry dropped), size = duration × 24000.
  - `R:\YouTube\Playlists\Road trip\*`: `01 - …`, `02 - …`, `03 - …`.
  - New search: a thread fills `kQuery` with `say "hi" & bye` and clicks `kSearch`; `R:\YouTube\Search\New search\*` returns a file whose name contains `say _hi_ & bye`; the ini has `search2=say "hi" & bye`; an immediate second listing does not reopen the window.
  - `CreateFileW` on a result: `riffracer-reborn-youtube\<id>.mp3` starts with `ID3fake-`, `index.tsv` has its line, `R:\YouTube\Downloaded\*` lists it; opening it again adds no fetch line to `fake-ytdlp.log`.
  - With `[cache] max_size_mb=1` (set in this run's ini) and a Jellyfin song opened afterwards, the YouTube file is still there.
  - Id `fail`: `CreateFileW` returns `INVALID_HANDLE_VALUE`; no `fail.mp3`, no `tmp\fail.*`, no index line.
  - `yt-dlp.exe` renamed: `Search\Canalla` still lists the stored results (refresh forced by setting the stored time to 0 first); `Jellyfin` still lists.
  - A second ini run with `enabled=0`: `R:\` has no `YouTube`.

- [ ] **Step 3: Run** the workflow — Expected: the new checks FAIL.

- [ ] **Step 4: Implement** `process.cpp`, the `youtube_tools.cpp` part above, `sources.h` additions, `youtube_source.cpp`, `search_dialog.cpp` (texts: "Search YouTube" / "Rechercher sur YouTube", "Searching..." / "Recherche en cours...", "Search" / "Rechercher", "Cancel" / "Annuler"; layout and fonts like `settings_dialog.cpp`), `vfs.cpp` changes.

- [ ] **Step 5: Run** the workflow — Expected: all checks PASS; unit tests still PASS.

- [ ] **Step 6: Commit** — `git commit -am "Music mod: YouTube folders, search window and fetching"`

---

### Task 4: Tool installation

**Files:**
- Modify: `src/youtube_tools.h/.cpp`, `src/youtube_source.cpp`, `CMakeLists.txt` (link `bcrypt`), `test/harness.cpp`, `test/fake-server.mts`, workflow

**Interfaces:**
- Consumes: Task 1 `sha256For`; `http::download`.
- Produces:

```cpp
namespace mod::youtube::tools {
// Downloads, verifies and extracts the missing tools. `progress` receives short status lines.
bool install(const std::function<void(const std::wstring&)>& progress, std::string& error);
}
```

- Sources (base = `config().toolsUrl` when set, else GitHub):
  - `https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe`, checksums `…/latest/download/SHA2-256SUMS` (entry `yt-dlp.exe`);
  - `https://github.com/yt-dlp/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-gpl.zip`, checksums `…/download/latest/checksums.sha256`. Check both checksum file names on the release pages before coding; use the published names if they differ.
  - With `tools_url`: `<tools_url>/yt-dlp.exe`, `<tools_url>/SHA2-256SUMS`, `<tools_url>/ffmpeg.zip`, `<tools_url>/checksums.sha256` (entry `ffmpeg.zip`).
- Steps: download to `*.part`; SHA-256 via BCrypt must equal `sha256For` (case-insensitive), else delete and fail; `%SystemRoot%\System32\tar.exe -xf <zip> -C <toolsDir>\tmp` (through `process::run`), move the first `bin\ffmpeg.exe` found to `ffmpeg.exe`; delete zip and temp folder. A missing `tar.exe` fails with "tar.exe not found (Windows 10 or later required)".
- `youtube_source.cpp`: a YouTube listing with tools missing calls `install` once per session (errors logged, listing fails).

- [ ] **Step 1: Failing harness tests** (`youtubeTools()`, run before `youtubeDrive()` with no tools folder): the workflow prepares `fake-tools/` (`yt-dlp.exe` from `fake-ytdlp.cpp`, `ffmpeg.zip` holding `ffmpeg-test/bin/ffmpeg.exe` made with `$SYSTEMROOT/System32/tar.exe -a -cf`, `SHA2-256SUMS` and `checksums.sha256` written with `sha256sum`) and `fake-tools-bad/` (same files, wrong `yt-dlp.exe` hash); `fake-server.mts` serves both folders from `FAKE_TOOLS_DIR`. With `tools_url=…/fake-tools-bad`: listing `R:\YouTube\Search\*` fails and no `yt-dlp.exe` is left. With `tools_url=…/fake-tools`: listing works and both tools exist, no `tmp` folder left.

- [ ] **Step 2: Run** the workflow — Expected: FAIL.

- [ ] **Step 3: Implement** `install` and the call from the source.

- [ ] **Step 4: Run** the workflow — Expected: PASS. (`test/run-wine-test.sh` skips the YouTube checks when `tar.exe` is missing under Wine, with a printed notice.)

- [ ] **Step 5: Commit** — `git commit -am "Music mod: YouTube tools installation"`

---

### Task 5: YouTube section of the settings window

**Files:**
- Modify: `src/settings_dialog.h/.cpp`
- Test: `test/harness.cpp`

**Interfaces:**
- Consumes: Task 2 settings, Task 4 `tools::install`, Task 3 `tools::version`.
- Produces control ids: `kYoutubeEnabled = 130` (checkbox), `kYoutubeTools = 131` (static: version or "not installed"), `kYoutubeUpdate = 132` (button), `kYoutubeList = 133` (listbox: `Search: <query>` / `Playlist: <url>`), `kYoutubeRemove = 134`, `kYoutubePlaylistUrl = 135`, `kYoutubeAddPlaylist = 136`.

- Behaviour: one line under the checkbox: "Downloads from YouTube with yt-dlp, against YouTube's terms of service. Your choice." / French equivalent. Save with the box checked and tools missing → install on a worker thread, progress in `kStatus`, controls disabled; the window closes when done, stays open with the error otherwise. "Update tools" runs `yt-dlp -U` on a worker thread and refreshes `kYoutubeTools`. Add accepts URLs containing `list=` only.

- [ ] **Step 1: Failing harness test**: the settings run (existing `fillSettings`) also checks `kYoutubeEnabled`, adds a playlist URL and removes the saved search `Canalla`; after Save, the ini has `enabled=1`, `playlist2=…`, no `search` key with `Canalla`, and the tools exist (served by the fake tools URL).

- [ ] **Step 2: Run** the workflow — Expected: FAIL.

- [ ] **Step 3: Implement** the section (window height grows; keep the existing controls' ids and order).

- [ ] **Step 4: Run** the workflow — Expected: PASS.

- [ ] **Step 5: Commit** — `git commit -am "Music mod: YouTube settings"`

---

### Task 6: Documentation and packaging

**Files:**
- Modify: `mods/music/README.md` (YouTube section: what it does, the terms-of-service warning, disk use ≈ 100 MB of tools + songs, Windows only for now; drive layout; configuration table; uninstall: delete `riffracer-reborn-tools\` and `riffracer-reborn-youtube\`; troubleshooting lines for tools and fetch errors), `docs/architecture.md` (terms-of-service constraint: YouTube source opt-in, off by default, player's choice), `docs/IN-GAME.md` (YouTube tree: `New search` and `Downloaded`), `README.md` (features table: YouTube in game → Experimental; repository layout line for `mods/`), `server/src/web/public/mods.html` (mod description mentions YouTube, EN and FR strings).

- [ ] **Step 1: Write the docs** listed above.
- [ ] **Step 2: Run** `npm test` (root) — Expected: PASS (mods page unchanged in behaviour).
- [ ] **Step 3: Commit** — `git commit -am "Docs: YouTube music source"`

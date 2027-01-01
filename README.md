<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: light)" srcset="./brand/riff-racer-reborn-logo-light.svg">
    <img src="./brand/riff-racer-reborn-logo-dark.svg" alt="Riff Racer Reborn" width="420">
  </picture>
</h1>

Community server and mods for [Riff Racer](https://store.steampowered.com/app/351990).

Riff Racer is a racing game released on PC in 2015 that generates tracks from the player's music. Its official servers have been shut down, and the game refuses to convert new songs into tracks without a server. This project provides a replacement server, distributed as a Docker image, and the tools required to connect the game to it.

The server started from [riffapi-local](https://github.com/rebane2001/riffapi-local) by rebane2001 and implements the Parse API used by the game: objects sent by the game (scores, profiles, play counters, ghosts) are stored in SQLite and returned by its queries, so the in-game leaderboards work again.

Song analysis and track generation run inside the game. No audio file is sent to the server.

When the official servers shut down, every score, track and ghost was lost with them. This time the data belongs to the community: the server publishes a [weekly public backup](#public-backups-internet-archive) of its tracks, scores, player profiles and ghosts on the Internet Archive, open to everyone and free to reuse (CC0), with no account, password or Steam id in it.

Unofficial community project, not affiliated with the publisher of Riff Racer.

## Repository layout

| Directory | Content |
|---|---|
| [`server/`](server) | Server (TypeScript): game API and website, split into modules |
| [`mods/`](mods) | Mods running inside the game: [music mod](mods/music) (each player's own Jellyfin; YouTube, opt-in) |
| [`brand/`](brand) | Official logo files and their [usage rules](brand/README.md) |
| [`docs/`](docs) | [Architecture](docs/architecture.md), [design system](docs/DESIGN.md), [in-game texts and mod naming](docs/IN-GAME.md), design brief |

## Features

| Feature | Status |
|---|---|
| Game server: track conversion enabled | Available |
| Website: project page and `ParseOctane.dll` patcher | Available |
| Docker image (amd64, arm64) | Available |
| Jellyfin library in game, configured by each player ([music mod](mods/music)) | Available |
| YouTube in game | Available (opt-in, Windows) |
| Leaderboards (stored scores, daily and weekly charts, `/leaderboards` page) | Available |
| Shared tracks (reused by every player, `/tracks` page) | Available |
| Player profiles (`/players/<id>` page: level, car, records, created tracks) | Available |
| Several game servers without patching, and offline play when none answers ([music mod](mods/music#game-servers-and-offline-play)) | Available |
| Weekly public backups on the Internet Archive (open data, CC0) | Opt-in ([Backups](#public-backups-internet-archive)) |

## Mods without this server

The [music mod](mods/music) does not need a Riff Racer Reborn server: the player's Jellyfin library and YouTube are reached from the player's computer. The game itself needs a server, or a replacement for it, to convert a new song into a track. The mod chooses one at launch from its list (Riff Racer Reborn by default, editable on its settings page), without patching `ParseOctane.dll`, and plays offline on the player's PC when none answers ([details](mods/music#game-servers-and-offline-play)). Any of these can go in the list, or replace it:

| Option | What you get |
|---|---|
| A Riff Racer Reborn server | Shared tracks, leaderboards, ghosts, player profiles, and the library shared by the host |
| [riffapi.hobune.stream](https://riffapi.hobune.stream/) by rebane2001 | Tracks are converted; no new score is saved (read-only archive of the official scores) |
| A server run at home: [riffapi-local](https://github.com/rebane2001/riffapi-local), [ReRiff](https://github.com/Aftonstjarna/ReRiff) | Local tracks and scores |
| The offline server of the music mod | No server at all: tracks, scores and ghosts stay on the player's PC |
| [RiffRacer-Offline](https://github.com/moylien/RiffRacer-Offline) by moylien | No server at all: replaces the three Parse DLLs of the game. It does not touch `xinput1_3.dll`, so both can be installed together |

The mod has been tested with Riff Racer Reborn; the other combinations are not tested yet.

## Hosting

The image is published on GitHub Container Registry for `amd64` and `arm64`:

```
ghcr.io/destroycom/riffracer-reborn:latest
```

With Docker Compose, using [`docker-compose.yml`](docker-compose.yml):

```bash
curl -O https://raw.githubusercontent.com/DestroyCom/riffracer-reborn/main/docker-compose.yml
docker compose up -d
```

Without Compose:

```bash
docker run -d --name riffracer-reborn --restart unless-stopped -p 5144:5144 ghcr.io/destroycom/riffracer-reborn:latest
```

Update: `docker compose pull && docker compose up -d`. Scores and ghosts are kept in the `riffracer-data` volume.

Check:

```bash
curl http://localhost:5144/classes/Configuration
```

### Image tags

| Tag | Content |
|---|---|
| `latest` | Latest build of the `main` branch |
| `1.2.3`, `1.2`, `1` | Releases (git tags `v1.2.3`) |
| `sha-xxxxxxx` | A specific commit |

### Building from source

```bash
git clone https://github.com/DestroyCom/riffracer-reborn
cd riffracer-reborn
docker compose -f docker-compose.yml -f docker-compose.build.yml up -d --build
```

### Environment variables

| Variable | Default | Description |
|---|---|---|
| `PORT` | `5144` | Listening port |
| `NEWS_TITLE` | *(built-in)* | Title of the in-game news panel, for every language. Built-in: English and French texts of [IN-GAME.md](docs/IN-GAME.md#default-message), English for the other languages |
| `NEWS_MESSAGE` | *(built-in)* | Text of the in-game news panel, for every language. ASCII only, `\n` between lines, 3 lines of 40 characters at most |
| `NEWS_TITLE_<LANG>`, `NEWS_MESSAGE_<LANG>` | *(unset)* | Per-language overrides, `<LANG>` among `EN`, `FR`, `DE`, `ES`, `IT`, `RU` |
| `TRACK_CONVERSION_COST` | `300` | Coin cost of a track conversion |
| `DATA_DIR` | `/app/server/data` in the image, `data` otherwise | Database (`parse.sqlite`), uploaded files (ghosts) and server identity (`server-id`). Mount a volume on it |
| `PUBLIC_URL` | *(empty)* | Address suggested by the `/connect` page, and base of the absolute URLs of link previews (`og:image`, `og:url`). When empty, derived from the address used to open the page (`X-Forwarded-Proto` / `X-Forwarded-Host` behind a reverse proxy) |
| `ARCHIVE_IMPORT` | `true` | Imports on demand, from the read-only archive of the original servers kept by rebane2001 ([riffapi.hobune.stream](https://riffapi.hobune.stream)), the tracks that players look for and that this server does not know yet, with the 20 best scores of each. `false` disables it. See [Archive import](#archive-import) |
| `ARCHIVE_URL` | `https://riffapi.hobune.stream` | Parse API of the archive |
| `ARCHIVE_TIMEOUT_MS` | `4000` | Time the game waits for the archive. A slower import ends in the background and serves the next query |
| `LOG_LEVEL` | `info` | `debug`, `info`, `warn`... |
| `LOG_BODIES` | `false` | `true` logs the body of game requests (binary uploads are logged as their size) |
| `MUSIC_TOKEN` | *(unset)* | Secret required to use the music shared by the server. Required when a music source is configured |
| `JELLYFIN_URL`, `JELLYFIN_API_KEY`, `JELLYFIN_USER` | *(unset)* | Optional: Jellyfin library shared with the players, see [mods/music](mods/music#shared-music-server-hosts). Players connect their own Jellyfin in the mod configuration, without the server |

| `IA_ACCESS_KEY`, `IA_SECRET_KEY` | *(unset)* | Enables the [public backups](#public-backups-internet-archive): Internet Archive S3 keys, from <https://archive.org/account/s3.php> |
| `IA_ITEM` | `riffracer-reborn-database` | Internet Archive item receiving the backups (identifiers are unique on archive.org: self-hosted servers choose their own) |
| `IA_COLLECTION` | *(unset)* | Collection of the item. Unset: chosen by archive.org |
| `BACKUP_INTERVAL_DAYS` | `7` | Days between two backups |
| `BACKUP_HOUR` | `4` | Hour of the day (server time, `TZ`) of the backups |

Requests that the server does not handle yet are logged as `unhandled route`. These logs document what the game expects.

### Archive import

The original servers closed, but rebane2001 keeps a read-only copy of their tracks and scores. This archive cannot list its content: it only answers exact queries. Unless `ARCHIVE_IMPORT=false`, when a player converts a song that the server does not know (same artist and title), or opens a track by its id, the server asks the archive first:

- the versions of the song that match the player's file are imported before the game gets its answer, so the player races on the old track and its leaderboard; the other versions follow in the background;
- each track keeps its archive id, so its scores stay attached to it, and a player who beats their old score replaces it, as on the original servers;
- the archive returns at most 20 results per query: only the 20 best scores of each track are imported. Ghosts are not in the archive;
- old daily and weekly play counters are reset; total plays and the original uploader are kept;
- the website marks imported data with an "Archive" tag: tracks, scores not updated since the import (a new race can update a score without beating it), and players who have never played on this server (`archived` in the JSON API);
- a song is asked once, found or not (the archive no longer changes). If the archive is unreachable, the game gets the local answer and the song is asked again next time.

The import is on by default, so that a new server starts with the tracks and leaderboards of the original game. A host who does not want the server to contact a third-party service sets `ARCHIVE_IMPORT=false`.

### Public backups (Internet Archive)

With `IA_ACCESS_KEY` and `IA_SECRET_KEY`, the server publishes a backup of its game data every week on the Internet Archive, so that the scores, tracks and ghosts of the community are never lost and anyone can reuse them (CC0). The `/leaderboards` page links to the item.

Each backup is a folder of the item, named after its UTC date and time (`2026-12-20_0400/`):

- `database.json.gz`: every track, score, player profile (`Profile_Steam`), ghost (`ghost_v18`) and uploaded file record (`FileData`);
- `files.tar.gz`: the ghost and track files uploaded by the game since the previous backup. Each `FileData` names the archive holding its file (`data.archive`).

Never published: accounts (`_User`: login names, password hashes, sessions), server settings, the server's internal table (it holds the secret of the opaque player ids) and any other class. Online account ids (Steam ids) are replaced by the opaque player id of the website (`/players/<id>`), in fields, file names and inside ghost files. Player names (in-game aliases) are public and kept.

Check what would be published, without uploading anything, then publish a backup right away:

```sh
docker exec riffracer-reborn node dist/backup/cli.js --out /tmp/backup-preview
docker cp riffracer-reborn:/tmp/backup-preview ./backup-preview
docker exec riffracer-reborn node dist/backup/cli.js --upload
```

From a clone: `npm run backup -w server -- --out <dir>` (or `-- --upload`), with `DATA_DIR` pointing at the data.

### Reverse proxy: plain HTTP required

The network client of the game (.NET Framework 4.5) does not support modern TLS. The server must be reachable over plain HTTP, without automatic redirection to HTTPS:

- **Caddy**: `http://riff.example.com { reverse_proxy riffracer-reborn:5144 }` (the `http://` prefix disables automatic HTTPS)
- **Traefik**: a router on the `web` entrypoint (port 80), without a `redirectscheme` middleware
- **No reverse proxy**: `http://<ip>:5144`
- **Cloudflare proxy with port 80 closed on the origin**: Cloudflare forwards HTTP requests to port 80 (error 521). The [Cloudflare Worker](deploy/cloudflare-worker) in this repository forwards them over HTTPS instead.

## Connecting the game

The game reads the address of its server from `ParseOctane.dll`. With the [music mod](mods/music) installed, nothing to patch: the mod hands the game a copy that points to its relay. Without the mod, each player patches this file once.

### Website

| Page | Content |
|---|---|
| `/` | Project presentation |
| `/connect` | `ParseOctane.dll` patcher |
| `/mods` | Mods, installation, and download of the music mod built into the image |
| `/tracks` | Tracks converted by the players, searchable by song, artist and genre |
| `/leaderboards` | Best scores per track and player rankings (JSON API: `/api/leaderboards`) |
| `/players/<id>` | Player profile: driver level, most used car and paint, most played genre and song, key figures, records, best scores and created tracks (JSON API: `/api/players/<id>`) |

The `/connect` page patches the file **in the browser**: the file is never uploaded, and the site distributes no game file. All pages are available in English and French. The leaderboards and profiles show player names only: Steam account ids are replaced by opaque identifiers.

### Command line

```bash
npm install
npm run patch-dll -- "/path/to/Riff Racer/ParseOctane.dll" http://riff.example.com
```

### Address constraints

- **31 characters maximum**, `http://` included (size of the slot in the DLL);
- no path and no trailing `/`: `http://host` or `http://host:port`.

The original DLL, the hobune and riffapi-local versions, and already patched files are recognised. Steam file verification and game updates restore the original file; the procedure then has to be repeated.

### With ReRiff

[ReRiff](https://github.com/Aftonstjarna/ReRiff) players do not patch the DLL: they enter the server address as the primary server in the ReRiff settings, or in the `server.ini` file of the game folder (`[server]` section, `external_url = http://riff.example.com`). ReRiff probes `/classes/Version` and identifies each server by a fixed UUID: this server creates it once in `DATA_DIR/server-id` and sends it as `Version.ServerID` and in the `X-ReRiff-Server-ID` header. Keep this file in backups: a new identity makes ReRiff treat the server as a new one. Parse `include` is supported, as in riffapi-local-extended (ReRiff's server). ReRiff's online progression (`/reriff/progression`) and song catalog (`/reriff/songs/register`) are not implemented; ReRiff then keeps progression local.

## Development

```bash
npm install        # at the repository root: installs every workspace
npm run dev        # server with automatic reload
npm test           # tests (RIFF_DLL=/path/ParseOctane.dll also tests the real DLL)
npm run typecheck
```

On every push to `main`, GitHub Actions runs the tests and publishes the image ([`.github/workflows/docker.yml`](.github/workflows/docker.yml)), and builds and tests the music mod on Windows ([`.github/workflows/mod-music.yml`](.github/workflows/mod-music.yml)). Releases are published with `git tag v1.0.0 && git push origin v1.0.0`: the image is tagged `1.0.0`, and a GitHub release is created with the music mod archive and download links. Permanent link to the latest music mod: `https://github.com/DestroyCom/riffracer-reborn/releases/latest/download/riffracer-reborn-music-mod.zip`.

Adding a server feature or a game mod is described in [docs/architecture.md](docs/architecture.md).

Game files must never be committed (`*.dll` is listed in `.gitignore`).

## License

Code and documentation: [GPL-3.0](LICENSE).

The Riff Racer Reborn logo, monogram, app icon and link preview image (files in [`brand/`](brand) and their copies) are **not open source**: © StroyCo, all rights reserved. They are excluded from the GPL-3.0 license; see [brand/LICENSE.md](brand/LICENSE.md). Forks must use their own logo.

## Credits

- [rebane2001/riffapi-local](https://github.com/rebane2001/riffapi-local) (public domain): base responses of the protocol.
- [riffapi.hobune.stream](https://riffapi.hobune.stream/): community server that kept the game online.
- [ReRiff](https://github.com/Aftonstjarna/ReRiff) by Aftonstjarna (MIT): ideas of the music mod's server list with local fallback and hash identity of untagged songs (no code used).
- [RiffRacer-Offline](https://github.com/moylien/RiffRacer-Offline) by moylien: showed that offline track creation is possible (no code used).

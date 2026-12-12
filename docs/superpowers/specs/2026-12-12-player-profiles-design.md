# Player profiles: design

Status: approved in conversation, 2026-12-12. Visual design delegated to Claude Design (prompt below, section "Visual design").

## Intent

The README lists "Player profiles" as Planned. Players of a server (a group of friends) currently have only a basic view inside `/leaderboards#player/<id>`: three numbers and a list of scores. The goal is a real, final-quality profile page that shows everything the game tells the server about a player, so friends can compare their progress.

Later, players may sign in to customise their profile (Better Auth was mentioned, together with an admin page). That is out of scope here, but nothing in this design should prevent it: the profile is keyed by the same opaque id a future account would claim.

## Goals

- A dedicated page `/players/<id>`, linked from every player name on the site.
- Every piece of information listed in "Content" below, computed only from what the game already stores.
- Final styling, built on `docs/DESIGN.md`, desktop and mobile, dark and light, English and French.

## Non-goals

- Sign-in, profile editing, avatars uploaded by players.
- Achievements (the game keeps them locally, never sends them).
- Car prices and unlock conditions.

## Anti-goals

- Exposing a Steam account id in any form (`Profile_Steam.SystemID`, `ghost_v18.user`, `Score.Owner`, `Track.UploaderID`, `FileData.username`, `_Installation`).
- Shipping game assets (images, models). Only text facts (names) and paint colour values are used.
- Empty tiles or placeholder text for missing data: a block without data is not rendered.

## Data available (from a real server, 2026-12-12)

| Class | Fields used | Notes |
|---|---|---|
| `Profile_Steam` | `SystemID`, `DriverLevel`, `FavouriteCar`, `FavouriteSong`, `FavouriteGenre`, `createdAt`, `updatedAt` | One per player, written by `gaOnline.tickUpdateProfile`. `SystemID` is the online id, the same value as `Score.Owner` and `ghost_v18.user`. |
| `Score` | `Owner`, `SongID`, `Score`, `Finishes`, `Mode`, `PlayerAlias`, `updatedAt` | `Mode` is always `0` in the PC build: other values are ignored. |
| `Track` | `objectId`, `Title`, `Artist`, `Genre`, `Span`, `Tempo`, `Plays`, `UploaderID`, `Uploader` | |
| `ghost_v18` | `user`, `song`, `score`, `car`, `pack` | Best run per player and song; gives the car and paint used. |

Meaning of the game values (read from the game files, read-only, by Claude Code on the owner's PC):

- **`DriverLevel`**: float in `[0, 40]`. Integer part = level shown by the game; decimals = progress to the next level. XP thresholds `T[0..40]`: 0, then 500,000 to 10,000,000 by steps of 500,000 (levels 1 to 20), then 11M, 12M, 13M, 14M, 15M, 17.5M, 20M, 22.5M, 25M, 27.5M, 30M, 40M, 50M, 75M, 100M, 125M, 250M, 500M, 750M, 1,000M. XP to next level = `(1 - frac) * (T[L+1] - T[L])`.
- **`FavouriteCar`**: index of the car with the most races (the game picks the lowest index on a tie, `0` when none). Not chosen by the player.
- **`FavouriteSong`**: `"<title>\n<artist>"` of the most played song of the player's local library. Not necessarily a track of the server.
- **`FavouriteGenre`**: buggy in the game (it takes the last genre with at least one play, not the most played one). Not used, except as a fallback (see below).
- **`ghost_v18.car`** / **`pack`**: 3-letter car code and 0-based paint index.

Cars, in `FavouriteCar` order: 0 `alf` Pulse, 1 `bui` Rocket, 2 `cor` Inferno, 3 `rs1` Comet, 4 `vau` Razor, 5 `fab` Photon, 6 `hon` Bolt, 7 `cad` Havana, 8 `rol` Ghost, 9 `mer` Blaze, 10 `mot` Harrington, 11 `pha` Deauville, 12 `che` Scrugg, 13 `f1r` Monaco, 14 `pl1` Police. Names are identical in every language. The 16th car (`dod`, Goliath) is not selectable and is ignored.

Paint names per car and pack index, and the three colours (`col0`, `col1`, `col2`, RGB) of each paint, come from the game's `paint_PC` table, dumped by the owner (`paint.json`). Example: `fab` pack 0 = Haze, `#0092CF #CF1400 #CF3200`. Pack index `i` has the name key `<car>pack<i+1>`; `mer` pack 6 is "Powder".

## Content

**Header**: initials avatar, name (`PlayerAlias` of the most recent score), level and progress bar with percentage and XP to the next level ("Max level" at 40), "Racing since" (`Profile_Steam.createdAt`, or first score when there is no profile), "Last race" (most recent score).

**Highlight tiles** (labels say they are computed):
- Most used car: name + paint swatch. The paint of the swatch is the paint of the most recent ghost recorded with that car; without one, pack 0.
- Most played genre: computed by the server, the `Track.Genre` with the most `Finishes` over the player's scores; `Profile_Steam.FavouriteGenre` only when the player has no score.
- Most played song: title and artist, linked to the track when a track of the server has the same title and artist (case-insensitive).

**Key figures**: 1st places, podiums, tracks played, races finished (sum of `Finishes`), tracks created (`Track.UploaderID` = owner), plays on created tracks (sum of their `Plays`).

**Tabs**:
- Records: tracks where the player ranks 1st (song, score, players on the track, date).
- Best scores: every track raced (song, score, rank "n of m", car + paint from the ghost when one exists, date).
- Created tracks: song, genre, duration, BPM, plays, record holder.

**States**: full profile; player without `Profile_Steam` (no level, no tiles); empty tabs (dashed box, one sentence); unknown id (404 page linking to `/leaderboards`); loading.

## Approaches considered

1. **Extend the existing hash view in `/leaderboards`**: least work, but the brief asks for a dedicated page and hash URLs are poor to share.
2. **Dedicated page `/players/<id>` fed by a new JSON endpoint (chosen)**: same architecture as `/tracks` and `/leaderboards` (static page + JSON from the `leaderboards` module), shareable URL, room for a future signed-in profile.
3. **Server-rendered HTML**: would break the "static pages, no build step" rule of the website.

## Design decisions

- **API**: `GET /api/players/:id` in the `leaderboards` module (modules never depend on each other; profiles are computed from the same objects). Returns the header, tiles, figures and the three lists in one payload; 404 when the id is unknown. Opaque id = existing HMAC of the online id.
- **Game data tables** (car names, paint names and colours, XP thresholds) live in one server file, `server/src/leaderboards/game-data.ts`, as plain constants with a comment on their origin. No game file is read at runtime.
- **Linking profiles to scores**: `Profile_Steam.SystemID` = `Score.Owner` = `ghost_v18.user` (same `getUniqueOnlineID`). A test covers a player with a profile and no score, and the reverse.
- **`Mode`**: scores with `Mode` other than `0` (or missing, treated as 0) are excluded from profiles and leaderboards alike.
- **Links**: every player name on `/leaderboards` and `/tracks` links to `/players/<id>`; `/leaderboards#player/<id>` redirects there. The old endpoint `/api/leaderboards/players/:id` was removed once nothing used it.
- **i18n**: English and French, as every page.

## Visual design

Delegated to Claude Design with the prompt given in the conversation on 2026-12-12 (players.html, style.css additions, DESIGN.md lines, every state). The builder plugs the delivered page into `GET /api/players/:id`; if the page and this document disagree on content, this document wins.

## Left to the builder

- Exact JSON shape of `/api/players/:id` (must carry everything in "Content").
- Matching of "most played song" with server tracks (normalisation of title/artist).
- How the delivered HTML from Claude Design is adapted to the server's asset hashing and `PUBLIC_URL` injection.

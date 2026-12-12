# Player Profiles Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Serve a complete player profile (`GET /api/players/:id`) computed from the objects the game stores, then plug the Claude Design page into it at `/players/<id>`.

**Architecture:** Everything lives in the `leaderboards` module (modules never depend on each other). Game constants (cars, paints, XP thresholds) go in one data file; profile computation in its own file built on the existing `Leaderboards` class; the route only wires them. The page (`players.html`) is delivered by Claude Design and integrated in the last task.

**Tech Stack:** Node 22, TypeScript, Fastify 5, `node:test` via `tsx --test`, SQLite store (`server/src/store.ts`). No new dependency.

**Spec:** `docs/superpowers/specs/2026-12-12-player-profiles-design.md`

## Global Constraints

- No Steam account id in any API output: `Profile_Steam.SystemID`, `ghost_v18.user`, `Score.Owner`, `Track.UploaderID` stay server-side. Players are identified by the existing 12-character HMAC id (`Leaderboards.playerId`).
- `Profile_Steam.SystemID` = `Score.Owner` = `ghost_v18.user` = `Track.UploaderID` (same online id).
- Only scores with `Mode` = 0 count (missing `Mode` counts as 0), in profiles and leaderboards alike.
- `DriverLevel`: level = integer part, progress = decimals, range [0, 40]; at 40 (or above) → max level, no progress.
- Cars in `FavouriteCar` order: `alf` Pulse, `bui` Rocket, `cor` Inferno, `rs1` Comet, `vau` Razor, `fab` Photon, `hon` Bolt, `cad` Havana, `rol` Ghost, `mer` Blaze, `mot` Harrington, `pha` Deauville, `che` Scrugg, `f1r` Monaco, `pl1` Police. `dod` (Goliath) is ignored.
- No game file is read at runtime; no game asset is shipped. Constants carry a comment saying they come from the game's `vehicleSelect`, `paint_PC` and `driverLevel_PC` tables.
- Website rules (`docs/DESIGN.md`, `docs/architecture.md`): static pages, no build step, no external resource, `data-i18n` strings in English and French, player data inserted as text only.

## Review Focus

1. Player with a `Profile_Steam` but no score (and no created track): the profile still answers 200 with level and tiles, empty lists, figures at 0.
2. Out-of-range or wrong-typed game values (`FavouriteCar` = 15, -1 or "5"; `DriverLevel` = 47, -2 or missing; ghost `car` = "dod" or "zzz"; `pack` beyond the car's paints): no crash, the related block is `null`.
3. A Steam id leaking through a field added later (name fallback, created tracks, record holder): the API test checks the raw body never contains the online ids used in fixtures.
4. Scores with `Mode` ≠ 0 or several `Score` objects of the same player and song: figures count only `Mode` 0, ranks use the best score.
5. `FavouriteSong` without `\n`, empty, or matching several tracks (same title and artist, different case): link to the most played match, plain text otherwise.

---

## File Structure

| File | Responsibility |
|---|---|
| `server/src/leaderboards/game-data.ts` (create) | Game constants and pure lookups: cars, paints, XP thresholds, `levelInfo` |
| `server/src/leaderboards/stats.ts` (modify) | `Mode` filter; expose `playerId` and `entriesOf` |
| `server/src/leaderboards/profile.ts` (create) | `buildProfile`: everything the profile page shows |
| `server/src/leaderboards/index.ts` (modify) | Route `GET /api/players/:id` |
| `server/src/web/index.ts`, `server/src/web/public/players.html` (create), `leaderboards.html`, `tracks.html`, `style.css` (modify) | Page and links (Task 5, after Claude Design delivers) |
| `server/test/game-data.test.ts`, `server/test/profile.test.ts` (create), `server/test/leaderboards.test.ts` (modify) | Tests |

---

### Task 1: Game data

**Files:**
- Create: `server/src/leaderboards/game-data.ts`
- Test: `server/test/game-data.test.ts`

**Interfaces:**
- Produces:
  - `interface Paint { name: string; colors: [string, string, string] }` (colors as `#RRGGBB`, uppercase)
  - `interface Car { code: string; name: string; paints: Paint[] }`
  - `const CARS: readonly Car[]` (15 cars, `FavouriteCar` order)
  - `carByIndex(index: unknown): Car | undefined` (integer number in range only)
  - `carByCode(code: unknown): Car | undefined`
  - `paintOf(car: Car, pack: unknown): Paint | undefined` (integer in range only)
  - `const LEVEL_XP: readonly number[]` (41 thresholds, `LEVEL_XP[0] = 0`, `LEVEL_XP[40] = 1_000_000_000`)
  - `interface LevelInfo { level: number; progress: number; xpToNext: number | null; max: boolean }`
  - `levelInfo(driverLevel: unknown): LevelInfo | undefined` (undefined unless a finite number ≥ 0)

- [ ] **Step 1: Write the failing tests** in `server/test/game-data.test.ts`

```ts
test("cars in FavouriteCar order", () => {
  assert.equal(CARS.length, 15);
  assert.equal(carByIndex(5)?.name, "Photon");
  assert.equal(carByIndex(5)?.code, "fab");
  assert.equal(carByIndex(14)?.name, "Police");
  for (const bad of [15, -1, 2.5, "5", null, undefined]) assert.equal(carByIndex(bad), undefined);
  assert.equal(carByCode("dod"), undefined);
});
test("paints: names and colours", () => {
  const fab = carByCode("fab")!;
  assert.deepEqual(paintOf(fab, 0), { name: "Haze", colors: ["#0092CF", "#CF1400", "#CF3200"] });
  assert.deepEqual(paintOf(carByCode("alf")!, 0)?.colors, ["#2B326C", "#2B7FA6", "#3EC7F1"]);
  assert.equal(paintOf(carByCode("mer")!, 6)?.name, "Powder");
  assert.equal(carByCode("f1r")!.paints.length, 1);
  assert.equal(paintOf(fab, 9), undefined);
  assert.equal(paintOf(fab, -1), undefined);
});
test("driver level", () => {
  const l = levelInfo(21.94676)!;
  assert.equal(l.level, 21);
  assert.ok(Math.abs(l.progress - 0.94676) < 1e-9);
  assert.equal(l.xpToNext, 53_240); // (1 - 0.94676) * (12M - 11M), rounded
  assert.equal(l.max, false);
  assert.deepEqual(levelInfo(40), { level: 40, progress: 1, xpToNext: null, max: true });
  assert.deepEqual(levelInfo(47), { level: 40, progress: 1, xpToNext: null, max: true });
  assert.equal(levelInfo(0)?.xpToNext, 500_000);
  for (const bad of [-2, NaN, "21", undefined]) assert.equal(levelInfo(bad), undefined);
});
```

- [ ] **Step 2: Run** `cd server && npx tsx --test test/game-data.test.ts` — Expected: FAIL (module not found).

- [ ] **Step 3: Implement `game-data.ts`**

Car order and names: Global Constraints. Paint names per car, by pack index 0..n (from the game's localisation keys `<car>pack<i+1>`):

| car | paints |
|---|---|
| alf | Arctic, Miami, Shadow, Ice, Forest, Rosso, Carmine, Glacier, Cobalt |
| bui | Brink, Cirrus, Mono, Alpine, Candyflip, Magenta, Drophead, Hotline |
| cor | Zinc, Mint Ice, Rosso, Lemonade, Apple, Studio, Treviso, Data |
| rs1 | Tangiers, Cameo, Lemonade, Apple, Bubblegum, Turbo, Splash |
| vau | Cobalt, Rosso, Sour, Apple, Target, Crystal, Midnight, Shade, Hotline |
| fab | Haze, Olympos, Rosso, Lemonade, Forest, Hotline, Ultra, Carbon, Mach |
| hon | Mojito, Deep Sky, Rosso, Apple, Midnight, Citronic, Powder, Downtown, Hotline |
| cad | Cherry, Bluenote, Butter, Cameo, Smartie, Apple, Royale, Midnight, Bird |
| rol | Tahiti, Blackout, Apple, Sour, Pharaoh, Blade, Hotline |
| mer | Blackout, Oxide, Gunmetal, Rosso, Candy, Dusk, Powder |
| mot | Iceberg, Midnight, Scirocco, Cameo, Lemonade, Apple, Pepper, Lightning, Hotline |
| pha | Rosso, Forest, Gunmetal, Blush, Scirocco, Cameo, Royale, Waffle |
| che | Iceberg, Sour, Candy, Neon, Cameo, Sunset, Crossroads, Jeepney, Hotline |
| f1r, pl1 | Default |

Colours: `col0`, `col1`, `col2` of `Paints[car][String(i + 1)]` in the owner's dump `/root/.claude/uploads/563d168d-b25a-587c-b9f9-5696b9222184/568ae1b8-paint.json` (RGB 0–255 as floats → `#RRGGBB`). Generate the constant once with a throwaway script (keep only names and colours; do not commit the dump). Pack counts in the dump match the table above (checked).

XP thresholds: `0`; then `500_000 × n` for n = 1..20; then `11e6, 12e6, 13e6, 14e6, 15e6, 17.5e6, 20e6, 22.5e6, 25e6, 27.5e6, 30e6, 40e6, 50e6, 75e6, 100e6, 125e6, 250e6, 500e6, 750e6, 1000e6`. `xpToNext = Math.round((1 - progress) * (LEVEL_XP[L+1] - LEVEL_XP[L]))`.

- [ ] **Step 4: Run** the test file — Expected: PASS. Then `npm run typecheck` (root) — Expected: no error.

- [ ] **Step 5: Commit** — `git add server/src/leaderboards/game-data.ts server/test/game-data.test.ts && git commit -m "Leaderboards: game data (cars, paints, driver levels)"`

---

### Task 2: Only `Mode` 0 scores count

**Files:**
- Modify: `server/src/leaderboards/stats.ts` (constructor loop over `scores`; `playerId` and `entriesOf` become public)
- Test: `server/test/leaderboards.test.ts`

**Interfaces:**
- Produces: `Leaderboards.playerId(owner: string): string` and `Leaderboards.entriesOf(playerId: string): PlayerEntry[]` now public (unchanged behaviour); `Leaderboards.scores: ParseObject[]` (readonly, the `Mode` 0 scores kept, for Task 3).

- [ ] **Step 1: Write the failing test** in `leaderboards.test.ts`: on a fresh app, a track with a `Mode: 0` score of 100 by "1000001" and a `Mode: 1` score of 999 by "1000003" → `/api/leaderboards/tracks/<id>` has one entry (score 100) and `/api/leaderboards` players do not include the `Mode: 1` player. A score without `Mode` field still counts.

- [ ] **Step 2: Run** `cd server && npx tsx --test test/leaderboards.test.ts` — Expected: the new test FAILS.

- [ ] **Step 3: Implement**: skip scores where `num(s.Mode) !== 0`; keep the kept scores in `readonly scores`.

- [ ] **Step 4: Run** the file — Expected: PASS (all tests).

- [ ] **Step 5: Commit** — `git commit -am "Leaderboards: ignore scores of other game modes"`

---

### Task 3: Profile computation

**Files:**
- Create: `server/src/leaderboards/profile.ts`
- Test: `server/test/profile.test.ts` (unit tests on `buildProfile` with in-memory `ParseObject`s; no HTTP)

**Interfaces:**
- Consumes: Task 1 lookups; Task 2 `Leaderboards` (`playerId`, `entriesOf`, `track`, `trackList`, `scores`).
- Produces:

```ts
export interface ProfileCar { code: string; name: string; paint: Paint }
export interface ProfileScore extends PlayerEntry { car: ProfileCar | null }
export interface PlayerProfile {
  id: string;
  name: string;
  since: string | null;      // ISO date
  lastRace: string | null;   // ISO date
  level: LevelInfo | null;
  car: ProfileCar | null;    // most used car (FavouriteCar)
  genre: string | null;      // most played genre
  song: { title: string; artist: string; trackId: string | null } | null;
  figures: { firsts: number; podiums: number; tracks: number; finishes: number; created: number; createdPlays: number };
  records: PlayerEntry[];    // rank 1 only, most recent first
  scores: ProfileScore[];    // every track raced, most recent first
  created: TrackSummary[];   // tracks whose UploaderID is the player, most played first
}
export function buildProfile(
  boards: Leaderboards,
  data: { profiles: ParseObject[]; ghosts: ParseObject[]; tracks: ParseObject[] },
  id: string,
): PlayerProfile | undefined;
```

Rules (from the spec, decided here):
- Owners known = `Score.Owner` of kept scores ∪ `Profile_Steam.SystemID` ∪ `Track.UploaderID`; `id` resolves to the owner with `boards.playerId(owner) === id`, else `undefined`.
- `name`: alias of the most recent kept score; else `Profile_Steam.Username`; else the `Uploader` of their most recent track; else `"?"`.
- `since`: `Profile_Steam.createdAt`, else the earliest kept score `createdAt`. `lastRace`: latest kept score `updatedAt`, else `null`.
- `level`: `levelInfo(Profile_Steam.DriverLevel)`, `null` without profile.
- `car`: `carByIndex(FavouriteCar)`; paint = `pack` of the most recent ghost (`createdAt`) of that owner with that car code, else pack 0; `null` if no profile or invalid index.
- `genre`: over the owner's kept scores, sum `Finishes` per non-empty `Track.Genre`; highest wins, tie → alphabetical. No score → `Profile_Steam.FavouriteGenre` when a non-empty string, else `null`.
- `song`: split `FavouriteSong` on the first `\n` → title, artist (both trimmed, title required). `trackId` = the track with the same title and artist (case-insensitive, trimmed), most `Plays` on a tie; `null` otherwise.
- `figures.finishes`: sum of `Finishes` over all the owner's kept `Score` objects; `created`/`createdPlays`: count and sum of `Plays` of the owner's tracks.
- `scores[].car`: most recent ghost of the owner for that song (`ghost.song === trackId`) with a known car code and paint; `null` otherwise.

- [ ] **Step 1: Write the failing tests** in `profile.test.ts`, with fixtures modelled on the real data (owner "283891650" alias "Dest"; `Profile_Steam` with `DriverLevel: 21.94676`, `FavouriteCar: 5`, `FavouriteSong: "Je suis un noob\nMokotz"`, `FavouriteGenre: "dance"`; tracks "Canalla" (pop) and "ANTIFRAGILE" (dance) uploaded by him; a ghost `{ user, song: canalla, car: "fab", pack: 0 }`). Tests:
  - `full profile`: name "Dest", level 21 with `xpToNext` 53240, car `{ code: "fab", name: "Photon", paint.name: "Haze" }`, genre from finishes (more Finishes on the pop track → "pop", not "dance"), song `{ title: "Je suis un noob", artist: "Mokotz", trackId: null }`, figures, records, `scores[canalla].car.paint.name === "Haze"`, created sorted by plays.
  - `song links to the server track`: `FavouriteSong` "canalla\nRomeo Santos" (different case) → `trackId` of Canalla; two matching tracks → the one with more plays.
  - `profile without scores`: answers, empty lists, figures 0, genre "dance" (fallback), `lastRace` null.
  - `scores without profile`: level, car, song null; genre computed.
  - `invalid game values`: `FavouriteCar: 15` → car null; `DriverLevel: "x"` → level null; ghost car "dod" → score car null; ghost pack 42 → score car null.
  - `unknown id` → `undefined`.

- [ ] **Step 2: Run** `cd server && npx tsx --test test/profile.test.ts` — Expected: FAIL (module not found).

- [ ] **Step 3: Implement `buildProfile`** in `profile.ts` following the rules above.

- [ ] **Step 4: Run** the file — Expected: PASS. `npm run typecheck` — no error.

- [ ] **Step 5: Commit** — `git add server/src/leaderboards/profile.ts server/test/profile.test.ts && git commit -m "Leaderboards: player profile computation"`

---

### Task 4: Route `GET /api/players/:id`

**Files:**
- Modify: `server/src/leaderboards/index.ts` (header comment lists the route)
- Test: `server/test/leaderboards.test.ts`
- Docs: `docs/architecture.md` (leaderboards row: add `/api/players/:id`), README website table (`/api/players/<id>` mentioned with `/leaderboards`)

**Interfaces:**
- Consumes: `buildProfile` (Task 3); `store.all("Profile_Steam")`, `store.all("ghost_v18")`, `store.all("Track")`, `store.all("Score")`.
- Produces: `GET /api/players/:id` → 200 `PlayerProfile` with `cache-control: no-store`, or 404 `{ error: "Player not found." }`.

- [ ] **Step 1: Write the failing test** (HTTP, through `app.inject`, posting objects with `POST /classes/<Class>` as the existing tests do): the profile of Alice (id from `/api/leaderboards`) answers 200 with `name` and `figures.tracks`; a player "1000009" who posted a `Profile_Steam` (`SystemID: "1000009"`, `DriverLevel: 3.5`) and one score has `level.level === 3` (profile-only players are covered by the Task 3 unit tests, which build `Leaderboards` with a known secret); `/api/players/nope` → 404; the raw body of every profile response contains none of the fixture owner ids (`"1000001"`, `"1000002"`, `"1000009"`).

- [ ] **Step 2: Run** `cd server && npx tsx --test test/leaderboards.test.ts` — Expected: new test FAILS (404 on the route).

- [ ] **Step 3: Implement the route**, rebuilding `Leaderboards` per request as the other routes do.

- [ ] **Step 4: Run** `npm test` (root) — Expected: all tests PASS. `npm run typecheck` — no error.

- [ ] **Step 5: Commit** — `git commit -am "Leaderboards: GET /api/players/:id"`

---

### Task 5: Profile page (after Claude Design delivers `players.html`)

Blocked until the owner sends the Claude Design output. If the delivered page and the spec disagree on content, the spec wins.

**Files:**
- Create: `server/src/web/public/players.html` (from Claude Design, adapted)
- Modify: `server/src/web/index.ts` (route `/players/:id`), `server/src/web/public/style.css`, `leaderboards.html`, `tracks.html`, `docs/DESIGN.md` (components table, planned-pages line replaced), `docs/architecture.md` (web module and files table), README (website table, features table: Player profiles → Experimental)
- Test: `server/test/app.test.ts`

**Interfaces:**
- Consumes: `GET /api/players/:id` (Task 4). The page reads the id from `location.pathname` (`/players/<id>`).

- [ ] **Step 1: Write the failing tests**: `GET /players/abc123def456` → 200 HTML with `cache-control: no-cache` and versioned asset URLs (`/style.css?v=`); `GET /players/` → 404.

- [ ] **Step 2: Run** `cd server && npx tsx --test test/app.test.ts` — Expected: FAIL.

- [ ] **Step 3: Implement**: serve `players.html` through `versionAssets` for `/players/:id` (one body for every id); add `players.html` to the build copy (already covered by `*.html`). Adapt the delivered page: data from `/api/players/<id>`, every player-provided string through `textContent`, strings in `STRINGS.en`/`STRINGS.fr`.

- [ ] **Step 4: Links**: every player name in `leaderboards.html` (`playerLink`) and `tracks.html` points to `/players/<id>`; `leaderboards.html` redirects `#player/<id>` to `/players/<id>` with `location.replace`.

- [ ] **Step 5: Run** `npm test` — PASS. Then check the page in Chromium (Playwright, `deviceScaleFactor: 1`): full profile, player without profile, unknown id, 375 px wide, dark and light; no console error.

- [ ] **Step 6: Commit** — `git commit -am "Website: player profile page"`

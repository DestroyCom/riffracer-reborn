import type { ParseObject } from "../store.js";
import { carByCode, carByIndex, levelInfo, MAX_LEVEL, paintOf, type Car, type Paint } from "./game-data.js";
import { ownerOf, type Leaderboards } from "./stats.js";

/**
 * Player profile served by `GET /api/players/:id` to `/players/<id>` (players.html: the
 * shape is documented at the top of its script).
 *
 * Built from the objects the game stores:
 * - Profile_Steam: { SystemID, DriverLevel, FavouriteCar, FavouriteSong, FavouriteGenre }, one per player;
 * - ghost_v18: { user, song, car, pack }, best run of a player on a song (car and paint used);
 * - Score and Track, through the Leaderboards (scores of game mode 0 only).
 * `SystemID`, `ghost_v18.user`, `Score.Owner` and `Track.UploaderID` are the same online
 * account id: it is only used to match the objects and never appears in the result.
 */

export interface ProfilePaint {
  name: string;
  colors: [string, string, string];
}

export interface ProfileCar {
  name: string;
  paint: ProfilePaint | null;
}

export interface PlayerProfile {
  player: { id: string; name: string; firstRaceAt: string | null; lastRaceAt: string | null; archived: boolean };
  /** null while the player has no game profile (Profile_Steam). */
  profile: { level: number; maxLevel: number; progress: number; xpToNext: number | null } | null;
  /** null when there is not enough history for any of the three values. */
  highlights: {
    car: ProfileCar | null;
    genre: string | null;
    song: { title: string; artist: string; trackId: string | null } | null;
  } | null;
  stats: {
    firsts: number;
    podiums: number;
    tracksPlayed: number;
    racesFinished: number;
    tracksCreated: number;
    createdTrackPlays: number;
  };
  records: { trackId: string; title: string; artist: string; score: number; players: number; date: string; archived: boolean }[];
  scores: {
    trackId: string;
    title: string;
    artist: string;
    score: number;
    rank: number;
    players: number;
    date: string;
    archived: boolean;
    car: ProfileCar | null;
  }[];
  created: {
    trackId: string;
    title: string;
    artist: string;
    genre: string | null;
    duration: number;
    bpm: number;
    plays: number;
    archived: boolean;
    record: { playerId: string; player: string; score: number } | null;
  }[];
}

const text = (v: unknown) => (typeof v === "string" ? v.trim() : "");
const num = (v: unknown) => (typeof v === "number" && Number.isFinite(v) ? v : 0);
const same = (a: string, b: string) => a.localeCompare(b, undefined, { sensitivity: "accent" }) === 0;
/** Most recent object first. */
const byRecent = (a: ParseObject, b: ParseObject) => (b.updatedAt || b.createdAt).localeCompare(a.updatedAt || a.createdAt);
/** Most recent first; same timestamp: the later object first (lists come in insertion order). */
const newestFirst = <T extends ParseObject>(list: T[]): T[] => [...list].reverse().sort(byRecent);

const paintView = (paint: Paint | undefined): ProfilePaint | null =>
  paint ? { name: paint.name, colors: [...paint.colors] } : null;

export function buildProfile(
  boards: Leaderboards,
  data: { profiles: ParseObject[]; ghosts: ParseObject[]; tracks: ParseObject[] },
  id: string,
): PlayerProfile | undefined {
  // Resolve the opaque id to the online account id, among every player the server knows.
  const owners = new Set<string>();
  for (const s of boards.scores) owners.add(ownerOf(s.Owner));
  for (const p of data.profiles) owners.add(ownerOf(p.SystemID));
  for (const t of data.tracks) owners.add(ownerOf(t.UploaderID));
  owners.delete("");
  const owner = [...owners].find((o) => boards.playerId(o) === id);
  if (owner === undefined) return undefined;

  const scores = newestFirst(boards.scores.filter((s) => ownerOf(s.Owner) === owner));
  const game = newestFirst(data.profiles.filter((p) => ownerOf(p.SystemID) === owner))[0];
  const ghosts = newestFirst(data.ghosts.filter((g) => ownerOf(g.user) === owner && carByCode(g.car)));
  const created = data.tracks.filter((t) => ownerOf(t.UploaderID) === owner);
  const tracks = new Map(data.tracks.map((t) => [t.objectId, t]));

  // Races finished per track: the game keeps a count per score object; with several
  // objects for the same track, the highest count is kept (never counted twice).
  const finishes = new Map<string, { count: number; last: string }>();
  for (const s of scores) {
    const song = text(s.SongID);
    const known = finishes.get(song);
    if (!known) finishes.set(song, { count: num(s.Finishes), last: s.updatedAt });
    else known.count = Math.max(known.count, num(s.Finishes));
  }

  const entries = boards.entriesOf(id);
  const level = game ? levelInfo(game.DriverLevel) : undefined;
  const latestUpload = newestFirst(created)[0];
  const name = text(scores[0]?.PlayerAlias) || text(game?.Username) || text(latestUpload?.Uploader) || "?";
  const firstScore = scores.reduce<string | null>((min, s) => (min === null || s.createdAt < min ? s.createdAt : min), null);

  const carOf = (car: Car, pack: unknown): ProfileCar => ({ name: car.name, paint: paintView(paintOf(car, pack)) });

  return {
    player: {
      id,
      name,
      firstRaceAt: game?.createdAt ?? firstScore,
      lastRaceAt: scores[0]?.updatedAt ?? null,
      archived: boards.isArchivedPlayer(owner),
    },
    profile: level
      ? { level: level.level, maxLevel: MAX_LEVEL, progress: level.progress, xpToNext: level.xpToNext }
      : null,
    highlights: highlights(),
    stats: {
      firsts: entries.filter((e) => e.rank === 1).length,
      podiums: entries.filter((e) => e.rank <= 3).length,
      tracksPlayed: entries.length,
      racesFinished: [...finishes.values()].reduce((sum, f) => sum + f.count, 0),
      tracksCreated: created.length,
      createdTrackPlays: created.reduce((sum, t) => sum + num(t.Plays), 0),
    },
    records: entries
      .filter((e) => e.rank === 1)
      .map((e) => ({ trackId: e.trackId, title: e.title, artist: e.artist, score: e.score, players: e.entries, date: e.date, archived: e.archived })),
    scores: entries.map((e) => {
      const ghost = ghosts.find((g) => text(g.song) === e.trackId);
      const car = ghost && carByCode(ghost.car);
      return {
        trackId: e.trackId,
        title: e.title,
        artist: e.artist,
        score: e.score,
        rank: e.rank,
        players: e.entries,
        date: e.date,
        archived: e.archived,
        car: car ? carOf(car, ghost.pack) : null,
      };
    }),
    created: created
      .map((t) => boards.summary(t))
      .sort((a, b) => b.plays - a.plays || b.createdAt.localeCompare(a.createdAt))
      .map((t) => ({
        trackId: t.id,
        title: t.title,
        artist: t.artist,
        genre: t.genre || null,
        duration: t.duration,
        bpm: t.tempo,
        plays: t.plays,
        archived: t.archived,
        record: t.best,
      })),
  };

  function highlights(): PlayerProfile["highlights"] {
    // Most used car: the game's own count of races per car (FavouriteCar); without a game
    // profile, the car of most of the player's ghosts. Paint: the most recent ghost with
    // that car, else its first paint.
    let car: ProfileCar | null = null;
    const favourite = game ? carByIndex(game.FavouriteCar) : undefined;
    const counted = favourite ?? mostCommon(ghosts.map((g) => carByCode(g.car)!));
    if (counted) {
      const ghost = ghosts.find((g) => g.car === counted.code);
      car = carOf(counted, ghost && paintOf(counted, ghost.pack) ? ghost.pack : 0);
    }

    // Most played genre: computed from the races finished on this server (the game's
    // FavouriteGenre is not reliable); the game's value only without any finished race.
    const perGenre = new Map<string, number>();
    for (const [song, f] of finishes) {
      const genre = text(tracks.get(song)?.Genre);
      if (genre && f.count > 0) perGenre.set(genre, (perGenre.get(genre) ?? 0) + f.count);
    }
    const genre =
      [...perGenre.entries()].sort((a, b) => b[1] - a[1] || a[0].localeCompare(b[0]))[0]?.[0] ??
      (perGenre.size === 0 ? text(game?.FavouriteGenre) || null : null);

    // Most played song: the game's FavouriteSong ("Title\nArtist"), linked to the track of
    // this server with the same title and artist; else the track with the most races.
    let song: { title: string; artist: string; trackId: string | null } | null = null;
    const raw = typeof game?.FavouriteSong === "string" ? game.FavouriteSong : "";
    const cut = raw.indexOf("\n");
    const title = text(cut < 0 ? raw : raw.slice(0, cut));
    const artist = cut < 0 ? "" : text(raw.slice(cut + 1));
    if (title) {
      const match = data.tracks
        .filter((t) => same(text(t.Title), title) && same(text(t.Artist), artist))
        .sort((a, b) => num(b.Plays) - num(a.Plays))[0];
      song = { title, artist, trackId: match?.objectId ?? null };
    } else {
      const top = [...finishes.entries()]
        .filter(([s]) => tracks.has(s))
        .sort((a, b) => b[1].count - a[1].count || b[1].last.localeCompare(a[1].last))[0];
      const t = top && tracks.get(top[0])!;
      if (t) song = { title: text(t.Title) || "?", artist: text(t.Artist), trackId: t.objectId };
    }

    return car || genre || song ? { car, genre, song } : null;
  }
}

/** Most frequent value; on a tie, the first one met. */
function mostCommon<T>(values: T[]): T | undefined {
  const counts = new Map<T, number>();
  for (const v of values) counts.set(v, (counts.get(v) ?? 0) + 1);
  let best: T | undefined;
  for (const [v, n] of counts) if (best === undefined || n > counts.get(best)!) best = v;
  return best;
}

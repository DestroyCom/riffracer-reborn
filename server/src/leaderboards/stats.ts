import { createHmac, randomBytes } from "node:crypto";
import type { ParseObject, Store } from "../store.js";

/**
 * Leaderboards computed from the objects stored by the game:
 * - Track: { Title, Artist, Genre, Plays, PlaysDaily, PlaysWeekly, Uploader, ... }
 * - Score: { SongID (Track objectId), Owner (Steam account id), PlayerAlias, Score, Finishes, Mode, ... }
 *
 * Only scores of game mode 0 count (`Mode` missing counts as 0): it is the only mode of
 * the PC game, other values are ignored.
 *
 * Steam account ids are never published: players are identified by an opaque id
 * derived from the account id with a server secret.
 */

export interface PlayerRef {
  player: string;
  playerId: string;
}

export interface TrackSummary {
  id: string;
  title: string;
  artist: string;
  genre: string;
  uploader: string;
  /** Opaque public id of the uploader (never the account id), null when unknown. */
  uploaderId: string | null;
  /** Song length in seconds. */
  duration: number;
  /** Beats per minute. */
  tempo: number;
  plays: number;
  playsWeekly: number;
  playsDaily: number;
  entries: number;
  best: (PlayerRef & { score: number }) | null;
  createdAt: string;
}

export interface TrackEntry extends PlayerRef {
  rank: number;
  score: number;
  finishes: number;
  date: string;
}

export interface PlayerSummary {
  id: string;
  name: string;
  entries: number;
  firsts: number;
  podiums: number;
  lastPlayed: string;
}

export interface PlayerEntry {
  trackId: string;
  title: string;
  artist: string;
  score: number;
  rank: number;
  entries: number;
  date: string;
}

const text = (v: unknown) => (typeof v === "string" ? v : "");
const num = (v: unknown) => (typeof v === "number" && Number.isFinite(v) ? v : 0);

/** Online account id as a string (the game sends it as a string or a number). */
export function ownerOf(v: unknown): string {
  return typeof v === "string" ? v : typeof v === "number" && Number.isFinite(v) ? String(v) : "";
}

/** Opaque public id of a player, derived from the online account id with the server secret. */
export function opaquePlayerId(secret: string, owner: string): string {
  return createHmac("sha256", secret).update(owner).digest("base64url").slice(0, 12);
}

/** Server secret of the opaque player ids (kept in the store meta table, never published). */
export function playersSecret(store: Store): string {
  let secret = store.getMeta("players.secret");
  if (!secret) {
    secret = randomBytes(32).toString("hex");
    store.setMeta("players.secret", secret);
  }
  return secret;
}

export class Leaderboards {
  private readonly tracks = new Map<string, ParseObject>();
  /** Best score of each player on each track, sorted by score (rank order). */
  private readonly boards = new Map<string, TrackEntry[]>();
  private readonly players = new Map<string, { name: string; lastPlayed: string }>();
  /** Scores that count (game mode 0, with a song and an owner). */
  readonly scores: ParseObject[] = [];

  constructor(
    tracks: ParseObject[],
    scores: ParseObject[],
    private readonly secret: string,
  ) {
    for (const t of tracks) this.tracks.set(t.objectId, t);

    const best = new Map<string, Map<string, ParseObject>>();
    for (const s of scores) {
      const song = text(s.SongID);
      const owner = ownerOf(s.Owner);
      // Mode 0, or no Mode at all: "1", null or any other value is another game mode.
      if (!song || !owner || (s.Mode !== undefined && s.Mode !== 0)) continue;
      this.scores.push(s);
      const bySong = best.get(song) ?? new Map<string, ParseObject>();
      best.set(song, bySong);
      const current = bySong.get(owner);
      if (!current || num(s.Score) > num(current.Score)) bySong.set(owner, s);

      // Display name: the alias of the most recent score of the player.
      const id = this.playerId(owner);
      const known = this.players.get(id);
      // Same timestamp: the later object wins (objects come in insertion order).
      if (!known || s.updatedAt >= known.lastPlayed) {
        this.players.set(id, { name: text(s.PlayerAlias) || known?.name || "?", lastPlayed: s.updatedAt });
      }
    }

    for (const [song, byOwner] of best) {
      const entries = [...byOwner.entries()]
        .map(([owner, s]) => ({ owner, s }))
        .sort((a, b) => num(b.s.Score) - num(a.s.Score) || a.s.updatedAt.localeCompare(b.s.updatedAt));
      this.boards.set(
        song,
        entries.map(({ owner, s }, i) => {
          const playerId = this.playerId(owner);
          return {
            rank: i + 1,
            player: this.players.get(playerId)?.name ?? "?",
            playerId,
            score: num(s.Score),
            finishes: num(s.Finishes),
            date: s.updatedAt,
          };
        }),
      );
    }
  }

  /** Opaque public id of a player, derived from the online account id. */
  playerId(owner: string): string {
    return opaquePlayerId(this.secret, owner);
  }

  summary(t: ParseObject): TrackSummary {
    const board = this.boards.get(t.objectId) ?? [];
    const top = board[0];
    return {
      id: t.objectId,
      title: text(t.Title),
      artist: text(t.Artist),
      genre: text(t.Genre),
      uploader: text(t.Uploader),
      uploaderId: ownerOf(t.UploaderID) ? this.playerId(ownerOf(t.UploaderID)) : null,
      duration: Math.round(num(t.Span)),
      tempo: Math.round(num(t.Tempo)),
      plays: num(t.Plays),
      playsWeekly: num(t.PlaysWeekly),
      playsDaily: num(t.PlaysDaily),
      entries: board.length,
      best: top ? { player: top.player, playerId: top.playerId, score: top.score } : null,
      createdAt: t.createdAt,
    };
  }

  /** Tracks, most played first. */
  trackList(): TrackSummary[] {
    return [...this.tracks.values()]
      .map((t) => this.summary(t))
      .sort((a, b) => b.plays - a.plays || b.createdAt.localeCompare(a.createdAt));
  }

  track(id: string): { track: TrackSummary; scores: TrackEntry[] } | undefined {
    const t = this.tracks.get(id);
    return t ? { track: this.summary(t), scores: this.boards.get(id) ?? [] } : undefined;
  }

  /** Best score of a player on each track raced, most recent first. */
  entriesOf(playerId: string): PlayerEntry[] {
    const out: PlayerEntry[] = [];
    for (const [song, board] of this.boards) {
      const entry = board.find((e) => e.playerId === playerId);
      const t = this.tracks.get(song);
      if (!entry || !t) continue;
      out.push({
        trackId: song,
        title: text(t.Title),
        artist: text(t.Artist),
        score: entry.score,
        rank: entry.rank,
        entries: board.length,
        date: entry.date,
      });
    }
    return out.sort((a, b) => b.date.localeCompare(a.date));
  }

  /** Players, by number of first places, then podiums, then tracks played. */
  playerList(): PlayerSummary[] {
    return [...this.players.entries()]
      .map(([id, p]) => {
        const entries = this.entriesOf(id);
        return {
          id,
          name: p.name,
          entries: entries.length,
          firsts: entries.filter((e) => e.rank === 1).length,
          podiums: entries.filter((e) => e.rank <= 3).length,
          lastPlayed: p.lastPlayed,
        };
      })
      .filter((p) => p.entries > 0)
      .sort((a, b) => b.firsts - a.firsts || b.podiums - a.podiums || b.entries - a.entries || a.name.localeCompare(b.name));
  }
}

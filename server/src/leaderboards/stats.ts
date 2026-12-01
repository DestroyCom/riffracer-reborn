import { createHmac } from "node:crypto";
import type { ParseObject } from "../store.js";

/**
 * Leaderboards computed from the objects stored by the game:
 * - Track: { Title, Artist, Genre, Plays, PlaysDaily, PlaysWeekly, Uploader, ... }
 * - Score: { SongID (Track objectId), Owner (Steam account id), PlayerAlias, Score, Finishes, ... }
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

export class Leaderboards {
  private readonly tracks = new Map<string, ParseObject>();
  /** Best score of each player on each track, sorted by score (rank order). */
  private readonly boards = new Map<string, TrackEntry[]>();
  private readonly players = new Map<string, { name: string; lastPlayed: string }>();

  constructor(
    tracks: ParseObject[],
    scores: ParseObject[],
    private readonly secret: string,
  ) {
    for (const t of tracks) this.tracks.set(t.objectId, t);

    const best = new Map<string, Map<string, ParseObject>>();
    for (const s of scores) {
      const song = text(s.SongID);
      const owner = text(s.Owner) || (typeof s.Owner === "number" ? String(s.Owner) : "");
      if (!song || !owner) continue;
      const bySong = best.get(song) ?? new Map<string, ParseObject>();
      best.set(song, bySong);
      const current = bySong.get(owner);
      if (!current || num(s.Score) > num(current.Score)) bySong.set(owner, s);

      // Display name: the alias of the most recent score of the player.
      const id = this.playerId(owner);
      const known = this.players.get(id);
      if (!known || s.updatedAt > known.lastPlayed) {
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

  private playerId(owner: string): string {
    return createHmac("sha256", this.secret).update(owner).digest("base64url").slice(0, 12);
  }

  private summary(t: ParseObject): TrackSummary {
    const board = this.boards.get(t.objectId) ?? [];
    const top = board[0];
    return {
      id: t.objectId,
      title: text(t.Title),
      artist: text(t.Artist),
      genre: text(t.Genre),
      uploader: text(t.Uploader),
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

  private entriesOf(playerId: string): PlayerEntry[] {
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

  player(id: string): { player: PlayerSummary; scores: PlayerEntry[] } | undefined {
    const player = this.playerList().find((p) => p.id === id);
    return player ? { player, scores: this.entriesOf(id) } : undefined;
  }
}

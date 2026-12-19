import type { FastifyBaseLogger } from "fastify";
import type { ArchiveConfig } from "../config.js";
import type { ParseObject, Store } from "../store.js";

/**
 * On-demand import from a read-only archive of the original servers
 * (rebane2001's riffapi.hobune.stream; on unless ARCHIVE_IMPORT=false).
 *
 * The archive cannot list its content: it only answers exact queries. So tracks are
 * imported one song at a time, when the game looks for a song that this server does
 * not know (Artist + TitleStripped, or objectId), with the scores of each track.
 * Imported objects keep their archive objectId, so the scores still point to their track
 * and a player's new best score replaces their old one, as on the original servers.
 *
 * The archive no longer changes: a song is looked up once, found or not
 * (meta key "archive.<key>"). A failed lookup is retried at the next query.
 *
 * Archive query limits (checked on 2026-12-19): at most 20 results, limit above 20 and
 * skip ignored; Span accepts $gte/$lte; Score results always come by descending score and
 * only $gt works on Score. So a song with more than 20 versions is fetched by Span ranges,
 * and only the 20 best scores of each track can be imported.
 */

const TRACK_CLASS = "Track";
const SCORE_CLASS = "Score";
/** Most results the archive returns for one query. */
const ARCHIVE_MAX_RESULTS = 20;
/** Span ranges (seconds) searched when a song has more versions than one query returns. */
const SPAN_RANGES: [number, number][] = [
  [0, 150],
  [150, 200],
  [200, 240],
  [240, 280],
  [280, 330],
  [330, 420],
  [420, 100_000],
];
/** A Span range narrower than this is not split again. */
const MIN_SPAN_WIDTH = 0.01;
/** Time an archive request may take, in the background, after the game got its answer. */
const REQUEST_TIMEOUT_MS = 30_000;
const ID = /^[A-Za-z0-9]{1,32}$/;

type Where = Record<string, unknown>;

/** What a Track query asks the archive for, or undefined when it cannot be looked up. */
export function archiveKey(where: Where | undefined): { key: string; where: Where; window?: Where } | undefined {
  if (!where) return undefined;
  if (typeof where.objectId === "string" && ID.test(where.objectId)) {
    return { key: `id:${where.objectId}`, where: { objectId: where.objectId } };
  }
  const { Artist, TitleStripped } = where;
  if (typeof Artist === "string" && typeof TitleStripped === "string" && Artist && TitleStripped) {
    // Every version of the song (any Span): the local query then picks the matching one.
    const song = { Artist, TitleStripped };
    const span = spanWindow(where.Span);
    return {
      key: `song:${JSON.stringify([Artist, TitleStripped])}`,
      where: song,
      window: span && { ...song, Span: span },
    };
  }
  return undefined;
}

/** The Span range of a game query ({ $gte, $lte } or { $gt, $lt }), as understood by the archive. */
function spanWindow(span: unknown): { $gte: number; $lte: number } | undefined {
  if (!span || typeof span !== "object") return undefined;
  const s = span as Record<string, unknown>;
  const lo = s.$gte ?? s.$gt;
  const hi = s.$lte ?? s.$lt;
  return typeof lo === "number" && typeof hi === "number" ? { $gte: lo, $lte: hi } : undefined;
}

/** Keeps the fields of an archive object that can be stored; undefined when it is unusable. */
function clean(object: unknown): ParseObject | undefined {
  if (!object || typeof object !== "object" || Array.isArray(object)) return undefined;
  const o = object as Record<string, unknown>;
  if (typeof o.objectId !== "string" || !ID.test(o.objectId)) return undefined;
  if (typeof o.createdAt !== "string" || typeof o.updatedAt !== "string") return undefined;
  const out: Record<string, unknown> = {};
  for (const [k, v] of Object.entries(o)) if (!k.startsWith("_")) out[k] = v;
  return out as ParseObject;
}

export class ArchiveImporter {
  private readonly pending = new Map<string, Promise<number>>();
  /** Every import in progress, quick ones included. */
  private readonly running = new Set<Promise<unknown>>();
  private readonly source: string;

  constructor(
    private readonly store: Store,
    private readonly config: ArchiveConfig,
    private readonly log: FastifyBaseLogger,
    private readonly fetchFn: typeof fetch = fetch,
  ) {
    this.source = new URL(config.url).host;
  }

  /**
   * Imports the tracks matching a Track query that found nothing locally.
   * When the game gives the Span of its file, the versions of that Span are imported
   * first (two requests) and the other versions of the song in the background.
   * Waits at most ARCHIVE_TIMEOUT_MS: a slower import goes on in the background and
   * serves the next query. Returns true when the archive answered in time, so the local
   * query is worth running again.
   */
  async lookup(where: Where | undefined): Promise<boolean> {
    const target = archiveKey(where);
    if (!target) return false;
    const metaKey = `archive.${target.key}`;
    if (this.store.getMeta(metaKey) !== undefined) return false;

    let run = this.pending.get(target.key);
    if (!run) {
      run = this.importTracks(target.where)
        .then((count) => {
          this.store.setMeta(metaKey, new Date().toISOString());
          if (count)
            this.log.info(
              { archive: this.source, query: target.where, tracks: count },
              "tracks imported from the archive",
            );
          return count;
        })
        .catch((err: unknown) => {
          this.log.warn({ archive: this.source, query: target.where, err: String(err) }, "archive lookup failed");
          return -1;
        })
        .finally(() => this.pending.delete(target.key));
      this.pending.set(target.key, run);
    }

    // The versions of the file's Span: what the game is waiting for.
    const quick = target.window && this.importTracks(target.window, false).catch(() => -1);

    // -1: failed or too slow.
    let timer: NodeJS.Timeout | undefined;
    const timeout = new Promise<number>((resolve) => {
      timer = setTimeout(() => resolve(-1), this.config.timeoutMs);
    });
    try {
      return (await Promise.race([quick ?? run, timeout])) >= 0;
    } finally {
      clearTimeout(timer);
    }
  }

  /** Resolves when the imports in progress have ended (tests, shutdown). */
  async idle(): Promise<void> {
    while (this.running.size) await Promise.all(this.running);
  }

  /**
   * Fetches the tracks and their scores, then stores them together. `everyVersion`
   * fetches more than one archive answer when it is full.
   */
  private importTracks(where: Where, everyVersion = true): Promise<number> {
    const run = this.fetchAndStore(where, everyVersion);
    const tracked = run.catch(() => undefined).finally(() => this.running.delete(tracked));
    this.running.add(tracked);
    return run;
  }

  private async fetchAndStore(where: Where, everyVersion: boolean): Promise<number> {
    const tracks = (await (everyVersion ? this.findTracks(where) : this.query(TRACK_CLASS, where)))
      .map(clean)
      .filter((t): t is ParseObject => !!t && !this.store.get(TRACK_CLASS, t.objectId));
    if (!tracks.length) return 0;

    const scores = await Promise.all(
      tracks.map((t) => this.query(SCORE_CLASS, { SongID: t.objectId }, { order: "-Score" })),
    );

    return this.store.transaction(() => {
      let imported = 0;
      tracks.forEach((track, i) => {
        // The daily and weekly counters of 2016 would pollute today's charts.
        const stored = this.store.importObject(TRACK_CLASS, {
          ...track,
          PlaysDaily: 0,
          PlaysWeekly: 0,
          _archive: this.source,
        });
        if (!stored) return;
        imported++;
        for (const raw of scores[i]) {
          const score = clean(raw);
          if (score && score.SongID === track.objectId) {
            this.store.importObject(SCORE_CLASS, { ...score, _archive: this.source });
          }
        }
      });
      return imported;
    });
  }

  /** Every version of a song: when one query is full, the Span range is split in two. */
  private async findTracks(where: Where): Promise<unknown[]> {
    const first = await this.query(TRACK_CLASS, where);
    if (first.length < ARCHIVE_MAX_RESULTS) return first;
    const found = new Map<string, unknown>();
    const add = (list: unknown[]) => {
      for (const t of list) {
        const id = (t as { objectId?: unknown } | null)?.objectId;
        if (typeof id === "string") found.set(id, t);
      }
    };
    add(first);
    const search = async ([lo, hi]: [number, number]): Promise<void> => {
      const list = await this.query(TRACK_CLASS, { ...where, Span: { $gte: lo, $lte: hi } });
      add(list);
      if (list.length < ARCHIVE_MAX_RESULTS || hi - lo < MIN_SPAN_WIDTH) return;
      const mid = (lo + hi) / 2;
      await Promise.all([search([lo, mid]), search([mid, hi])]);
    };
    await Promise.all(SPAN_RANGES.map(search));
    return [...found.values()];
  }

  /** One archive query. */
  private async query(className: string, where: Where, extra: Record<string, string> = {}): Promise<unknown[]> {
    const params = new URLSearchParams({ where: JSON.stringify(where), limit: "1000", ...extra });
    const res = await this.fetchFn(`${this.config.url}/classes/${className}?${params}`, {
      signal: AbortSignal.timeout(REQUEST_TIMEOUT_MS),
      headers: { accept: "application/json" },
    });
    if (!res.ok) throw new Error(`${className} query answered HTTP ${res.status}`);
    const body = (await res.json()) as { results?: unknown };
    if (!Array.isArray(body.results)) throw new Error(`${className} query answered without results`);
    return body.results;
  }
}

import type { Store } from "../store.js";

/**
 * Daily and weekly play counters of tracks (charts "today" and "this week").
 *
 * The game creates tracks with PlaysDaily and PlaysWeekly at 0 and increments them
 * with Plays; resetting them is the server's job. Periods are in UTC, weeks start
 * on Monday. The last reset is stored, so a restart neither skips nor repeats one.
 */

const TRACK_CLASS = "Track";
const COUNTERS = { daily: "PlaysDaily", weekly: "PlaysWeekly" } as const;

/** Period keys of a date: the UTC day, and the UTC Monday of its week. */
export function periodKeys(now: Date): { daily: string; weekly: string } {
  const day = now.toISOString().slice(0, 10);
  const monday = new Date(Date.UTC(now.getUTCFullYear(), now.getUTCMonth(), now.getUTCDate()));
  monday.setUTCDate(monday.getUTCDate() - ((monday.getUTCDay() + 6) % 7));
  return { daily: day, weekly: monday.toISOString().slice(0, 10) };
}

/** Resets the counters whose period has ended. Returns the reset counters. */
export function resetPlayCounters(store: Store, now = new Date()): string[] {
  const keys = periodKeys(now);
  const reset: string[] = [];
  store.transaction(() => {
    for (const period of ["daily", "weekly"] as const) {
      const metaKey = `plays.${period}`;
      const last = store.getMeta(metaKey);
      if (last === keys[period]) continue;
      store.setMeta(metaKey, keys[period]);
      // First start: nothing to reset, the current period has just begun.
      if (last === undefined) continue;
      const field = COUNTERS[period];
      for (const track of store.all(TRACK_CLASS)) {
        if (track[field] !== 0) store.save(TRACK_CLASS, { ...track, [field]: 0 });
      }
      reset.push(field);
    }
  });
  return reset;
}

import { test } from "node:test";
import assert from "node:assert/strict";
import { mkdtempSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { periodKeys, resetPlayCounters } from "../src/parse/counters.js";
import { Store } from "../src/store.js";

test("period keys: UTC day and Monday of the week", () => {
  assert.deepEqual(periodKeys(new Date("2026-12-06T23:59:00Z")), { daily: "2026-12-06", weekly: "2026-11-30" }); // Sunday
  assert.deepEqual(periodKeys(new Date("2026-12-07T00:00:00Z")), { daily: "2026-12-07", weekly: "2026-12-07" }); // Monday
});

test("daily and weekly play counters are reset when their period ends", () => {
  const store = new Store(join(mkdtempSync(join(tmpdir(), "riffracer-test-")), "parse.sqlite"));
  const { objectId } = store.insert("Track", { Plays: 10, PlaysDaily: 3, PlaysWeekly: 7 });
  const counters = () => {
    const t = store.get("Track", objectId)!;
    return [t.Plays, t.PlaysDaily, t.PlaysWeekly];
  };

  // First start: nothing is reset.
  assert.deepEqual(resetPlayCounters(store, new Date("2026-12-02T10:00:00Z")), []);
  assert.deepEqual(counters(), [10, 3, 7]);
  // Same day: nothing.
  assert.deepEqual(resetPlayCounters(store, new Date("2026-12-02T23:00:00Z")), []);
  // Next day, same week: daily only.
  assert.deepEqual(resetPlayCounters(store, new Date("2026-12-03T00:01:00Z")), ["PlaysDaily"]);
  assert.deepEqual(counters(), [10, 0, 7]);
  // Next Monday: both.
  assert.deepEqual(resetPlayCounters(store, new Date("2026-12-07T08:00:00Z")), ["PlaysDaily", "PlaysWeekly"]);
  assert.deepEqual(counters(), [10, 0, 0]);
  store.close();
});

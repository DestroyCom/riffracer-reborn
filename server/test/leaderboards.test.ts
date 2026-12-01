// Leaderboards built from the requests the game sends at the end of a race
// (captured from the game; ids and names here are made up).
import { test } from "node:test";
import assert from "node:assert/strict";
import { buildApp } from "../src/app.js";
import { testConfig } from "./helpers.js";

const app = await buildApp(testConfig());
const json = { "content-type": "application/json" };
const post = async (cls: string, body: object) => {
  const res = await app.inject({ method: "POST", url: `/classes/${cls}`, headers: json, payload: JSON.stringify(body) });
  assert.equal(res.statusCode, 201, res.body);
  return res.json().objectId as string;
};
const get = async (url: string) => {
  const res = await app.inject({ url });
  return { status: res.statusCode, body: res.json(), raw: res.body };
};

const track = (title: string, plays: number) => ({
  Artist: "Some Artist",
  Title: title,
  TitleStripped: title.toLowerCase(),
  Genre: "pop",
  Span: 200.5,
  Tempo: 120,
  Plays: plays,
  PlaysDaily: 0,
  PlaysWeekly: plays,
  SourceSKU: "PC",
  UploaderID: "1000001",
  Uploader: "Alice",
});
const score = (song: string, owner: string, alias: string, value: number) => ({
  Score: value,
  Version: 1,
  Platform: "PC",
  PlayerAlias: alias,
  Owner: owner,
  SongID: song,
  Mode: 0,
  Finishes: 1,
});

const songA = await post("Track", track("Song A", 5));
const songB = await post("Track", track("Song B", 9));
await post("Track", track("Nobody played", 0));
await post("Score", score(songA, "1000001", "Alice", 70000));
await post("Score", score(songA, "1000002", "Bob", 80000));
await post("Score", score(songA, "1000001", "Alice", 50000)); // worse score of the same player: ignored
await post("Score", score(songB, "1000001", "Alice-renamed", 60000));

test("overview: tracks by plays, players by first places", async () => {
  const { status, body, raw } = await get("/api/leaderboards");
  assert.equal(status, 200);
  assert.deepEqual(
    body.tracks.map((t: { title: string }) => t.title),
    ["Song B", "Song A", "Nobody played"],
  );
  const a = body.tracks[1];
  assert.equal(a.entries, 2);
  assert.equal(a.best.player, "Bob");
  assert.equal(a.best.score, 80000);
  assert.equal(a.duration, 201);
  assert.equal(a.tempo, 120);
  assert.equal(body.tracks[2].best, null);

  assert.deepEqual(
    body.players.map((p: { name: string; firsts: number; entries: number }) => [p.name, p.firsts, p.entries]),
    [
      ["Alice-renamed", 1, 2],
      ["Bob", 1, 1],
    ],
  );
  // Steam account ids are never published.
  assert.ok(!raw.includes("100000"), "account ids must not appear");
});

test("track ranking: best score per player", async () => {
  const { body } = await get(`/api/leaderboards/tracks/${songA}`);
  assert.deepEqual(
    body.scores.map((s: { rank: number; player: string; score: number }) => [s.rank, s.player, s.score]),
    [
      [1, "Bob", 80000],
      [2, "Alice-renamed", 70000],
    ],
  );
  assert.equal((await get("/api/leaderboards/tracks/nope")).status, 404);
});

test("player page: scores and ranks", async () => {
  const { body: overview } = await get("/api/leaderboards");
  const alice = overview.players[0].id;
  assert.match(alice, /^[A-Za-z0-9_-]{12}$/);
  const { body } = await get(`/api/leaderboards/players/${alice}`);
  assert.equal(body.player.name, "Alice-renamed");
  assert.deepEqual(
    body.scores.map((s: { title: string; rank: number; entries: number }) => [s.title, s.rank, s.entries]).sort(),
    [
      ["Song A", 2, 2],
      ["Song B", 1, 1],
    ],
  );
  assert.equal((await get("/api/leaderboards/players/nope")).status, 404);
});

test("player ids are stable across restarts", async () => {
  const config = testConfig();
  const first = await buildApp(config);
  const song = (await first.inject({ method: "POST", url: "/classes/Track", headers: json, payload: JSON.stringify(track("X", 1)) })).json().objectId;
  await first.inject({ method: "POST", url: "/classes/Score", headers: json, payload: JSON.stringify(score(song, "42", "P", 1)) });
  const id1 = (await first.inject({ url: "/api/leaderboards" })).json().players[0].id;
  await first.close();
  const second = await buildApp(config);
  const id2 = (await second.inject({ url: "/api/leaderboards" })).json().players[0].id;
  await second.close();
  assert.equal(id1, id2);
});

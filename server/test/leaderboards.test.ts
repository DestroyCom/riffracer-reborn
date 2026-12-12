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
  // The uploader is linked by the same opaque id as the player (Alice uploaded and played).
  const alice = body.players.find((p: { name: string }) => p.name === "Alice-renamed").id;
  assert.equal(a.uploaderId, alice);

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

test("player profile: scores and ranks", async () => {
  const { body: overview } = await get("/api/leaderboards");
  const alice = overview.players[0].id;
  assert.match(alice, /^[A-Za-z0-9_-]{12}$/);
  const { body } = await get(`/api/players/${alice}`);
  assert.equal(body.player.name, "Alice-renamed");
  assert.deepEqual(
    body.scores.map((s: { title: string; rank: number; players: number }) => [s.title, s.rank, s.players]).sort(),
    [
      ["Song A", 2, 2],
      ["Song B", 1, 1],
    ],
  );
  assert.equal((await get("/api/players/nope")).status, 404);
  assert.equal((await get(`/api/leaderboards/players/${alice}`)).status, 404, "old endpoint removed");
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

test("only scores of game mode 0 count", async () => {
  const fresh = await buildApp(testConfig());
  const send = (cls: string, body: object) =>
    fresh.inject({ method: "POST", url: `/classes/${cls}`, headers: json, payload: JSON.stringify(body) });
  const song = (await send("Track", track("Modes", 1))).json().objectId;
  await send("Score", score(song, "1000001", "Alice", 100));
  await send("Score", { ...score(song, "1000003", "Carol", 999), Mode: 1 });
  await send("Score", { ...score(song, "1000005", "Eve", 998), Mode: "1" });
  await send("Score", { ...score(song, "1000006", "Finn", 997), Mode: null });
  const { Mode: _mode, ...noMode } = score(song, "1000004", "Dan", 50);
  await send("Score", noMode);
  const board = (await fresh.inject({ url: `/api/leaderboards/tracks/${song}` })).json();
  assert.deepEqual(board.scores.map((s: { player: string; score: number }) => [s.player, s.score]), [["Alice", 100], ["Dan", 50]]);
  const players = (await fresh.inject({ url: "/api/leaderboards" })).json().players.map((p: { name: string }) => p.name);
  assert.ok(!players.includes("Carol") && !players.includes("Eve") && !players.includes("Finn"));
  await fresh.close();
});

test("player profile API", async () => {
  await post("Profile_Steam", { SystemID: "1000009", Username: "Zoe", DriverLevel: 3.5, FavouriteCar: 0, FavouriteSong: "Song A\nSome Artist", FavouriteGenre: "rock", Platform: "PC" });
  await post("Score", score(songB, "1000009", "Zoe", 10000));
  await post("ghost_v18", { user: "1000009", song: songB, score: 10000, car: "alf", pack: 1 });

  const { body: overview } = await get("/api/leaderboards");
  const ids = Object.fromEntries(overview.players.map((p: { name: string; id: string }) => [p.name, p.id]));

  const alice = await get(`/api/players/${ids["Alice-renamed"]}`);
  assert.equal(alice.status, 200);
  assert.equal(alice.body.player.name, "Alice-renamed");
  assert.equal(alice.body.profile, null);
  assert.equal(alice.body.stats.tracksPlayed, 2);
  assert.equal(alice.body.stats.tracksCreated, 3); // UploaderID of the fixture tracks

  const zoe = await get(`/api/players/${ids.Zoe}`);
  assert.equal(zoe.status, 200);
  assert.equal(zoe.body.profile.level, 3);
  assert.equal(zoe.body.profile.progress, 0.5);
  assert.deepEqual(zoe.body.highlights.car, { name: "Pulse", paint: { name: "Miami", colors: ["#AF00AF", "#AA00AA", "#A500A5"] } });
  assert.equal(zoe.body.highlights.song.trackId, songA);
  assert.equal(zoe.body.scores[0].car.paint.name, "Miami");
  assert.equal(zoe.body.scores[0].rank, 2);

  const missing = await get("/api/players/nope");
  assert.equal(missing.status, 404);
  assert.deepEqual(missing.body, { error: "Player not found." });

  // Online account ids are never published.
  for (const raw of [alice.raw, zoe.raw]) {
    for (const owner of ["1000001", "1000002", "1000009"]) assert.ok(!raw.includes(owner), `${owner} must not appear`);
  }
});

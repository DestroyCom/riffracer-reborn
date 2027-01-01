// On-demand import from the archive of the original servers (on unless ARCHIVE_IMPORT=false).
// A fake archive reproduces the limits of riffapi.hobune.stream: 20 results at most,
// skip and limit above 20 ignored, scores by descending score.
import { test, after } from "node:test";
import assert from "node:assert/strict";
import Fastify from "fastify";
import { buildApp } from "../src/app.js";
import { find } from "../src/parse/query.js";
import type { ParseObject } from "../src/store.js";
import { testConfig } from "./helpers.js";

const archived: Record<string, ParseObject[]> = { Track: [], Score: [] };
const requests: { cls: string; where: Record<string, unknown> }[] = [];
let failing = false;
let delayMs = 0;

const fake = Fastify();
fake.get<{ Params: { cls: string }; Querystring: { where?: string } }>("/classes/:cls", async (req, reply) => {
  const where = JSON.parse(req.query.where ?? "{}") as Record<string, unknown>;
  requests.push({ cls: req.params.cls, where });
  if (delayMs) await new Promise((r) => setTimeout(r, delayMs));
  if (failing) return reply.code(502).send("Bad gateway");
  // The archive only understands $gte/$lte on Span and $gt on Score: other operators are ignored.
  const supported = Object.fromEntries(Object.entries(where).filter(([k, v]) => typeof v !== "object" || k === "Span"));
  const objects = archived[req.params.cls] ?? [];
  const order = req.params.cls === "Score" ? "-Score" : undefined;
  return reply
    .type("text/html; charset=utf-8")
    .send(JSON.stringify(find(objects, { where: supported, order, limit: 20 })));
});
const archiveUrl = await fake.listen({ port: 0, host: "127.0.0.1" });
after(() => fake.close());

let ids = 0;
const id = (prefix: string) => `${prefix}${String(++ids).padStart(10 - prefix.length, "0")}`;
const old = { createdAt: "2016-01-05T04:23:29.243Z", updatedAt: "2016-05-21T20:41:10.939Z" };
const archiveTrack = (artist: string, stripped: string, span: number) => {
  const track: ParseObject = {
    ...old,
    objectId: id("T"),
    Artist: artist,
    Title: stripped,
    TitleStripped: stripped,
    Span: span,
    Tempo: 120,
    Genre: "dance",
    Plays: 5,
    PlaysDaily: 5,
    PlaysWeekly: 5,
    SourceSKU: "PC",
    UploaderID: "33809309",
    Uploader: "Kain",
  };
  archived.Track.push(track);
  return track;
};
const archiveScore = (song: string, owner: string, score: number) =>
  archived.Score.push({
    ...old,
    objectId: id("S"),
    SongID: song,
    Owner: owner,
    PlayerAlias: owner,
    Score: score,
    Mode: 0,
    Finishes: 1,
    Version: 1,
    Platform: "PC",
  });

async function server(env: NodeJS.ProcessEnv = {}) {
  const app = await buildApp(testConfig({ ARCHIVE_IMPORT: "true", ARCHIVE_URL: archiveUrl, ...env }));
  after(() => app.close());
  const query = async (cls: string, where: object, extra: Record<string, string> = {}) => {
    const qs = new URLSearchParams({ where: JSON.stringify(where), ...extra });
    const res = await app.inject({ url: `/classes/${cls}?${qs}` });
    assert.equal(res.statusCode, 200, res.body);
    return res.json() as { results: Record<string, unknown>[]; count?: number };
  };
  /** Waits for the imports that go on in the background. */
  const idle = () => app.archiveImporter!.idle();
  return { app, query, idle };
}

/** The query sent by the game when it converts a song (startParseCheck). */
const gameQuery = (artist: string, stripped: string, span: number) => ({
  Artist: artist,
  TitleStripped: stripped,
  Span: { $gte: span - 1, $lte: span + 1 },
});

test("ARCHIVE_IMPORT=false: the archive is never asked", async () => {
  const lucky = archiveTrack("Daft Punk", "getlucky", 270.28);
  const app = await buildApp(testConfig({ ARCHIVE_IMPORT: "false", ARCHIVE_URL: archiveUrl }));
  after(() => app.close());
  const before = requests.length;
  const res = await app.inject({
    url: `/classes/Track?where=${encodeURIComponent(JSON.stringify(gameQuery("Daft Punk", "getlucky", 270)))}`,
  });
  assert.deepEqual(res.json().results, []);
  assert.equal((await app.inject({ url: `/classes/Track/${lucky.objectId}` })).statusCode, 404);
  assert.equal(requests.length, before);
});

test("an unknown song is imported with its scores and keeps its archive ids", async () => {
  const lucky = archiveTrack("Daft Punk", "getlucky", 361.49);
  const other = archiveTrack("Daft Punk", "getlucky", 732.7);
  archiveScore(lucky.objectId, "240696947", 186000);
  archiveScore(lucky.objectId, "44041120", 134000);
  archiveScore(other.objectId, "1", 5000);
  const { query, idle } = await server();

  const found = await query("Track", gameQuery("Daft Punk", "getlucky", 361));
  assert.equal(found.results.length, 1);
  assert.equal(found.results[0].objectId, lucky.objectId);
  assert.equal(found.results[0].createdAt, lucky.createdAt);
  assert.equal(found.results[0].Plays, 5);
  assert.equal(found.results[0].PlaysDaily, 0, "old daily and weekly counters are not imported");
  assert.equal(found.results[0].PlaysWeekly, 0);
  assert.equal("_archive" in found.results[0], false);

  const scores = await query("Score", { SongID: lucky.objectId }, { order: "-Score" });
  assert.deepEqual(
    scores.results.map((s) => s.Owner),
    ["240696947", "44041120"],
  );
  // The other versions of the song are imported in the background.
  await idle();
  assert.equal((await query("Score", { SongID: other.objectId })).results.length, 1);

  // Imported once: the next queries are answered locally.
  const before = requests.length;
  await query("Track", gameQuery("Daft Punk", "getlucky", 361));
  await query("Track", gameQuery("Daft Punk", "getlucky", 500));
  assert.equal(requests.length, before);
});

test("a song missing from the archive is looked up only once", async () => {
  const { query, idle } = await server();
  const before = requests.length;
  assert.deepEqual((await query("Track", gameQuery("Nobody", "nothing", 200))).results, []);
  await idle();
  const asked = requests.length;
  assert.ok(asked > before);
  await query("Track", gameQuery("Nobody", "nothing", 200));
  await query("Track", gameQuery("Nobody", "nothing", 300));
  assert.equal(requests.length, asked);
});

test("a song with more versions than one archive answer is fetched by Span ranges", async () => {
  const versions = Array.from({ length: 45 }, (_, i) => archiveTrack("Avicii", "levels", 150 + i * 7.3));
  const { query, idle } = await server();
  const first = await query("Track", gameQuery("Avicii", "levels", 150));
  assert.equal(first.results.length, 1, "the version of the file is imported first");
  await idle();
  const all = await query("Track", { Artist: "Avicii", TitleStripped: "levels" }, { limit: "1000" });
  assert.deepEqual(all.results.map((t) => t.objectId).sort(), versions.map((t) => t.objectId).sort());
});

test("a track asked by id is imported", async () => {
  const track = archiveTrack("Linkin Park", "numb", 300.97);
  archiveScore(track.objectId, "101741863", 4200);
  const { app, query } = await server();
  const res = await app.inject({ url: `/classes/Track/${track.objectId}` });
  assert.equal(res.statusCode, 200, res.body);
  assert.equal(res.json().Artist, "Linkin Park");
  assert.equal((await query("Score", { SongID: track.objectId })).results.length, 1);
  const missing = await query("Track", { objectId: "NoSuchId01" });
  assert.deepEqual(missing.results, []);
});

test("a song already on the server is not looked up", async () => {
  const { app, query } = await server();
  const body = { Artist: "Local", TitleStripped: "song", Title: "Song", Span: 200, Plays: 0 };
  await app.inject({
    method: "POST",
    url: "/classes/Track",
    headers: { "content-type": "application/json" },
    payload: JSON.stringify(body),
  });
  const before = requests.length;
  assert.equal((await query("Track", gameQuery("Local", "song", 200))).results.length, 1);
  assert.equal(requests.length, before);
});

test("an unavailable archive gives the local answer and is asked again next time", async () => {
  archiveTrack("Muse", "uprising", 305);
  const { query, idle } = await server();
  failing = true;
  try {
    assert.deepEqual((await query("Track", gameQuery("Muse", "uprising", 305))).results, []);
    await idle();
  } finally {
    failing = false;
  }
  assert.equal((await query("Track", gameQuery("Muse", "uprising", 305))).results.length, 1);
});

test("a slow archive does not hold the game: the import ends in the background", async () => {
  archiveTrack("Queen", "dontstopmenow", 209);
  const { query } = await server({ ARCHIVE_TIMEOUT_MS: "50" });
  delayMs = 200;
  try {
    const started = Date.now();
    assert.deepEqual((await query("Track", gameQuery("Queen", "dontstopmenow", 209))).results, []);
    assert.ok(Date.now() - started < 180, "answered before the archive");
    await new Promise((r) => setTimeout(r, 600));
  } finally {
    delayMs = 0;
  }
  assert.equal((await query("Track", gameQuery("Queen", "dontstopmenow", 209))).results.length, 1);
});

test("the website tells imported data from data of this server", async () => {
  const old1 = archiveTrack("Tagged", "imported", 200); // uploaded by 33809309
  archiveScore(old1.objectId, "501", 9000);
  archiveScore(old1.objectId, "502", 8000);
  archiveScore(old1.objectId, "503", 7000);
  archiveScore(old1.objectId, "504", 6000);
  const { app, query, idle } = await server();
  await query("Track", gameQuery("Tagged", "imported", 200));
  await idle();
  const send = async (method: "POST" | "PUT", url: string, body: object) => {
    const res = await app.inject({ method, url, headers: { "content-type": "application/json" }, payload: JSON.stringify(body) });
    assert.ok(res.statusCode < 300, res.body);
  };
  const scoreId = async (owner: string) => (await query("Score", { Owner: owner })).results[0].objectId as string;
  // 502 beats their old score, 503 only has a game profile here, 504 converts a song, 600 is new.
  await send("PUT", `/classes/Score/${await scoreId("502")}`, { Score: 8500 });
  await send("POST", "/classes/Profile_Steam", { SystemID: "503", DriverLevel: 1 });
  await send("POST", "/classes/Track", { Artist: "New", Title: "local", TitleStripped: "local", Span: 100, UploaderID: "504", Uploader: "504" });
  await send("POST", "/classes/Score", { SongID: old1.objectId, Owner: "600", PlayerAlias: "600", Score: 100, Mode: 0, Finishes: 1 });
  await send("PUT", `/classes/Track/${old1.objectId}`, { Plays: { __op: "Increment", amount: 1 } });

  type Row = { id: string; name: string; title: string; archived: boolean };
  const { tracks, players } = (await app.inject({ url: "/api/leaderboards" })).json() as { tracks: Row[]; players: Row[] };
  assert.deepEqual(Object.fromEntries(tracks.map((t) => [t.title, t.archived])), { imported: true, local: false });
  assert.deepEqual(Object.fromEntries(players.map((p) => [p.name, p.archived])), {
    501: true, 502: false, 503: false, 504: false, 600: false,
  });

  const board = (await app.inject({ url: `/api/leaderboards/tracks/${old1.objectId}` })).json();
  assert.deepEqual(
    board.scores.map((s: { player: string; archived: boolean }) => [s.player, s.archived]),
    [["501", true], ["502", false], ["503", true], ["504", true], ["600", false]],
  );

  const profile = async (name: string) =>
    (await app.inject({ url: `/api/players/${players.find((p) => p.name === name)!.id}` })).json();
  const veteran = await profile("501");
  assert.equal(veteran.player.archived, true);
  assert.equal(veteran.scores[0].archived, true);
  assert.equal(veteran.records[0].archived, true);
  const back = await profile("504");
  assert.equal(back.player.archived, false);
  assert.equal(back.scores[0].archived, true);
  assert.equal(back.created[0].archived, false);
});

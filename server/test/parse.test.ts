// Parse REST API as used by the game (Parse .NET SDK through ParseOctane.dll):
// queries are sent as GET with where/order/limit/skip/count, writes as POST/PUT JSON.
import { test } from "node:test";
import assert from "node:assert/strict";
import { buildApp } from "../src/app.js";
import { testConfig } from "./helpers.js";

const config = testConfig();
const app = await buildApp(config);

const json = { "content-type": "application/json" };
const create = async (cls: string, body: object, headers: object = {}) => {
  const res = await app.inject({ method: "POST", url: `/classes/${cls}`, headers: { ...json, ...headers }, payload: JSON.stringify(body) });
  assert.equal(res.statusCode, 201, res.body);
  return res.json() as { objectId: string; createdAt: string };
};
const query = async (cls: string, params: Record<string, unknown>) => {
  const qs = new URLSearchParams(
    Object.entries(params).map(([k, v]) => [k, typeof v === "string" ? v : JSON.stringify(v)]),
  );
  const res = await app.inject({ method: "GET", url: `/classes/${cls}?${qs}` });
  assert.equal(res.statusCode, 200, res.body);
  return res.json() as { results: Record<string, unknown>[]; count?: number };
};

test("objects are stored and returned by id", async () => {
  const { objectId, createdAt } = await create("Track", { SongName: "Song", ArtistName: "Artist", Plays: 0 });
  assert.match(objectId, /^[A-Za-z0-9]{10}$/);
  assert.ok(!Number.isNaN(Date.parse(createdAt)));
  const res = await app.inject({ url: `/classes/Track/${objectId}` });
  assert.equal(res.json().SongName, "Song");
  assert.equal(res.json().objectId, objectId);
  assert.equal((await app.inject({ url: "/classes/Track/nope" })).statusCode, 404);
});

test("leaderboard: where + descending order + limit, rank by count", async () => {
  for (const [player, score] of [["ana", 900], ["bob", 1500], ["cid", 1200], ["dan", 300]] as const) {
    await create("Score", { SongID: "song-1", PlayerID: player, Score: score });
  }
  await create("Score", { SongID: "song-2", PlayerID: "ana", Score: 9999 });

  const top = await query("Score", { where: { SongID: "song-1" }, order: "-Score", limit: 3 });
  assert.deepEqual(top.results.map((r) => r.PlayerID), ["bob", "cid", "ana"]);

  const better = await query("Score", { where: { SongID: "song-1", Score: { $gt: 900 } }, count: 1, limit: 0 });
  assert.equal(better.count, 2, "ana is 3rd: two better scores");
  assert.deepEqual(better.results, []);

  const page2 = await query("Score", { where: { SongID: "song-1" }, order: "-Score", limit: 2, skip: 2 });
  assert.deepEqual(page2.results.map((r) => r.PlayerID), ["ana", "dan"]);
});

test("friends: $in on a field", async () => {
  const res = await query("Score", { where: { SongID: "song-1", PlayerID: { $in: ["ana", "dan"] } }, order: "-Score" });
  assert.deepEqual(res.results.map((r) => r.PlayerID), ["ana", "dan"]);
});

test("daily and weekly charts: ranges on dates", async () => {
  const past = { __type: "Date", iso: new Date(Date.now() - 86_400_000).toISOString() };
  const future = { __type: "Date", iso: new Date(Date.now() + 86_400_000).toISOString() };
  const today = await query("Score", { where: { createdAt: { $gte: past, $lte: future } }, count: 1, limit: 0 });
  assert.equal(today.count, 5);
  const none = await query("Score", { where: { createdAt: { $gte: future } }, count: 1, limit: 0 });
  assert.equal(none.count, 0);
});

test("atomic increment returns the new value", async () => {
  const { objectId } = await create("Track", { SongName: "Counted", Plays: 1 });
  const inc = { Plays: { __op: "Increment", amount: 1 }, PlaysDaily: { __op: "Increment", amount: 1 } };
  for (let i = 0; i < 3; i++) {
    const res = await app.inject({ method: "PUT", url: `/classes/Track/${objectId}`, headers: json, payload: JSON.stringify(inc) });
    assert.equal(res.statusCode, 200);
  }
  const object = (await app.inject({ url: `/classes/Track/${objectId}` })).json();
  assert.equal(object.Plays, 4);
  assert.equal(object.PlaysDaily, 3);
});

test("updates: plain values, Delete and AddUnique", async () => {
  const { objectId } = await create("Profile_Steam", { SystemID: "765", Username: "Player", Friends: ["a"] });
  const res = await app.inject({
    method: "PUT",
    url: `/classes/Profile_Steam/${objectId}`,
    headers: json,
    payload: JSON.stringify({ DriverLevel: 3, Username: { __op: "Delete" }, Friends: { __op: "AddUnique", objects: ["a", "b"] } }),
  });
  assert.ok(res.json().updatedAt);
  const object = (await app.inject({ url: `/classes/Profile_Steam/${objectId}` })).json();
  assert.equal(object.DriverLevel, 3);
  assert.equal(object.Username, undefined);
  assert.deepEqual(object.Friends, ["a", "b"]);
});

test("objects can be deleted", async () => {
  const { objectId } = await create("Challenge", { a: 1 });
  assert.equal((await app.inject({ method: "DELETE", url: `/classes/Challenge/${objectId}` })).statusCode, 200);
  assert.equal((await app.inject({ url: `/classes/Challenge/${objectId}` })).statusCode, 404);
});

test("queries sent as POST with _method GET", async () => {
  const res = await app.inject({
    method: "POST",
    url: "/classes/Score",
    headers: json,
    payload: JSON.stringify({ _method: "GET", where: { SongID: "song-2" } }),
  });
  assert.equal(res.statusCode, 200);
  assert.equal(res.json().results[0].Score, 9999);
});

test("batch operations", async () => {
  const res = await app.inject({
    method: "POST",
    url: "/batch",
    headers: json,
    payload: JSON.stringify({
      requests: [
        { method: "POST", path: "/1/classes/Finishes", body: { SongID: "s" } },
        { method: "PUT", path: "/classes/Finishes/nope", body: { a: 1 } },
      ],
    }),
  });
  const [ok, ko] = res.json();
  assert.ok(ok.success.objectId);
  assert.equal(ko.error.code, 101);
});

test("configuration classes stay fixed", async () => {
  await create("Configuration", { TrackConversionCost: 1 });
  const res = await query("Configuration", {});
  assert.equal(res.results.length, 1);
  assert.equal(res.results[0].TrackConversionCost, 300);
});

test("invalid where returns a Parse error", async () => {
  const res = await app.inject({ url: "/classes/Score?where=%7Bnot-json" });
  assert.equal(res.statusCode, 400);
  assert.equal(res.json().code, 102);
});

test("users: the first login of an unknown username creates the account (ReRiff clients)", async () => {
  const first = await app.inject({ url: "/login?username=RERIFFUSER&password=SECRET" });
  assert.equal(first.statusCode, 200);
  assert.match(first.json().sessionToken, /^r:/);
  assert.equal(first.json()._hashed_password, undefined, "password hash never sent");
  assert.equal(first.json().password, undefined, "password never sent");

  const again = await app.inject({ method: "POST", url: "/login", headers: json, payload: JSON.stringify({ username: "RERIFFUSER", password: "SECRET" }) });
  assert.equal(again.statusCode, 200);
  assert.equal(again.json().objectId, first.json().objectId);

  const wrong = await app.inject({ url: "/login?username=RERIFFUSER&password=OTHER" });
  assert.equal(wrong.statusCode, 404);
  assert.equal(wrong.json().code, 101);

  const empty = await app.inject({ url: "/login?username=&password=x" });
  assert.equal(empty.statusCode, 404);
  const noPassword = await app.inject({ url: "/login?username=NOPASS" });
  assert.equal(noPassword.statusCode, 404);
});

test("users: signup, login, session, duplicate, wrong password", async () => {
  const signup = await app.inject({
    method: "POST",
    url: "/users",
    headers: json,
    payload: JSON.stringify({ username: "steam_765", password: "pw", PlayerAlias: "Player" }),
  });
  assert.equal(signup.statusCode, 201);
  const { objectId, sessionToken } = signup.json();
  assert.match(sessionToken, /^r:/);

  const dup = await app.inject({ method: "POST", url: "/users", headers: json, payload: JSON.stringify({ username: "steam_765", password: "x" }) });
  assert.equal(dup.json().code, 202);

  const login = await app.inject({ url: "/login?username=steam_765&password=pw" });
  assert.equal(login.statusCode, 200);
  assert.equal(login.json().objectId, objectId);
  assert.equal(login.json().PlayerAlias, "Player");
  assert.equal(login.json()._hashed_password, undefined, "password hash never sent");

  const wrong = await app.inject({ url: "/login?username=steam_765&password=bad" });
  assert.equal(wrong.statusCode, 404);
  assert.equal(wrong.json().code, 101);

  const me = await app.inject({ url: "/users/me", headers: { "x-parse-session-token": sessionToken } });
  assert.equal(me.json().username, "steam_765");

  const forbidden = await app.inject({ method: "PUT", url: `/users/${objectId}`, headers: json, payload: JSON.stringify({ PlayerAlias: "Hacker" }) });
  assert.equal(forbidden.statusCode, 403);
  const allowed = await app.inject({
    method: "PUT",
    url: `/users/${objectId}`,
    headers: { ...json, "x-parse-session-token": sessionToken },
    payload: JSON.stringify({ PlayerAlias: "Renamed" }),
  });
  assert.equal(allowed.statusCode, 200);
  const users = await app.inject({ url: "/classes/_User?where=" + encodeURIComponent(JSON.stringify({ username: "steam_765" })) });
  assert.equal(users.json().results[0].PlayerAlias, "Renamed");
  assert.equal(users.json().results[0]._sessions, undefined);
});

test("files: upload then download (ghosts)", async () => {
  const data = Buffer.from([0, 1, 2, 250, 255, 10, 13]);
  const up = await app.inject({
    method: "POST",
    url: "/files/race.ghost",
    headers: { "content-type": "application/octet-stream", host: "riff.example.com" },
    payload: data,
  });
  assert.equal(up.statusCode, 201);
  const { url, name } = up.json();
  assert.match(name, /_race\.ghost$/);
  assert.equal(url, `http://riff.example.com/files/data/${name}`);
  const down = await app.inject({ url: new URL(url).pathname });
  assert.equal(down.statusCode, 200);
  assert.deepEqual(down.rawPayload, data);
  assert.equal((await app.inject({ url: "/files/data/..%2Fparse.sqlite" })).statusCode, 404);
});

test("data survives a restart", async () => {
  const persistent = testConfig();
  const first = await buildApp(persistent);
  await first.inject({ method: "POST", url: "/classes/Score", headers: json, payload: JSON.stringify({ Score: 42 }) });
  await first.close();
  const second = await buildApp(persistent);
  const res = await second.inject({ url: "/classes/Score" });
  assert.equal(res.json().results[0].Score, 42);
  await second.close();
});

test("events are accepted", async () => {
  assert.deepEqual((await app.inject({ method: "POST", url: "/events/AppOpened" })).json(), {});
});

test("include replaces pointers by the objects they point to", async () => {
  const track = await create("Track", { SongName: "Included song" });
  const pointer = { __type: "Pointer", className: "Track", objectId: track.objectId };
  const score = await create("Score", { SongID: "include-song", Score: 5, Track: pointer, Missing: { ...pointer, objectId: "nope" } });
  await create("Score", { SongID: "include-song", Score: 4, Track: "not a pointer" });

  const { results } = await query("Score", { where: { SongID: "include-song" }, order: "-Score", include: "Track,Missing" });
  assert.equal(results[0].objectId, score.objectId);
  const included = results[0].Track as Record<string, unknown>;
  assert.equal(included.__type, "Object");
  assert.equal(included.className, "Track");
  assert.equal(included.objectId, track.objectId);
  assert.equal(included.SongName, "Included song");
  assert.equal((results[0].Missing as Record<string, unknown>).__type, "Pointer");
  assert.equal(results[1].Track, "not a pointer");

  // Without include, pointers are returned as stored.
  const plain = await query("Score", { where: { SongID: "include-song" }, order: "-Score" });
  assert.equal((plain.results[0].Track as Record<string, unknown>).__type, "Pointer");

  const one = await app.inject({ url: `/classes/Score/${score.objectId}?include=Track` });
  assert.equal(one.json().Track.SongName, "Included song");
});

test("include follows dotted paths and never exposes private user fields", async () => {
  const signup = await app.inject({
    method: "POST", url: "/users", headers: json, payload: JSON.stringify({ username: "incl", password: "secret" }),
  });
  const user = { __type: "Pointer", className: "_User", objectId: signup.json().objectId };
  const profile = await create("Profile_Steam", { SystemID: "incl-1", User: user });
  await create("Score", { SongID: "include-dotted", Score: 1, Profile: { __type: "Pointer", className: "Profile_Steam", objectId: profile.objectId } });

  const { results } = await query("Score", { where: { SongID: "include-dotted" }, include: "Profile.User" });
  const included = (results[0].Profile as Record<string, Record<string, unknown>>).User;
  assert.equal(included.username, "incl");
  assert.equal(included.className, "_User");
  assert.ok(!Object.keys(included).some((k) => k.startsWith("_") && k !== "__type"));
});

test("include expands arrays of pointers and rejects oversized paths", async () => {
  const a = await create("Track", { SongName: "Array A" });
  const b = await create("Track", { SongName: "Array B" });
  const ptr = (objectId: string) => ({ __type: "Pointer", className: "Track", objectId });
  await create("Playlist", { Name: "include-array", Tracks: [ptr(a.objectId), ptr("nope"), ptr(b.objectId)] });
  const { results } = await query("Playlist", { where: { Name: "include-array" }, include: "Tracks" });
  const tracks = results[0].Tracks as Record<string, unknown>[];
  assert.deepEqual(tracks.map((t) => t.SongName ?? t.__type), ["Array A", "Pointer", "Array B"]);

  const deep = await app.inject({ url: `/classes/Playlist?include=${Array(6).fill("Next").join(".")}` });
  assert.equal(deep.statusCode, 400);
  const many = await app.inject({ url: `/classes/Playlist?include=${Array.from({ length: 11 }, (_, i) => `F${i}`).join(",")}` });
  assert.equal(many.statusCode, 400);
});

test("include stops when pointer arrays fan out too much", async () => {
  const loop = await create("Loop", { Name: "include-cycle" });
  const self = { __type: "Pointer", className: "Loop", objectId: loop.objectId };
  const put = await app.inject({
    method: "PUT", url: `/classes/Loop/${loop.objectId}`, headers: json,
    payload: JSON.stringify({ Next: Array(100).fill(self) }),
  });
  assert.equal(put.statusCode, 200, put.body);
  const res = await app.inject({ url: `/classes/Loop?include=Next.Next.Next.Next.Next` });
  assert.equal(res.statusCode, 400);
  assert.match(res.json().error, /too many/);
  assert.equal((await app.inject({ url: `/classes/Loop/${loop.objectId}?include=Next.Next.Next` })).statusCode, 400);
  assert.equal((await app.inject({ url: `/classes/Loop?include=Next` })).statusCode, 200);
});

test("users: authData and email are only returned to the account owner", async () => {
  const signup = await app.inject({
    method: "POST", url: "/users", headers: json,
    payload: JSON.stringify({ username: "private-fields", password: "pw", email: "p@example.test", authData: { steam: { id: "1", token: "secret" } } }),
  });
  const { objectId, sessionToken } = signup.json();
  for (const url of [`/users/${objectId}`, `/classes/_User/${objectId}`]) {
    const user = (await app.inject({ url })).json();
    assert.equal(user.username, "private-fields");
    assert.equal(user.authData, undefined, url);
    assert.equal(user.email, undefined, url);
  }
  const listed = (await app.inject({ url: `/users?where=${encodeURIComponent(JSON.stringify({ username: "private-fields" }))}` })).json();
  assert.equal(listed.results[0].authData, undefined);
  await create("Score", { SongID: "private-include", Owner: { __type: "Pointer", className: "_User", objectId } });
  const included = await query("Score", { where: { SongID: "private-include" }, include: "Owner" });
  assert.equal((included.results[0].Owner as Record<string, unknown>).authData, undefined);

  const me = (await app.inject({ url: "/users/me", headers: { "x-parse-session-token": sessionToken } })).json();
  assert.equal(me.authData.steam.id, "1");
  assert.equal(me.email, "p@example.test");
});

test("users: updates cannot set an empty or already used username, or an empty password", async () => {
  const signup = async (username: string) =>
    (await app.inject({ method: "POST", url: "/users", headers: json, payload: JSON.stringify({ username, password: "pw" }) })).json();
  const a = await signup("rename-a");
  await signup("rename-b");
  const put = (body: object) => app.inject({
    method: "PUT", url: `/users/${a.objectId}`, headers: { ...json, "x-parse-session-token": a.sessionToken }, payload: JSON.stringify(body),
  });
  assert.equal((await put({ password: "" })).statusCode, 400);
  assert.equal((await put({ username: "" })).statusCode, 400);
  assert.equal((await put({ username: 42 })).statusCode, 400);
  assert.equal((await put({ username: "rename-b" })).statusCode, 400);
  assert.equal((await put({ username: "rename-a" })).statusCode, 200);
  // Batch updates share the same checks.
  const batch = await app.inject({
    method: "POST", url: "/batch", headers: { ...json, "x-parse-session-token": a.sessionToken },
    payload: JSON.stringify({ requests: [{ method: "PUT", path: `/1/classes/_User/${a.objectId}`, body: { password: "" } }] }),
  });
  assert.ok(batch.json()[0].error, batch.body);
  const login = await app.inject({ url: "/login?username=rename-a&password=pw" });
  assert.equal(login.statusCode, 200);
});

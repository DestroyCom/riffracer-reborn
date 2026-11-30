import { test, after } from "node:test";
import assert from "node:assert/strict";
import Fastify from "fastify";
import { buildApp } from "../src/app.js";
import { loadConfig } from "../src/config.js";
import { sanitizeName, uniqueNames } from "../src/music/tree.js";

// --- Fake Jellyfin server -------------------------------------------------

const API_KEY = "jf-key";
const requests: string[] = [];
const jellyfin = Fastify();

const audio = (id: string, name: string, extra: object = {}) => ({
  Id: id,
  Name: name,
  Type: "Audio",
  Artists: ["Artist A"],
  RunTimeTicks: 10 * 10_000_000, // 10 s
  ...extra,
});
const media = (container: string, size: number, codec = container) => ({
  MediaSources: [{ Container: container, Size: size, MediaStreams: [{ Type: "Audio", Codec: codec }] }],
});

jellyfin.addHook("onRequest", async (req, reply) => {
  requests.push(req.url);
  if (!String(req.headers.authorization).includes(`Token="${API_KEY}"`)) return reply.code(401).send();
});
jellyfin.get("/Users", async () => [
  { Id: "u0", Name: "someone" },
  { Id: "u1", Name: "Player" },
]);
jellyfin.get("/Artists/AlbumArtists", async () => ({ Items: [{ Id: "ar1", Name: "Artist A" }] }));
jellyfin.get<{ Querystring: Record<string, string> }>("/Items", async (req) => {
  const q = req.query;
  if (q.UserId !== "u1") return { Items: [] };
  if (q.IncludeItemTypes === "MusicAlbum") {
    return { Items: [{ Id: "al1", Name: "Album: One?", AlbumArtist: "Artist A", ProductionYear: 2001 }] };
  }
  if (q.IncludeItemTypes === "Playlist") return { Items: [{ Id: "pl1", Name: "Road trip" }] };
  if (q.ParentId === "al1") {
    return {
      Items: [
        audio("t1", "Intro", { IndexNumber: 1, ParentIndexNumber: 1, ...media("flac", 1234) }),
        audio("t2", "Song", { IndexNumber: 2, ParentIndexNumber: 1, ...media("m4a", 999, "aac") }),
        audio("t3", "Opus in ogg", { IndexNumber: 3, ParentIndexNumber: 1, ...media("ogg", 500, "opus") }),
      ],
    };
  }
  if (q.SortBy === "DateCreated") return { Items: [audio("t1", "Intro", media("flac", 1234))] };
  return { Items: [] };
});
jellyfin.get("/Playlists/pl1/Items", async () => ({
  Items: [audio("t1", "Intro", media("flac", 1234)), { Id: "v1", Name: "A video", Type: "Video" }],
}));
jellyfin.get("/Audio/t1/stream", async (req, reply) => {
  assert.equal((req.query as Record<string, string>).static, "true");
  return reply.type("audio/flac").send(Buffer.from("FLAC-DATA"));
});
jellyfin.get("/Audio/t2/stream.mp3", async (req, reply) => {
  assert.equal((req.query as Record<string, string>).audioCodec, "mp3");
  return reply.type("audio/mpeg").send(Buffer.from("MP3-DATA"));
});

await jellyfin.listen({ port: 0, host: "127.0.0.1" });
const address = jellyfin.server.address();
const jellyfinUrl = `http://127.0.0.1:${typeof address === "object" && address ? address.port : 0}`;
after(() => jellyfin.close());

// --- Riff Racer Reborn server ---------------------------------------------

const TOKEN = "secret-token";
const app = await buildApp(
  loadConfig({ MUSIC_TOKEN: TOKEN, JELLYFIN_URL: jellyfinUrl, JELLYFIN_API_KEY: API_KEY, JELLYFIN_USER: "player" }),
);
const auth = { authorization: `Bearer ${TOKEN}` };
const list = async (path: string) => {
  const res = await app.inject({ url: `/music/list?path=${encodeURIComponent(path)}`, headers: auth });
  assert.equal(res.statusCode, 200, `${path}: ${res.body}`);
  return res.body.trimEnd().split("\n");
};

test("names are made valid on Windows", () => {
  assert.equal(sanitizeName('AC/DC: "Live"?', "folder"), "AC_DC_ _Live__");
  assert.equal(sanitizeName("CON", "folder"), "CON_");
  assert.equal(sanitizeName("Trailing dots...", "folder"), "Trailing dots");
  assert.equal(sanitizeName("x".repeat(300) + ".flac", "file").length, 100);
  assert.ok(sanitizeName("x".repeat(300) + ".flac", "file").endsWith(".flac"));
  const names = uniqueNames([
    { name: "Song.mp3", kind: "file", key: "a" },
    { name: "song.mp3", kind: "file", key: "b" },
    { name: "Folder", kind: "folder", key: "c" },
    { name: "folder", kind: "folder", key: "d" },
  ]).map((e) => e.name);
  assert.deepEqual(names, ["Song.mp3", "song (2).mp3", "Folder", "folder (2)"]);
});

test("music routes require the token", async () => {
  assert.equal((await app.inject({ url: "/music/list?path=" })).statusCode, 401);
  const wrong = await app.inject({ url: "/music/list?path=", headers: { authorization: "Bearer nope" } });
  assert.equal(wrong.statusCode, 401);
});

test("root lists one folder per source, then the Jellyfin folders", async () => {
  assert.deepEqual(await list(""), ["D\tJellyfin"]);
  assert.deepEqual(await list("Jellyfin"), ["D\tArtists", "D\tAlbums", "D\tPlaylists", "D\tRecently added"]);
});

test("artist and album folders, with track formats chosen for the game", async () => {
  assert.deepEqual(await list("Jellyfin/Artists"), ["D\tArtist A"]);
  assert.deepEqual(await list("Jellyfin/Artists/Artist A"), ["D\tAlbum_ One_ (2001)"]);
  assert.deepEqual(await list("jellyfin\\artists\\artist a\\album_ one_ (2001)"), [
    "F\t01 - Intro.flac\t1234",
    "F\t02 - Song.mp3\t400000",
    "F\t03 - Opus in ogg.mp3\t400000",
  ]);
  assert.deepEqual(await list("Jellyfin/Albums"), ["D\tArtist A - Album_ One_"]);
});

test("playlists keep audio items only", async () => {
  assert.deepEqual(await list("Jellyfin/Playlists"), ["D\tRoad trip"]);
  assert.deepEqual(await list("Jellyfin/Playlists/Road trip"), ["F\tArtist A - Intro.flac\t1234"]);
  assert.deepEqual(await list("Jellyfin/Recently added"), ["F\tArtist A - Intro.flac\t1234"]);
});

test("files are streamed as-is or transcoded", async () => {
  const direct = await app.inject({ url: `/music/file?path=${encodeURIComponent("Jellyfin/Playlists/Road trip/Artist A - Intro.flac")}`, headers: auth });
  assert.equal(direct.statusCode, 200);
  assert.equal(direct.body, "FLAC-DATA");
  assert.match(String(direct.headers["content-type"]), /audio\/flac/);

  const transcoded = await app.inject({ url: `/music/file?path=${encodeURIComponent("Jellyfin/Albums/Artist A - Album_ One_/02 - Song.mp3")}`, headers: auth });
  assert.equal(transcoded.statusCode, 200);
  assert.equal(transcoded.body, "MP3-DATA");
});

test("unknown paths return 404, other routes are unaffected", async () => {
  const res = await app.inject({ url: "/music/list?path=Jellyfin/Nope", headers: auth });
  assert.equal(res.statusCode, 404);
  const file = await app.inject({ url: "/music/file?path=Jellyfin/Artists", headers: auth });
  assert.equal(file.statusCode, 404);
  assert.equal((await app.inject({ url: "/classes/Version" })).statusCode, 200);
});

test("listings are cached", async () => {
  const before = requests.length;
  await list("Jellyfin/Artists/Artist A");
  assert.equal(requests.length, before);
});

test("music sources without MUSIC_TOKEN are refused at startup", async () => {
  await assert.rejects(
    buildApp(loadConfig({ JELLYFIN_URL: jellyfinUrl, JELLYFIN_API_KEY: API_KEY, JELLYFIN_USER: "player" })),
    /MUSIC_TOKEN/,
  );
  assert.throws(() => loadConfig({ JELLYFIN_URL: jellyfinUrl }), /must be set together/);
});

test("the music module is disabled without a source", async () => {
  const plain = await buildApp(loadConfig({}));
  assert.equal((await plain.inject({ url: "/music/list?path=" })).statusCode, 404);
});

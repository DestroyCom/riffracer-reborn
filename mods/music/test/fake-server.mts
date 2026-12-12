// Starts a fake Jellyfin server and a Riff Racer Reborn server wired to it,
// for the end-to-end test of the music mod (CI on Windows, or run-wine-test.sh).
// The mod uses both: the fake Jellyfin directly (user + password, like a player's own
// server) and the music shared by the Riff Racer Reborn server (API key).
//
// With FAKE_TOOLS_DIR set, port + 2 serves its files (/<folder>/<file>): the YouTube
// tools that the mod downloads from [youtube] tools_url.
//
// Usage: tsx fake-server.mts <port>   (prints "ready" when the servers listen)

import { mkdtempSync, readFileSync, statSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, normalize, sep } from "node:path";
import Fastify from "fastify";
import { buildApp } from "../../../server/src/app.js";
import { loadConfig } from "../../../server/src/config.js";

const port = Number(process.argv[2] ?? 5199);
const downloads: Record<string, number> = {};
let logins = 0;
const TOKENS = ["key", "user-token"]; // API key of the server, access token of the mod

const jellyfin = Fastify();
const track = (id: string, name: string, index: number, container: string, size: number) => ({
  Id: id,
  Name: name,
  Type: "Audio",
  IndexNumber: index,
  ParentIndexNumber: 1,
  Artists: ["Artist A"],
  MediaSources: [{ Container: container, Size: size, MediaStreams: [{ Type: "Audio", Codec: container }] }],
});
const tracks = [
  track("t1", "Intro", 1, "mp3", 13),
  track("t2", "Song", 2, "mp3", 4),
  track("t3", "Finale", 3, "flac", 9),
];
const bodies: Record<string, string> = { t1: "ID3-INTRO-MP3", t2: "SONG", t3: "FLAC-DATA" };

jellyfin.addHook("onRequest", async (req, reply) => {
  if (req.url.startsWith("/Users/AuthenticateByName") || req.url === "/downloads") return;
  const token = /Token="([^"]*)"/.exec(String(req.headers.authorization))?.[1] ?? "";
  if (!TOKENS.includes(token)) return reply.code(401).send();
});
jellyfin.post<{ Body: { Username?: string; Pw?: string } }>("/Users/AuthenticateByName", async (req, reply) => {
  // Like Jellyfin: user names are case-insensitive, passwords are not.
  if (req.body?.Username?.toLowerCase() !== "player" || req.body?.Pw !== "s3cret \"quoted\"") {
    return reply.code(401).send();
  }
  logins++;
  return { AccessToken: "user-token", User: { Id: "u1", Name: "player" } };
});
jellyfin.get("/Users", async () => [{ Id: "u1", Name: "player" }]);
jellyfin.get("/Artists/AlbumArtists", async () => ({ Items: [{ Id: "ar1", Name: "Artist A" }] }));
jellyfin.get<{ Querystring: Record<string, string> }>("/Items", async (req, reply) => {
  const q = req.query;
  if (q.UserId !== "u1") return { Items: [] };
  if (q.IncludeItemTypes === "MusicAlbum") {
    return {
      Items: [
        { Id: "al1", Name: "Album One", AlbumArtist: "Artist A" },
        { Id: "al2", Name: "Café: Live?", AlbumArtist: "Artist A" },
      ],
    };
  }
  if (q.IncludeItemTypes === "Playlist") return { Items: [] };
  if (q.ParentId === "al1" || q.SortBy === "DateCreated") return { Items: tracks };
  // Written by hand: \u escapes as some Jellyfin versions send them, Opus in Ogg (transcoded to MP3).
  if (q.ParentId === "al2") {
    return reply
      .type("application/json")
      .send(
        '{"Items":[{"Id":"t4","Name":"\\u00c9t\\u00e9 / Hiver","Type":"Audio","IndexNumber":1,"RunTimeTicks":100000000,' +
          '"MediaSources":[{"Container":"ogg","Size":5000,"MediaStreams":[{"Type":"Audio","Codec":"opus"}]}]}]}',
      );
  }
  return { Items: [] };
});
jellyfin.get<{ Params: { id: string }; Querystring: Record<string, string> }>("/Audio/:id/stream.mp3", async (req, reply) => {
  if (req.query.audioCodec !== "mp3") return reply.code(400).send();
  downloads[req.params.id] = (downloads[req.params.id] ?? 0) + 1;
  return reply.type("audio/mpeg").send(Buffer.from("MP3-TRANSCODED"));
});
jellyfin.get<{ Params: { id: string } }>("/Audio/:id/stream", async (req, reply) => {
  downloads[req.params.id] = (downloads[req.params.id] ?? 0) + 1;
  return reply.type("application/octet-stream").send(Buffer.from(bodies[req.params.id] ?? ""));
});
// Downloads per track (sorted keys) and number of password logins, checked by the CI.
jellyfin.get("/downloads", async () => ({
  downloads: Object.fromEntries(Object.entries(downloads).sort(([a], [b]) => a.localeCompare(b))),
  logins,
}));

await jellyfin.listen({ port: port + 1, host: "127.0.0.1" });

const app = await buildApp(
  loadConfig({
    DATA_DIR: mkdtempSync(join(tmpdir(), "riffracer-mod-test-")),
    MUSIC_TOKEN: "test-token",
    JELLYFIN_URL: `http://127.0.0.1:${port + 1}`,
    JELLYFIN_API_KEY: "key",
    JELLYFIN_USER: "player",
  }),
);
await app.listen({ port, host: "127.0.0.1" });

const toolsDir = process.env.FAKE_TOOLS_DIR;
if (toolsDir) {
  const tools = Fastify();
  tools.get("/*", async (req, reply) => {
    const file = normalize(join(toolsDir, decodeURIComponent(req.url.split("?")[0])));
    if (!file.startsWith(normalize(toolsDir) + sep)) return reply.code(404).send();
    try {
      if (!statSync(file).isFile()) return reply.code(404).send();
      return reply.type("application/octet-stream").send(readFileSync(file));
    } catch {
      return reply.code(404).send();
    }
  });
  await tools.listen({ port: port + 2, host: "127.0.0.1" });
}
console.log("ready");

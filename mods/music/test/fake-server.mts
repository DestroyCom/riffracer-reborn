// Starts a fake Jellyfin server and a Riff Racer Reborn server wired to it,
// for the Wine end-to-end test of the music mod (see run-wine-test.sh).
//
// Usage: tsx fake-server.mts <port>   (prints "ready" when both servers listen)

import Fastify from "fastify";
import { buildApp } from "../../../server/src/app.js";
import { loadConfig } from "../../../server/src/config.js";

const port = Number(process.argv[2] ?? 5199);
const downloads: Record<string, number> = {};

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

jellyfin.get("/Users", async () => [{ Id: "u1", Name: "player" }]);
jellyfin.get("/Artists/AlbumArtists", async () => ({ Items: [{ Id: "ar1", Name: "Artist A" }] }));
jellyfin.get<{ Querystring: Record<string, string> }>("/Items", async (req) => {
  const q = req.query;
  if (q.IncludeItemTypes === "MusicAlbum") return { Items: [{ Id: "al1", Name: "Album One", AlbumArtist: "Artist A" }] };
  if (q.IncludeItemTypes === "Playlist") return { Items: [] };
  if (q.ParentId === "al1" || q.SortBy === "DateCreated") return { Items: tracks };
  return { Items: [] };
});
jellyfin.get<{ Params: { id: string } }>("/Audio/:id/stream", async (req, reply) => {
  downloads[req.params.id] = (downloads[req.params.id] ?? 0) + 1;
  return reply.type("application/octet-stream").send(Buffer.from(bodies[req.params.id] ?? ""));
});
jellyfin.get("/downloads", async () => downloads);

await jellyfin.listen({ port: port + 1, host: "127.0.0.1" });

const app = await buildApp(
  loadConfig({
    MUSIC_TOKEN: "test-token",
    JELLYFIN_URL: `http://127.0.0.1:${port + 1}`,
    JELLYFIN_API_KEY: "key",
    JELLYFIN_USER: "player",
  }),
);
await app.listen({ port, host: "127.0.0.1" });
console.log("ready");

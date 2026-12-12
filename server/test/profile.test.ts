// Player profiles computed from in-memory objects shaped like the ones the game stores
// (ids and names are made up; the real data has one Profile_Steam per player).
import { test } from "node:test";
import assert from "node:assert/strict";
import type { ParseObject } from "../src/store.js";
import { buildProfile } from "../src/leaderboards/profile.js";
import { Leaderboards } from "../src/leaderboards/stats.js";

const SECRET = "test-secret";
const DEST = "283891650";
const OTHER = "283891651";

let n = 0;
const obj = (fields: Record<string, unknown>, at = "2026-12-01T10:00:00.000Z"): ParseObject =>
  ({ objectId: `obj${++n}`, createdAt: at, updatedAt: at, ...fields }) as ParseObject;
const track = (id: string, title: string, artist: string, genre: string, plays: number, uploader = DEST) =>
  ({ ...obj({ Title: title, Artist: artist, Genre: genre, Span: 224.4, Tempo: 129.9, Plays: plays, UploaderID: uploader, Uploader: "Dest" }), objectId: id });
const score = (song: string, owner: string, alias: string, value: number, finishes: number, at: string, mode = 0) =>
  obj({ SongID: song, Owner: owner, PlayerAlias: alias, Score: value, Finishes: finishes, Mode: mode }, at);
const profile = (fields: Record<string, unknown> = {}) =>
  obj({ SystemID: DEST, Username: "Dest", DriverLevel: 21.94676, FavouriteCar: 5, FavouriteSong: "Je suis un noob\nMokotz", FavouriteGenre: "dance", ...fields }, "2026-11-20T10:00:00.000Z");
const ghost = (song: string, car: string, pack: number, user = DEST, at = "2026-12-02T10:00:00.000Z") => obj({ user, song, car, pack }, at);

const tracks = [
  track("canalla", "Canalla", "Romeo Santos", "pop", 9),
  track("anti", "ANTIFRAGILE", "LE SSERAFIM", "dance", 4),
  track("boom", "BOOMPALA", "NewJeans", "dance", 2, OTHER),
];
const scores = [
  score("canalla", DEST, "Dest-old", 70000, 5, "2026-12-01T10:00:00.000Z"),
  score("canalla", DEST, "Dest", 90000, 6, "2026-12-03T10:00:00.000Z"),
  score("anti", DEST, "Dest", 50000, 2, "2026-12-02T10:00:00.000Z"),
  score("anti", OTHER, "Other", 60000, 1, "2026-12-02T11:00:00.000Z"),
  score("boom", DEST, "Dest", 1, 99, "2026-12-04T10:00:00.000Z", 1), // other game mode: ignored
];

function profileOf(owner: string, data: { profiles?: ParseObject[]; ghosts?: ParseObject[]; scores?: ParseObject[]; tracks?: ParseObject[] } = {}) {
  const t = data.tracks ?? tracks;
  const boards = new Leaderboards(t, data.scores ?? scores, SECRET);
  return buildProfile(boards, { profiles: data.profiles ?? [profile()], ghosts: data.ghosts ?? [ghost("canalla", "fab", 0)], tracks: t }, boards.playerId(owner));
}

test("full profile", () => {
  const p = profileOf(DEST)!;
  assert.match(p.player.id, /^[A-Za-z0-9_-]{12}$/);
  assert.equal(p.player.name, "Dest");
  assert.equal(p.player.firstRaceAt, "2026-11-20T10:00:00.000Z");
  assert.equal(p.player.lastRaceAt, "2026-12-03T10:00:00.000Z");
  assert.equal(p.profile?.level, 21);
  assert.equal(p.profile?.maxLevel, 40);
  assert.equal(p.profile?.xpToNext, 53_240);
  assert.deepEqual(p.highlights?.car, { name: "Photon", paint: { name: "Haze", colors: ["#0092CF", "#CF1400", "#CF3200"] } });
  // 6 races on the pop track, 2 on the dance one: the game's "dance" is not used.
  assert.equal(p.highlights?.genre, "pop");
  assert.deepEqual(p.highlights?.song, { title: "Je suis un noob", artist: "Mokotz", trackId: null });
  assert.deepEqual(p.stats, { firsts: 1, podiums: 2, tracksPlayed: 2, racesFinished: 8, tracksCreated: 2, createdTrackPlays: 13 });
  assert.deepEqual(p.records.map((r) => [r.trackId, r.score, r.players]), [["canalla", 90000, 1]]);
  assert.deepEqual(p.scores.map((s) => [s.trackId, s.rank, s.players, s.car?.paint?.name ?? null]), [
    ["canalla", 1, 1, "Haze"],
    ["anti", 2, 2, null],
  ]);
  assert.deepEqual(p.created.map((c) => [c.trackId, c.plays, c.duration, c.bpm, c.record?.score]), [
    ["canalla", 9, 224, 130, 90000],
    ["anti", 4, 224, 130, 60000],
  ]);
  assert.equal(p.created[1].record?.player, "Other");
  assert.ok(!JSON.stringify(p).includes("28389165"), "online ids must not appear");
});

test("song links to the server track", () => {
  const twin = track("canalla2", "Canalla", "Romeo Santos", "pop", 50, OTHER);
  const p = profileOf(DEST, { profiles: [profile({ FavouriteSong: " canalla\nromeo santos " })], tracks: [...tracks, twin] })!;
  assert.deepEqual(p.highlights?.song, { title: "canalla", artist: "romeo santos", trackId: "canalla2" });
});

test("profile without scores", () => {
  const p = profileOf(DEST, { scores: [], ghosts: [] })!;
  assert.equal(p.profile?.level, 21);
  assert.deepEqual(p.records, []);
  assert.deepEqual(p.scores, []);
  assert.equal(p.stats.racesFinished, 0);
  assert.equal(p.highlights?.genre, "dance");
  assert.equal(p.highlights?.car?.paint?.name, "Haze"); // no ghost: first paint
  assert.equal(p.player.lastRaceAt, null);
});

test("scores without profile", () => {
  const p = profileOf(DEST, { profiles: [] })!;
  assert.equal(p.profile, null);
  assert.equal(p.player.firstRaceAt, "2026-12-01T10:00:00.000Z");
  assert.equal(p.highlights?.car?.name, "Photon"); // from the ghosts
  assert.equal(p.highlights?.genre, "pop");
  assert.deepEqual(p.highlights?.song, { title: "Canalla", artist: "Romeo Santos", trackId: "canalla" });
});

test("player with nothing to highlight", () => {
  const p = profileOf(OTHER, { profiles: [], ghosts: [], tracks: tracks.map((t) => ({ ...t, Genre: "" })) })!;
  assert.equal(p.player.name, "Other");
  assert.equal(p.highlights?.car, null);
  assert.equal(p.highlights?.genre, null);
  assert.equal(p.highlights?.song?.trackId, "anti");
  const nobody = profileOf(OTHER, { profiles: [], ghosts: [], scores: [] })!; // uploader only
  assert.equal(nobody.player.name, "Dest");
  assert.equal(nobody.highlights, null);
  assert.equal(nobody.player.firstRaceAt, null);
});

test("invalid game values", () => {
  const p = profileOf(DEST, {
    profiles: [profile({ FavouriteCar: 15, DriverLevel: "x", FavouriteSong: 3 })],
    ghosts: [ghost("canalla", "dod", 0), ghost("anti", "fab", 42)],
  })!;
  assert.equal(p.profile, null);
  assert.equal(p.highlights?.car?.name, "Photon"); // FavouriteCar invalid: the ghost with a known car
  assert.equal(p.highlights?.car?.paint?.name, "Haze"); // pack 42 does not exist: first paint
  assert.equal(p.scores.find((s) => s.trackId === "canalla")?.car, null);
  assert.deepEqual(p.scores.find((s) => s.trackId === "anti")?.car, { name: "Photon", paint: null });
  assert.equal(profileOf(DEST, { profiles: [profile({ DriverLevel: 47 })] })?.profile?.xpToNext, null);
});

test("genre: the game's genre when no finished race decides", () => {
  const zero = [
    score("canalla", DEST, "Dest", 90000, 0, "2026-12-03T10:00:00.000Z"),
    score("anti", DEST, "Dest", 50000, 0, "2026-12-02T10:00:00.000Z"),
    score("boom", DEST, "Dest", 40000, 1, "2026-12-02T09:00:00.000Z"),
  ];
  assert.equal(profileOf(DEST, { scores: zero })?.highlights?.genre, "dance"); // boom: 1 race against 0
  const none = zero.slice(0, 2);
  assert.equal(profileOf(DEST, { scores: none, profiles: [profile({ FavouriteGenre: "rock" })] })?.highlights?.genre, "rock");
});

test("unknown id", () => {
  const boards = new Leaderboards(tracks, scores, SECRET);
  assert.equal(buildProfile(boards, { profiles: [], ghosts: [], tracks }, "nope"), undefined);
});

test("genre: scores without finishes do not count", () => {
  const extra = [
    track("pop1", "Pop 1", "A", "pop", 1),
    track("pop2", "Pop 2", "B", "pop", 1),
    track("rock", "Rock", "C", "rock", 1),
  ];
  const p = profileOf(DEST, {
    profiles: [],
    tracks: extra,
    scores: [
      score("pop1", DEST, "Dest", 10, 0, "2026-12-01T10:00:00.000Z"),
      score("pop2", DEST, "Dest", 10, 0, "2026-12-01T11:00:00.000Z"),
      score("rock", DEST, "Dest", 10, 1, "2026-12-01T12:00:00.000Z"),
    ],
  })!;
  assert.equal(p.highlights?.genre, "rock");
});

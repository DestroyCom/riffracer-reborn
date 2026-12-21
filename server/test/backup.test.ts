// Public backups on the Internet Archive: what is exported (account ids replaced, accounts
// left out), the archives uploaded, and the module configuration. Ids and names are made up;
// the ghost header has the shape of the files the game uploads.
import { test } from "node:test";
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, mkdirSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { gunzipSync } from "node:zlib";
import { buildApp } from "../src/app.js";
import { metadataHeaders, uploadFile } from "../src/backup/archive-org.js";
import { buildExport } from "../src/backup/export.js";
import { backupDue } from "../src/backup/index.js";
import { backupFolder, lastBackup, runBackup } from "../src/backup/run.js";
import { loadConfig } from "../src/config.js";
import { opaquePlayerId } from "../src/leaderboards/stats.js";
import { Store } from "../src/store.js";
import { testConfig } from "./helpers.js";

const SECRET = "test-secret";
const DEST = "283891650";
const OPAQUE = opaquePlayerId(SECRET, DEST);

/** Ghost file header: version, ?, float, then length-prefixed account id, score, song and car. */
function ghostFile(user: string, song: string): Buffer {
  const str = (s: string) => {
    const b = Buffer.alloc(4 + s.length);
    b.writeUInt32LE(s.length);
    b.write(s, 4, "ascii");
    return b;
  };
  const head = Buffer.alloc(12);
  head.writeUInt32LE(18, 0);
  head.writeUInt32LE(5, 4);
  head.writeFloatLE(187.4, 8);
  const score = Buffer.alloc(4);
  score.writeFloatLE(99584, 0);
  return Buffer.concat([head, str(user), score, str(song), str("fab"), Buffer.from([1, 2, 3, 4, 5, 6, 7, 8])]);
}

function setup() {
  const dir = mkdtempSync(join(tmpdir(), "riffracer-backup-"));
  const filesDir = join(dir, "files");
  mkdirSync(filesDir);
  const store = new Store(":memory:");
  store.setMeta("players.secret", SECRET);
  store.insert("_User", { username: "FOJBQMENQSWC", _hashed_password: "salt:hash", _sessions: ["r:token"] });
  store.insert("Configuration", { TrackConversionCost: 300 });
  const track = store.insert("Track", { Title: "Canalla", Artist: "Romeo Santos", UploaderID: DEST, Uploader: "Dest", _private: 1 });
  store.insert("Score", { SongID: track.objectId, Owner: DEST, PlayerAlias: "Dest", Score: 99584, Mode: 0 });
  store.insert("Profile_Steam", { SystemID: DEST, Username: "Dest", DriverLevel: 22.5 });
  store.insert("ghost_v18", { user: DEST, userName: "Dest", song: track.objectId, car: "fab", pack: 0 });
  const stored = `wxAXjg4cYk_${track.objectId}-${DEST}.ghost`;
  writeFileSync(join(filesDir, stored), ghostFile(DEST, track.objectId));
  store.insert("FileData", {
    name: `${track.objectId}-${DEST}.ghost`,
    username: "FOJBQMENQSWC",
    data: { __type: "File", name: stored, url: `http://example.test/files/data/${stored}` },
  });
  store.insert("FileData", { name: "lost.bin", username: "x", data: { __type: "File", name: "missing_lost.bin", url: "" } });
  return { store, filesDir, track, stored };
}

test("the export leaves accounts out and replaces account ids everywhere", () => {
  const { store, filesDir, track } = setup();
  const exp = buildExport({ store, filesDir, secret: SECRET, filesArchive: "2026-12-20_0400/files.tar.gz", published: {} });
  const json = JSON.stringify(exp.database);
  assert.ok(!json.includes(DEST), "no account id");
  for (const secret of ["FOJBQMENQSWC", "salt:hash", "r:token", "example.test", "_private", "TrackConversionCost"]) {
    assert.ok(!json.includes(secret), `no ${secret}`);
  }
  const classes = exp.database.classes as Record<string, Record<string, unknown>[]>;
  assert.deepEqual(Object.keys(classes), ["Track", "Score", "Profile_Steam", "ghost_v18", "FileData"]);
  assert.equal(classes.Track[0].UploaderID, OPAQUE);
  assert.equal(classes.Track[0].Uploader, "Dest", "player names stay public");
  assert.equal(classes.Score[0].Owner, OPAQUE);
  assert.equal(classes.Score[0].PlayerAlias, "Dest");
  assert.equal(classes.Profile_Steam[0].SystemID, OPAQUE);
  assert.equal(classes.ghost_v18[0].user, OPAQUE);
  const ghostName = `wxAXjg4cYk_${track.objectId}-${OPAQUE}.ghost`;
  assert.deepEqual(classes.FileData[0].data, { __type: "File", name: ghostName, archive: "2026-12-20_0400/files.tar.gz" });
  assert.equal(classes.FileData[0].name, `${track.objectId}-${OPAQUE}.ghost`);
  assert.deepEqual(classes.FileData[1].data, { __type: "File", name: "missing_lost.bin", archive: null }, "missing file: no archive");

  assert.equal(exp.files.length, 1);
  assert.equal(exp.files[0].name, ghostName);
  assert.deepEqual(exp.files[0].data, ghostFile(OPAQUE, track.objectId), "id in the ghost header replaced, rest untouched");
});

test("files published by an earlier backup are not exported again", () => {
  const { store, filesDir, track } = setup();
  const ghostName = `wxAXjg4cYk_${track.objectId}-${OPAQUE}.ghost`;
  const exp = buildExport({ store, filesDir, secret: SECRET, filesArchive: "new/files.tar.gz", published: { [ghostName]: "old/files.tar.gz" } });
  assert.equal(exp.files.length, 0);
  const classes = exp.database.classes as Record<string, Record<string, { archive?: string }>[]>;
  assert.equal(classes.FileData[0].data.archive, "old/files.tar.gz");
});

function fakeArchive() {
  const uploads: { url: string; headers: Record<string, string>; body: Buffer }[] = [];
  const fetch = (async (url: string, init: RequestInit) => {
    uploads.push({ url, headers: init.headers as Record<string, string>, body: Buffer.from(init.body as Uint8Array) });
    return new Response("", { status: 200 });
  }) as typeof globalThis.fetch;
  return { uploads, fetch };
}
const IA = { accessKey: "ak", secretKey: "sk", item: "riffracer-test-item" };

test("a backup uploads the new files then the database, and remembers them", async () => {
  const { store, filesDir, track } = setup();
  const { uploads, fetch } = fakeArchive();
  const now = new Date("2026-12-20T04:00:00Z");
  const last = await runBackup(store, filesDir, IA, { now, fetch });
  assert.deepEqual(last, { at: now.toISOString(), folder: "2026-12-20_0400", files: 1 });
  assert.deepEqual(lastBackup(store), last);
  assert.deepEqual(
    uploads.map((u) => u.url),
    [
      "https://s3.us.archive.org/riffracer-test-item/2026-12-20_0400/files.tar.gz",
      "https://s3.us.archive.org/riffracer-test-item/2026-12-20_0400/database.json.gz",
    ],
  );
  const h = uploads[0].headers;
  assert.equal(h.authorization, "LOW ak:sk");
  assert.equal(h["x-archive-auto-make-bucket"], "1");
  assert.equal(h["x-archive-meta01-mediatype"], "data");
  assert.equal(h["x-archive-meta01-licenseurl"], "https://creativecommons.org/publicdomain/zero/1.0/");

  // The archive opens with the system tar and holds the anonymized ghost.
  const dir = mkdtempSync(join(tmpdir(), "riffracer-tar-"));
  writeFileSync(join(dir, "files.tar.gz"), uploads[0].body);
  const listing = execFileSync("tar", ["-tzf", join(dir, "files.tar.gz")], { encoding: "utf8" }).trim();
  assert.equal(listing, `wxAXjg4cYk_${track.objectId}-${OPAQUE}.ghost`);
  execFileSync("tar", ["-xzf", join(dir, "files.tar.gz"), "-C", dir]);
  const database = JSON.parse(gunzipSync(uploads[1].body).toString("utf8"));
  assert.equal(database.license.id, "CC0-1.0");
  assert.equal(database.classes.Score[0].Owner, OPAQUE);

  // Next week: nothing new, only the database is uploaded.
  uploads.length = 0;
  const next = await runBackup(store, filesDir, IA, { now: new Date("2026-12-27T04:00:00Z"), fetch });
  assert.equal(next.files, 0);
  assert.deepEqual(uploads.map((u) => u.url), ["https://s3.us.archive.org/riffracer-test-item/2026-12-27_0400/database.json.gz"]);
  const again = JSON.parse(gunzipSync(uploads[0].body).toString("utf8"));
  assert.equal(again.classes.FileData[0].data.archive, "2026-12-20_0400/files.tar.gz");
});

test("a failed upload publishes nothing and records nothing", async () => {
  const { store, filesDir } = setup();
  const fetch = (async () => new Response("denied", { status: 403 })) as unknown as typeof globalThis.fetch;
  await assert.rejects(runBackup(store, filesDir, IA, { fetch }), /HTTP 403 denied/);
  assert.equal(lastBackup(store), null);
  assert.equal(store.getMeta("backup.published"), undefined);
});

test("uploads are retried when archive.org asks to slow down", async () => {
  let calls = 0;
  const waits: number[] = [];
  const fetch = (async () => new Response("", { status: ++calls < 3 ? 503 : 200 })) as unknown as typeof globalThis.fetch;
  await uploadFile(IA, "a/b.json", Buffer.from("{}"), { fetch, sleep: async (ms) => void waits.push(ms) });
  assert.equal(calls, 3);
  assert.deepEqual(waits, [30_000, 60_000]);
});

test("metadata headers: numbered values, underscores, non-ASCII values", () => {
  assert.deepEqual(metadataHeaders({ subject: ["a", "b"], external_id: "x", title: "Café" }), {
    "x-archive-meta01-subject": "a",
    "x-archive-meta02-subject": "b",
    "x-archive-meta01-external--id": "x",
    "x-archive-meta01-title": "uri(Caf%C3%A9)",
  });
});

test("backups are due at the backup hour, once per interval", () => {
  const at = (iso: string) => new Date(iso);
  const local = (day: number, hour: number, minute = 5) => new Date(2026, 11, day, hour, minute);
  assert.equal(backupDue(local(20, 4), undefined, 7, 4), true, "first backup at the first backup hour");
  assert.equal(backupDue(local(20, 5), undefined, 7, 4), false);
  assert.equal(backupDue(local(26, 4), local(20, 4), 7, 4), false, "6 days later");
  assert.equal(backupDue(local(27, 4), local(20, 4), 7, 4), true, "7 days later");
  assert.equal(backupDue(local(27, 4), local(20, 4, 55), 7, 4), true, "a slower previous run does not push it a day later");
  assert.equal(backupFolder(at("2026-12-20T04:07:30Z")), "2026-12-20_0407");
});

test("configuration: both keys or none, default item", () => {
  assert.equal(loadConfig({}).backup.archiveOrg, undefined);
  assert.throws(() => loadConfig({ IA_ACCESS_KEY: "a" }), /together/);
  const config = loadConfig({ IA_ACCESS_KEY: "a", IA_SECRET_KEY: "b", BACKUP_HOUR: "0" });
  assert.deepEqual(config.backup, { archiveOrg: { accessKey: "a", secretKey: "b", item: "riffracer-reborn-database", collection: undefined }, intervalDays: 7, hour: 0 });
});

test("GET /api/backup tells the website where the backups are", async () => {
  const off = await buildApp(testConfig());
  assert.deepEqual((await off.inject({ url: "/api/backup" })).json(), { enabled: false, item: null, url: null, last: null });
  await off.close();
  const on = await buildApp(testConfig({ IA_ACCESS_KEY: "a", IA_SECRET_KEY: "b", IA_ITEM: "my-item" }));
  const body = (await on.inject({ url: "/api/backup" })).json();
  assert.deepEqual(body, { enabled: true, item: "my-item", url: "https://archive.org/details/my-item", last: null });
  assert.ok(!JSON.stringify(body).includes("\"b\""), "keys never sent");
  await on.close();
});

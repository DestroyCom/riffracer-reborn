import { test } from "node:test";
import assert from "node:assert/strict";
import { buildApp } from "../src/app.js";
import { loadConfig } from "../src/config.js";

const config = loadConfig({ NEWS_TITLE: "Title", NEWS_MESSAGE: "Message", PLAYER_NAME: "Player" });
const app = await buildApp(config);

test("Configuration returns the track conversion cost", async () => {
  const res = await app.inject({ method: "GET", url: "/classes/Configuration" });
  assert.equal(res.statusCode, 200);
  assert.equal(res.json().results[0].TrackConversionCost, 300);
});

test("Parse query parameters (where, limit...) are ignored", async () => {
  const res = await app.inject({ method: "GET", url: '/classes/Version?where={"a":1}&limit=1' });
  assert.equal(res.json().results[0].Ver, 100);
});

test("News uses the default text for every language", async () => {
  const res = await app.inject({ method: "GET", url: "/classes/News" });
  const news = res.json().results[0];
  for (const lang of ["en", "fr", "de"]) {
    assert.equal(news[lang], "Message");
    assert.equal(news[`${lang}Title`], "Title");
  }
});

test("News defaults: English and French texts, English for the other languages", async () => {
  const defaults = await buildApp(loadConfig({}));
  const news = (await defaults.inject({ method: "GET", url: "/classes/News" })).json().results[0];
  assert.equal(news.enTitle, "Community server");
  assert.equal(news.frTitle, "Serveur communautaire");
  assert.equal(news.deTitle, "Community server");
  assert.equal(news.en.split("\n").length, 3);
  assert.match(news.fr, /^Connecte a un serveur/);
  assert.equal(news.ru, news.en);
  for (const value of Object.values(news)) {
    if (typeof value === "string") assert.match(value, /^[\x20-\x7e\n]*$/, "ASCII only");
  }
});

test("News uses per-language overrides when set", async () => {
  const localized = await buildApp(
    loadConfig({ NEWS_MESSAGE: "Connected", NEWS_MESSAGE_FR: "Connecte", NEWS_TITLE_DE: "Titel" }),
  );
  const news = (await localized.inject({ method: "GET", url: "/classes/News" })).json().results[0];
  assert.equal(news.en, "Connected");
  assert.equal(news.fr, "Connecte");
  assert.equal(news.deTitle, "Titel");
  assert.equal(news.enTitle, "Community server");
});

test("Profile_Steam uses the configured player name", async () => {
  const res = await app.inject({ method: "GET", url: "/classes/Profile_Steam" });
  assert.equal(res.json().results[0].Username, "Player");
});

test("an unknown class returns an empty list", async () => {
  const res = await app.inject({ method: "GET", url: "/classes/Leaderboard" });
  assert.deepEqual(res.json(), { results: [] });
});

test("POST and PUT return a 10-letter objectId whatever the body", async () => {
  for (const [method, headers, payload] of [
    ["POST", { "content-type": "application/json" }, '{"Score":12}'],
    ["PUT", { "content-type": "application/json" }, ""],
    ["POST", { "content-type": "text/plain" }, "anything"],
  ] as const) {
    const res = await app.inject({ method, url: "/classes/Score", headers, payload });
    assert.equal(res.statusCode, 200, `${method} ${headers["content-type"]}`);
    assert.match(res.json().objectId, /^[a-z]{10}$/);
  }
});

test("events and files answer like riffapi-local", async () => {
  assert.deepEqual((await app.inject({ method: "POST", url: "/events/AppOpened" })).json(), {});
  const file = await app.inject({ method: "POST", url: "/files/track.bin", payload: "data" });
  assert.equal(file.json().name, "file.bin");
});

test("unknown route: 404", async () => {
  const res = await app.inject({ method: "GET", url: "/unknown" });
  assert.equal(res.statusCode, 404);
});

test("the connection page is served with the configured address, escaped", async () => {
  const withUrl = await buildApp(loadConfig({ PUBLIC_URL: "http://riff.example.com</script>" }));
  const res = await withUrl.inject({ method: "GET", url: "/connect" });
  assert.equal(res.statusCode, 200);
  assert.match(res.headers["content-type"] as string, /text\/html/);
  assert.ok(res.body.includes('const configuredUrl = "http://riff.example.com\\u003c/script>"'));
  assert.ok(!res.body.includes("/*PUBLIC_URL*/"));
});

test("the project page and its assets are served", async () => {
  for (const [url, type] of [
    ["/", /text\/html/],
    ["/style.css", /text\/css/],
    ["/i18n.js", /javascript/],
  ] as const) {
    const res = await app.inject({ method: "GET", url });
    assert.equal(res.statusCode, 200, url);
    assert.match(res.headers["content-type"] as string, type, url);
  }
});

test("the patch module is served to the browser", async () => {
  const res = await app.inject({ method: "GET", url: "/patch-dll.js" });
  assert.equal(res.statusCode, 200);
  assert.match(res.headers["content-type"] as string, /javascript/);
  assert.ok(res.body.includes("export function patchDll"));
});

test("a disabled module is not loaded", async () => {
  const custom = await buildApp(config, {
    modules: [
      { name: "on", register: (a) => void a.get("/on", async () => "ok") },
      { name: "off", enabled: () => false, register: (a) => void a.get("/off", async () => "ok") },
    ],
  });
  assert.equal((await custom.inject({ url: "/on" })).statusCode, 200);
  assert.equal((await custom.inject({ url: "/off" })).statusCode, 404);
});

test("pages reference versioned assets and are not cached; assets are cached", async () => {
  for (const url of ["/", "/connect"]) {
    const page = await app.inject({ method: "GET", url });
    assert.equal(page.headers["cache-control"], "no-cache", url);
    assert.ok(!page.body.includes('"/style.css"'), `${url}: unversioned style.css`);
    assert.ok(!page.body.includes('"/i18n.js"'), `${url}: unversioned i18n.js`);
    const css = page.body.match(/"\/style\.css\?v=([0-9a-f]{12})"/);
    assert.ok(css, `${url}: versioned style.css`);
    const asset = await app.inject({ method: "GET", url: `/style.css?v=${css[1]}` });
    assert.equal(asset.statusCode, 200);
    assert.match(String(asset.headers["cache-control"]), /immutable/);
  }
  const connect = await app.inject({ method: "GET", url: "/connect" });
  assert.match(connect.body, /from "\/patch-dll\.js\?v=[0-9a-f]{12}"/);
  assert.match(connect.body, /from "\/i18n\.js\?v=[0-9a-f]{12}"/);
});

test("the mods page receives the server information", async () => {
  const withMusic = await buildApp(
    loadConfig({
      PUBLIC_URL: "http://riff.example.com",
      MUSIC_TOKEN: "t",
      JELLYFIN_URL: "http://jellyfin:8096",
      JELLYFIN_API_KEY: "k",
      JELLYFIN_USER: "u",
    }),
  );
  const res = await withMusic.inject({ method: "GET", url: "/mods" });
  assert.equal(res.statusCode, 200);
  assert.equal(res.headers["cache-control"], "no-cache");
  const info = JSON.parse(res.body.match(/const SERVER = (\{.*?\}) \?\?/)![1]);
  assert.equal(info.publicUrl, "http://riff.example.com");
  assert.deepEqual(info.musicSources, ["Jellyfin"]);
  assert.equal(typeof info.modAvailable, "boolean");
  assert.ok(!res.body.includes("/*SERVER_INFO*/"));

  const plain = await (await buildApp(loadConfig({}))).inject({ method: "GET", url: "/mods" });
  const plainInfo = JSON.parse(plain.body.match(/const SERVER = (\{.*?\}) \?\?/)![1]);
  assert.deepEqual(plainInfo.musicSources, []);
});

test("the music mod archive is served when present", async () => {
  const { mkdirSync, writeFileSync, rmSync, existsSync } = await import("node:fs");
  const dir = new URL("../downloads/", import.meta.url);
  const file = new URL("riffracer-reborn-music-mod.zip", dir);
  const existed = existsSync(file);
  if (!existed) {
    mkdirSync(dir, { recursive: true });
    writeFileSync(file, "PK-test");
  }
  try {
    const withArchive = await buildApp(loadConfig({}));
    const page = await withArchive.inject({ method: "GET", url: "/mods" });
    assert.match(page.body, /"modAvailable":true/);
    const zip = await withArchive.inject({ method: "GET", url: "/downloads/riffracer-reborn-music-mod.zip" });
    assert.equal(zip.statusCode, 200);
    assert.equal(zip.headers["content-type"], "application/zip");
    assert.match(String(zip.headers["content-disposition"]), /attachment/);
  } finally {
    if (!existed) rmSync(dir, { recursive: true, force: true });
  }
  const without = await buildApp(loadConfig({}));
  assert.equal((await without.inject({ url: "/downloads/riffracer-reborn-music-mod.zip" })).statusCode, 404);
});

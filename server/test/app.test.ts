import { test } from "node:test";
import assert from "node:assert/strict";
import { buildApp } from "../src/app.js";
import { testConfig } from "./helpers.js";

const config = testConfig({ NEWS_TITLE: "Title", NEWS_MESSAGE: "Message" });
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
  const defaults = await buildApp(testConfig({}));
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
    testConfig({ NEWS_MESSAGE: "Connected", NEWS_MESSAGE_FR: "Connecte", NEWS_TITLE_DE: "Titel" }),
  );
  const news = (await localized.inject({ method: "GET", url: "/classes/News" })).json().results[0];
  assert.equal(news.en, "Connected");
  assert.equal(news.fr, "Connecte");
  assert.equal(news.deTitle, "Titel");
  assert.equal(news.enTitle, "Community server");
});

test("unknown route: 404", async () => {
  const res = await app.inject({ method: "GET", url: "/unknown" });
  assert.equal(res.statusCode, 404);
});

test("the connection page is served with the configured address, escaped", async () => {
  const withUrl = await buildApp(testConfig({ PUBLIC_URL: "http://riff.example.com</script>" }));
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

test("every page shows the official logo and favicon, served as SVG", async () => {
  const files = ["logo-dark", "logo-light", "monogram-dark"].map((f) => `/brand/riff-racer-reborn-${f}.svg`);
  for (const url of ["/", "/connect", "/mods", "/tracks", "/leaderboards", "/ideas", "/players/abc123def456"]) {
    const page = await app.inject({ method: "GET", url });
    for (const file of files) {
      const ref = page.body.match(new RegExp(`"(${file.replace(/[.]/g, "\\.")}\\?v=[0-9a-f]{12})"`));
      assert.ok(ref, `${url}: versioned ${file}`);
      const res = await app.inject({ method: "GET", url: ref[1] });
      assert.equal(res.statusCode, 200, file);
      assert.match(res.headers["content-type"] as string, /image\/svg\+xml/, file);
    }
    assert.ok(page.body.includes('alt="Riff Racer Reborn"'), `${url}: logo alt text`);
  }
});

test("every page carries link preview tags with absolute URLs", async () => {
  for (const url of ["/", "/connect", "/mods", "/tracks", "/leaderboards", "/ideas", "/players/abc123def456"]) {
    const page = await app.inject({ method: "GET", url, headers: { host: "riff.example.com" } });
    const title = page.body.match(/<title>([^<]*)<\/title>/)?.[1];
    assert.ok(page.body.includes(`<meta property="og:title" content="${title}">`), `${url}: og:title`);
    assert.ok(page.body.includes(`<meta property="og:url" content="http://riff.example.com${url}">`), `${url}: og:url`);
    const image = page.body.match(/<meta property="og:image" content="([^"]+)">/)?.[1] ?? "";
    assert.match(image, /^http:\/\/riff\.example\.com\/brand\/riff-racer-reborn-og\.png\?v=[0-9a-f]{12}$/, url);
    assert.ok(page.body.includes('<meta name="twitter:card" content="summary_large_image">'), `${url}: twitter:card`);
    const png = await app.inject({ method: "GET", url: new URL(image).pathname + new URL(image).search });
    assert.equal(png.statusCode, 200);
    assert.equal(png.headers["content-type"], "image/png");
    assert.deepEqual([...png.rawPayload.subarray(1, 4)], [...Buffer.from("PNG")], "PNG bytes unchanged");
    assert.equal(png.rawPayload.readUInt32BE(16), 1200);
    assert.equal(png.rawPayload.readUInt32BE(20), 630);
  }
});

test("link preview URLs: PUBLIC_URL first, then the forwarded address, never an odd host", async () => {
  const withUrl = await buildApp(testConfig({ PUBLIC_URL: "https://riff.example.org/sub/" }));
  const page = await withUrl.inject({ method: "GET", url: "/tracks", headers: { host: "other.example" } });
  assert.ok(page.body.includes('<meta property="og:url" content="https://riff.example.org/tracks">'));

  const proxied = await app.inject({
    method: "GET",
    url: "/",
    headers: { host: "127.0.0.1:5144", "x-forwarded-proto": "https", "x-forwarded-host": "riff.example.net" },
  });
  assert.ok(proxied.body.includes('<meta property="og:url" content="https://riff.example.net/">'));

  const odd = await app.inject({ method: "GET", url: "/", headers: { host: 'evil"><script>' } });
  assert.ok(!odd.body.includes("<script>x"));
  assert.ok(!odd.body.includes("evil"));
  assert.ok(!odd.body.includes('property="og:url"'));
  assert.match(odd.body, /<meta property="og:image" content="\/brand\//);
});

test("the web app manifest lists the versioned app icons", async () => {
  const page = await app.inject({ method: "GET", url: "/" });
  const ref = page.body.match(/<link rel="manifest" href="(\/site\.webmanifest\?v=[0-9a-f]{12})">/)?.[1];
  assert.ok(ref, "versioned manifest");
  const res = await app.inject({ method: "GET", url: ref });
  assert.match(res.headers["content-type"] as string, /application\/manifest\+json/);
  const manifest = JSON.parse(res.body) as { icons: { src: string }[] };
  for (const icon of manifest.icons) {
    assert.match(icon.src, /^\/brand\/riff-racer-reborn-app-icon.*\?v=[0-9a-f]{12}$/);
    assert.equal((await app.inject({ method: "GET", url: icon.src })).statusCode, 200, icon.src);
  }
  const touch = page.body.match(/<link rel="apple-touch-icon" href="([^"]+)">/)?.[1] ?? "";
  assert.equal((await app.inject({ method: "GET", url: touch })).headers["content-type"], "image/png");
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
  for (const url of ["/", "/connect", "/mods", "/tracks", "/leaderboards", "/ideas", "/players/abc123def456"]) {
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
  assert.equal((await app.inject({ method: "GET", url: "/players/" })).statusCode, 404);
  const players = await app.inject({ method: "GET", url: "/players/abc123def456" });
  assert.match(players.headers["content-type"] ?? "", /text\/html/);
  assert.match(players.body, /from "\/i18n\.js\?v=[0-9a-f]{12}"/);
  const connect = await app.inject({ method: "GET", url: "/connect" });
  assert.match(connect.body, /from "\/patch-dll\.js\?v=[0-9a-f]{12}"/);
  assert.match(connect.body, /from "\/i18n\.js\?v=[0-9a-f]{12}"/);
});

test("the mods page receives the server information", async () => {
  const withMusic = await buildApp(
    testConfig({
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

  const plain = await (await buildApp(testConfig({}))).inject({ method: "GET", url: "/mods" });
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
    const withArchive = await buildApp(testConfig({}));
    const page = await withArchive.inject({ method: "GET", url: "/mods" });
    assert.match(page.body, /"modAvailable":true/);
    const zip = await withArchive.inject({ method: "GET", url: "/downloads/riffracer-reborn-music-mod.zip" });
    assert.equal(zip.statusCode, 200);
    assert.equal(zip.headers["content-type"], "application/zip");
    assert.match(String(zip.headers["content-disposition"]), /attachment/);
  } finally {
    if (!existed) rmSync(dir, { recursive: true, force: true });
  }
  const without = await buildApp(testConfig({}));
  assert.equal((await without.inject({ url: "/downloads/riffracer-reborn-music-mod.zip" })).statusCode, 404);
});

test("the ideas page sends ideas and bugs to GitHub, and every page links to it", async () => {
  const ideas = await app.inject({ method: "GET", url: "/ideas" });
  assert.equal(ideas.statusCode, 200);
  assert.ok(ideas.body.includes("/discussions/new?category=ideas"));
  assert.ok(ideas.body.includes("/issues/new?template=bug_report.yml"));
  for (const url of ["/", "/connect", "/mods", "/tracks", "/leaderboards", "/ideas", "/players/abc123def456"]) {
    const page = await app.inject({ method: "GET", url });
    assert.ok(page.body.includes('href="/ideas"'), url);
  }
});

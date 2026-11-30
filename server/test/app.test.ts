import { test } from "node:test";
import assert from "node:assert/strict";
import { buildApp } from "../src/app.js";
import { loadConfig } from "../src/config.js";

const config = loadConfig({ NEWS_TITLE: "Titre", NEWS_MESSAGE: "Message", PLAYER_NAME: "Joueur" });
const app = await buildApp(config);

test("Configuration renvoie le coût de conversion", async () => {
  const res = await app.inject({ method: "GET", url: "/classes/Configuration" });
  assert.equal(res.statusCode, 200);
  assert.equal(res.json().results[0].TrackConversionCost, 300);
});

test("les paramètres de requête Parse (where, limit...) sont ignorés", async () => {
  const res = await app.inject({ method: "GET", url: '/classes/Version?where={"a":1}&limit=1' });
  assert.equal(res.json().results[0].Ver, 100);
});

test("News contient le message en français", async () => {
  const res = await app.inject({ method: "GET", url: "/classes/News" });
  const news = res.json().results[0];
  assert.equal(news.fr, "Message");
  assert.equal(news.frTitle, "Titre");
});

test("Profile_Steam utilise le nom configuré", async () => {
  const res = await app.inject({ method: "GET", url: "/classes/Profile_Steam" });
  assert.equal(res.json().results[0].Username, "Joueur");
});

test("une classe inconnue renvoie une liste vide", async () => {
  const res = await app.inject({ method: "GET", url: "/classes/Leaderboard" });
  assert.deepEqual(res.json(), { results: [] });
});

test("POST et PUT renvoient un objectId de 10 lettres, quel que soit le corps", async () => {
  for (const [method, headers, payload] of [
    ["POST", { "content-type": "application/json" }, '{"Score":12}'],
    ["PUT", { "content-type": "application/json" }, ""],
    ["POST", { "content-type": "text/plain" }, "n'importe quoi"],
  ] as const) {
    const res = await app.inject({ method, url: "/classes/Score", headers, payload });
    assert.equal(res.statusCode, 200, `${method} ${headers["content-type"]}`);
    assert.match(res.json().objectId, /^[a-z]{10}$/);
  }
});

test("events et files répondent comme riffapi-local", async () => {
  assert.deepEqual((await app.inject({ method: "POST", url: "/events/AppOpened" })).json(), {});
  const file = await app.inject({ method: "POST", url: "/files/track.bin", payload: "data" });
  assert.equal(file.json().name, "file.bin");
});

test("route inconnue : 404", async () => {
  const res = await app.inject({ method: "GET", url: "/inconnu" });
  assert.equal(res.statusCode, 404);
});

test("la page web est servie avec l'adresse configurée, échappée", async () => {
  const withUrl = await buildApp(loadConfig({ PUBLIC_URL: "http://riff.example.com</script>" }));
  const res = await withUrl.inject({ method: "GET", url: "/" });
  assert.equal(res.statusCode, 200);
  assert.match(res.headers["content-type"] as string, /text\/html/);
  assert.ok(res.body.includes('const configuredUrl = "http://riff.example.com\\u003c/script>"'));
  assert.ok(!res.body.includes("/*PUBLIC_URL*/"));
});

test("le module de patch est servi au navigateur", async () => {
  const res = await app.inject({ method: "GET", url: "/patch-dll.js" });
  assert.equal(res.statusCode, 200);
  assert.match(res.headers["content-type"] as string, /javascript/);
  assert.ok(res.body.includes("export function patchDll"));
});

test("un module désactivé n'est pas chargé", async () => {
  const custom = await buildApp(config, {
    modules: [
      { name: "actif", register: (a) => void a.get("/actif", async () => "ok") },
      { name: "inactif", enabled: () => false, register: (a) => void a.get("/inactif", async () => "ok") },
    ],
  });
  assert.equal((await custom.inject({ url: "/actif" })).statusCode, 200);
  assert.equal((await custom.inject({ url: "/inactif" })).statusCode, 404);
});

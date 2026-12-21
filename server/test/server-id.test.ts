// Stable server identity, read by ReRiff (github.com/Aftonstjarna/ReRiff) clients:
// its launcher keys its song cache by Version.ServerID, its client logs the
// X-ReRiff-Server-ID header. The identity must survive restarts.
import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { buildApp } from "../src/app.js";
import { testConfig } from "./helpers.js";

const UUID = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/;

test("Version carries a ServerID, also sent as the X-ReRiff-Server-ID header", async () => {
  const app = await buildApp(testConfig());
  const res = await app.inject({ url: "/classes/Version" });
  assert.equal(res.statusCode, 200);
  const version = res.json().results[0];
  assert.equal(version.Ver, 100);
  assert.match(version.ServerID, UUID);
  assert.equal(res.headers["x-reriff-server-id"], version.ServerID);
  assert.equal((await app.inject({ url: "/health" })).headers["x-reriff-server-id"], version.ServerID);
  await app.close();
});

test("the identity is kept in DATA_DIR across restarts", async () => {
  const config = testConfig();
  const first = await buildApp(config);
  const id = (await first.inject({ url: "/classes/Version" })).json().results[0].ServerID;
  await first.close();
  assert.equal(readFileSync(join(config.parse.dataDir, "server-id"), "utf8").trim(), id);
  const second = await buildApp(config);
  assert.equal((await second.inject({ url: "/classes/Version" })).json().results[0].ServerID, id);
  await second.close();
});

test("an existing identity is reused, an invalid one stops the server", async () => {
  const config = testConfig();
  writeFileSync(join(config.parse.dataDir, "server-id"), "1b4e28ba-2fa1-41d2-883f-0016d3cca427\n");
  const app = await buildApp(config);
  assert.equal((await app.inject({ url: "/classes/Version" })).json().results[0].ServerID, "1b4e28ba-2fa1-41d2-883f-0016d3cca427");
  await app.close();
  writeFileSync(join(config.parse.dataDir, "server-id"), "not-a-uuid");
  await assert.rejects(buildApp(config), /server-id/);
});

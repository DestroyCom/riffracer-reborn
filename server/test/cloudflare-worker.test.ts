import { test, afterEach } from "node:test";
import assert from "node:assert/strict";
import worker from "../../deploy/cloudflare-worker/src/index.mjs";

const realFetch = globalThis.fetch;
afterEach(() => {
  globalThis.fetch = realFetch;
});

function captureFetch(): Request[] {
  const calls: Request[] = [];
  globalThis.fetch = (async (input: Request) => {
    calls.push(input);
    return new Response("origin");
  }) as typeof fetch;
  return calls;
}

test("HTTP requests are forwarded over HTTPS with method, headers and body", async () => {
  const calls = captureFetch();
  const res = await worker.fetch(
    new Request("http://riff.example.com/classes/Score?where=1", {
      method: "POST",
      headers: { "x-parse-application-id": "abc", "content-type": "application/json" },
      body: '{"Score":1}',
    }),
  );
  assert.equal(await res.text(), "origin");
  assert.equal(res.headers.get("x-riffracer-bridge"), "1");
  assert.equal(calls.length, 1);
  assert.equal(calls[0].url, "https://riff.example.com/classes/Score?where=1");
  assert.equal(calls[0].method, "POST");
  assert.equal(calls[0].headers.get("x-parse-application-id"), "abc");
  assert.equal(await calls[0].text(), '{"Score":1}');
});

test("an explicit port 80 is dropped", async () => {
  const calls = captureFetch();
  await worker.fetch(new Request("http://riff.example.com:80/music/list?path="));
  assert.equal(calls[0].url, "https://riff.example.com/music/list?path=");
});

test("requests on workers.dev are refused", async () => {
  const calls = captureFetch();
  const res = await worker.fetch(new Request("https://riffracer-http.someone.workers.dev/"));
  assert.equal(res.status, 404);
  assert.equal(calls.length, 0);
});

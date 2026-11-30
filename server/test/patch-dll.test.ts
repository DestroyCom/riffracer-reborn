import { test } from "node:test";
import assert from "node:assert/strict";
import { existsSync, readFileSync } from "node:fs";
import { checkUrl, patchDll, PatchError, readDllUrl } from "../src/web/public/patch-dll.js";

/** Reproduces the area of the real DLL: "system\0\0" + 32-byte address slot + "User\0". */
function fakeDll(url: string): Uint8Array {
  const slot = Buffer.alloc(32);
  slot.write(url, "latin1");
  return new Uint8Array(
    Buffer.concat([
      Buffer.from("MZ....system\0iostream stream error\0\0\0system\0\0", "latin1"),
      slot,
      Buffer.from("User\0\0\0\0ObjectId", "latin1"),
    ]),
  );
}

function errorCode(fn: () => unknown): string | undefined {
  try {
    fn();
  } catch (err) {
    assert.ok(err instanceof PatchError);
    return err.code;
  }
  return undefined;
}

for (const original of ["https://parseapi.back4app.com", "http://riffapi.hobune.stream.", "http://127.000000000.0.1:5144"]) {
  test(`patch from ${original}`, () => {
    const dll = fakeDll(original);
    assert.equal(readDllUrl(dll), original);
    const out = patchDll(dll, "http://riff.example.com");
    assert.equal(out.length, dll.length);
    assert.equal(readDllUrl(out), "http://riff.example.com");
    assert.equal(readDllUrl(dll), original, "the input is not modified");
  });
}

test("an already patched DLL can be patched again", () => {
  const once = patchDll(fakeDll("https://parseapi.back4app.com"), "http://a.example.com");
  const twice = patchDll(once, "http://bb.example.com:8080");
  assert.equal(readDllUrl(twice), "http://bb.example.com:8080");
});

test("accepts a Node Buffer", () => {
  const out = patchDll(Buffer.from(fakeDll("https://parseapi.back4app.com")), "http://a.com");
  assert.equal(readDllUrl(out), "http://a.com");
});

test("a 31-character address is accepted, 32 is rejected", () => {
  const dll = fakeDll("https://parseapi.back4app.com");
  const ok = "http://" + "a".repeat(24);
  assert.equal(ok.length, 31);
  assert.equal(readDllUrl(patchDll(dll, ok)), ok);
  assert.equal(errorCode(() => patchDll(dll, ok + "a")), "url-too-long");
});

test("addresses with a path, a trailing / or another scheme are rejected", () => {
  for (const bad of ["http://a.com/", "http://a.com/parse", "ftp://a.com", "a.com", "http://a b.com"]) {
    assert.equal(checkUrl(bad)?.code, "invalid-url", bad);
  }
  assert.equal(checkUrl("http://1.2.3.4:5144"), null);
});

test("an unknown file is rejected", () => {
  assert.equal(errorCode(() => patchDll(new Uint8Array(100), "http://a.com")), "unknown-file");
});

// Test against the real DLL (never committed): RIFF_DLL=/path/ParseOctane.dll npm test
const realDll = process.env.RIFF_DLL;
test("real ParseOctane.dll", { skip: !realDll || !existsSync(realDll) }, () => {
  const dll = new Uint8Array(readFileSync(realDll!));
  const out = patchDll(dll, "http://riff.example.com");
  assert.equal(out.length, dll.length);
  assert.equal(readDllUrl(out), "http://riff.example.com");
  let diff = 0;
  for (let i = 0; i < dll.length; i++) if (dll[i] !== out[i]) diff++;
  assert.ok(diff <= 32, `${diff} bytes changed`);
});

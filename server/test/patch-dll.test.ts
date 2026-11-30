import { test } from "node:test";
import assert from "node:assert/strict";
import { existsSync, readFileSync } from "node:fs";
import { patchDll, readDllUrl, validateUrl } from "../src/web/public/patch-dll.js";

/** Reproduit la zone du vrai DLL : "system\0\0" + adresse sur 32 octets + "User\0". */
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

for (const original of ["https://parseapi.back4app.com", "http://riffapi.hobune.stream.", "http://127.000000000.0.1:5144"]) {
  test(`patch depuis ${original}`, () => {
    const dll = fakeDll(original);
    assert.equal(readDllUrl(dll), original);
    const out = patchDll(dll, "http://riff.example.com");
    assert.equal(out.length, dll.length);
    assert.equal(readDllUrl(out), "http://riff.example.com");
    assert.equal(readDllUrl(dll), original, "l'original n'est pas modifié");
  });
}

test("un DLL déjà patché peut être repatché", () => {
  const once = patchDll(fakeDll("https://parseapi.back4app.com"), "http://a.example.com");
  const twice = patchDll(once, "http://bb.example.com:8080");
  assert.equal(readDllUrl(twice), "http://bb.example.com:8080");
});

test("fonctionne aussi avec un Buffer Node", () => {
  const out = patchDll(Buffer.from(fakeDll("https://parseapi.back4app.com")), "http://a.com");
  assert.equal(readDllUrl(out), "http://a.com");
});

test("l'URL de 31 caractères est acceptée, 32 refusée", () => {
  const dll = fakeDll("https://parseapi.back4app.com");
  const ok = "http://" + "a".repeat(24);
  assert.equal(ok.length, 31);
  assert.equal(readDllUrl(patchDll(dll, ok)), ok);
  assert.throws(() => patchDll(dll, ok + "a"), /trop longue/);
});

test("URL avec chemin, / final ou autre protocole refusée", () => {
  for (const bad of ["http://a.com/", "http://a.com/parse", "ftp://a.com", "a.com", "http://a b.com"]) {
    assert.match(validateUrl(bad) ?? "", /invalide/, bad);
  }
  assert.equal(validateUrl("http://1.2.3.4:5144"), null);
});

test("fichier inconnu refusé", () => {
  assert.throws(() => patchDll(new Uint8Array(100), "http://a.com"), /introuvable/);
});

// Test sur le vrai DLL (non versionné) : RIFF_DLL=/chemin/ParseOctane.dll npm test
const realDll = process.env.RIFF_DLL;
test("vrai ParseOctane.dll", { skip: !realDll || !existsSync(realDll) }, () => {
  const dll = new Uint8Array(readFileSync(realDll!));
  const out = patchDll(dll, "http://riff.example.com");
  assert.equal(out.length, dll.length);
  assert.equal(readDllUrl(out), "http://riff.example.com");
  let diff = 0;
  for (let i = 0; i < dll.length; i++) if (dll[i] !== out[i]) diff++;
  assert.ok(diff <= 32, `${diff} octets modifiés`);
});

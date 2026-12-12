import { test } from "node:test";
import assert from "node:assert/strict";
import { CARS, carByCode, carByIndex, levelInfo, LEVEL_XP, paintOf } from "../src/leaderboards/game-data.js";

test("cars in FavouriteCar order", () => {
  assert.equal(CARS.length, 15);
  assert.equal(carByIndex(5)?.name, "Photon");
  assert.equal(carByIndex(5)?.code, "fab");
  assert.equal(carByIndex(14)?.name, "Police");
  for (const bad of [15, -1, 2.5, "5", null, undefined]) assert.equal(carByIndex(bad), undefined);
  assert.equal(carByCode("dod"), undefined);
});

test("paints: names and colours", () => {
  const fab = carByCode("fab")!;
  assert.deepEqual(paintOf(fab, 0), { name: "Haze", colors: ["#0092CF", "#CF1400", "#CF3200"] });
  assert.deepEqual(paintOf(carByCode("alf")!, 0)?.colors, ["#2B326C", "#2B7FA6", "#3EC7F1"]);
  assert.deepEqual(paintOf(carByCode("vau")!, 0)?.colors, ["#490500", "#FF003F", "#00B9FF"]);
  assert.equal(paintOf(carByCode("mer")!, 6)?.name, "Powder");
  assert.equal(carByCode("f1r")!.paints.length, 1);
  assert.equal(paintOf(fab, 9), undefined);
  assert.equal(paintOf(fab, -1), undefined);
  for (const car of CARS) for (const paint of car.paints) for (const c of paint.colors) assert.match(c, /^#[0-9A-F]{6}$/);
});

test("driver level", () => {
  assert.equal(LEVEL_XP.length, 41);
  assert.equal(LEVEL_XP[40], 1_000_000_000);
  const l = levelInfo(21.94676)!;
  assert.equal(l.level, 21);
  assert.ok(Math.abs(l.progress - 0.94676) < 1e-9);
  assert.equal(l.xpToNext, 53_240); // (1 - 0.94676) * (12M - 11M), rounded
  assert.equal(l.max, false);
  assert.deepEqual(levelInfo(40), { level: 40, progress: 1, xpToNext: null, max: true });
  assert.deepEqual(levelInfo(47), { level: 40, progress: 1, xpToNext: null, max: true });
  assert.equal(levelInfo(0)?.xpToNext, 500_000);
  for (const bad of [-2, NaN, "21", undefined]) assert.equal(levelInfo(bad), undefined);
});

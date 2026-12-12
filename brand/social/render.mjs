// Renders brand/social/*.html to PNG with a headless Chromium browser (Edge or Chrome).
// Usage: node brand/social/render.mjs [path to the browser]
// Output, next to the logo files:
//   brand/riff-racer-reborn-og.png  1200 x 630
import { execFileSync } from "node:child_process";
import { existsSync } from "node:fs";
import { fileURLToPath, pathToFileURL } from "node:url";

const here = fileURLToPath(new URL(".", import.meta.url));
const candidates = [
  process.argv[2],
  "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe",
  "C:/Program Files/Google/Chrome/Application/chrome.exe",
  "/usr/bin/chromium",
  "/usr/bin/google-chrome",
  "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
].filter(Boolean);
const browser = candidates.find((p) => existsSync(p));
if (!browser) throw new Error("No Chromium browser found: pass its path as the first argument.");

const jobs = [{ source: "og-image.html", output: "../riff-racer-reborn-og.png", width: 1200, height: 630 }];

for (const { source, output, width, height } of jobs) {
  const out = fileURLToPath(new URL(output, pathToFileURL(here)));
  execFileSync(browser, [
    "--headless=new",
    "--disable-gpu",
    "--hide-scrollbars",
    "--force-device-scale-factor=1",
    `--window-size=${width},${height}`,
    `--screenshot=${out}`,
    pathToFileURL(here + source).href,
  ], { stdio: "inherit" });
  console.log(`${source} -> ${out}`);
}

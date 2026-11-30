/**
 * Usage: npm run patch-dll -- <ParseOctane.dll> <url> [output.dll]
 * Example: npm run patch-dll -- ParseOctane.dll http://riff.example.com
 */
import { readFileSync, writeFileSync } from "node:fs";
import { patchDll } from "../src/web/public/patch-dll.js";

const [input, url, output = input] = process.argv.slice(2);
if (!input || !url) {
  console.error("Usage: npm run patch-dll -- <ParseOctane.dll> <url> [output.dll]");
  process.exit(1);
}
try {
  writeFileSync(output, patchDll(readFileSync(input), url));
  console.log(`OK: ${output} now points to ${url}`);
} catch (err) {
  console.error(`Error: ${(err as Error).message}`);
  process.exit(1);
}

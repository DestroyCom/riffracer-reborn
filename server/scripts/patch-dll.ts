/**
 * Usage : npx tsx scripts/patch-dll.ts <ParseOctane.dll> <url> [sortie.dll]
 * Exemple : npx tsx scripts/patch-dll.ts ParseOctane.dll http://riff.example.com
 */
import { readFileSync, writeFileSync } from "node:fs";
import { patchDll } from "../src/web/public/patch-dll.js";

const [input, url, output = input] = process.argv.slice(2);
if (!input || !url) {
  console.error("Usage : npx tsx scripts/patch-dll.ts <ParseOctane.dll> <url> [sortie.dll]");
  process.exit(1);
}
try {
  writeFileSync(output, patchDll(readFileSync(input), url));
  console.log(`OK : ${output} pointe maintenant vers ${url}`);
} catch (err) {
  console.error(`Erreur : ${(err as Error).message}`);
  process.exit(1);
}

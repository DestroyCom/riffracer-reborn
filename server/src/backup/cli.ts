/**
 * Public backup of the game data, by hand (the server makes them on its own when
 * IA_ACCESS_KEY and IA_SECRET_KEY are set, see src/backup).
 *
 *   npm run backup -- --out <dir>   writes what would be published into <dir>
 *                                   (database.json and files/), uploads nothing
 *   npm run backup -- --upload      publishes a backup on archive.org now
 *
 * In the Docker image: docker exec riffracer-reborn node dist/backup/cli.js --out /tmp/backup
 *
 * Reads DATA_DIR (default: data) and the IA_* variables, like the server.
 */
import { mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { backupFolder, runBackup } from "./run.js";
import { buildExport } from "./export.js";
import { loadConfig } from "../config.js";
import { playersSecret } from "../leaderboards/stats.js";
import { Store } from "../store.js";

const args = process.argv.slice(2);
const outIndex = args.indexOf("--out");
const config = loadConfig();
const store = new Store(join(config.parse.dataDir, "parse.sqlite"));
const filesDir = join(config.parse.dataDir, "files");

try {
  if (outIndex !== -1 && args[outIndex + 1]) {
    const out = args[outIndex + 1];
    const exp = buildExport({
      store,
      filesDir,
      secret: playersSecret(store),
      filesArchive: `${backupFolder(new Date())}/files.tar.gz`,
      published: {},
    });
    mkdirSync(join(out, "files"), { recursive: true });
    writeFileSync(join(out, "database.json"), JSON.stringify(exp.database, null, 2));
    for (const f of exp.files) writeFileSync(join(out, "files", f.name), f.data);
    console.log(`Written to ${out}: database.json and ${exp.files.length} files (nothing uploaded).`);
  } else if (args.includes("--upload")) {
    if (!config.backup.archiveOrg) throw new Error("Set IA_ACCESS_KEY and IA_SECRET_KEY to upload.");
    const result = await runBackup(store, filesDir, config.backup.archiveOrg);
    console.log(`Published ${result.folder} (${result.files} new files) on archive.org item ${config.backup.archiveOrg.item}.`);
  } else {
    console.log("Usage: npm run backup -- --out <dir> | --upload");
    process.exitCode = 1;
  }
} finally {
  store.close();
}

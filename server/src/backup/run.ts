import { gzipSync } from "node:zlib";
import { playersSecret } from "../leaderboards/stats.js";
import type { Store } from "../store.js";
import { type ArchiveOrgConfig, type Metadata, uploadFile } from "./archive-org.js";
import { buildExport, LICENSE } from "./export.js";
import { tar } from "./tar.js";

/** Last published backup (meta "backup.last"), shown by GET /api/backup. */
export interface LastBackup {
  at: string;
  /** Folder of the item holding database.json.gz (and files.tar.gz when there were new files). */
  folder: string;
  files: number;
}

const ITEM_METADATA: Metadata = {
  mediatype: "data",
  title: "Riff Racer Reborn: community server database",
  description:
    "Weekly public backups of the Riff Racer Reborn community server (Riff Racer, 2015 PC game): " +
    "tracks, scores, player profiles and ghosts. Online account ids are replaced by opaque player ids; " +
    "no account or password is included. Each folder holds database.json.gz (all objects) and " +
    "files.tar.gz (ghost and track files added since the previous backup). " +
    "Source: https://github.com/DestroyCom/riffracer-reborn",
  subject: ["Riff Racer", "video game", "leaderboards", "ghosts", "community server"],
  creator: "Riff Racer Reborn community",
  licenseurl: LICENSE.url,
};

/** Folder name of a backup: UTC date and time, e.g. 2026-12-20_0400. */
export function backupFolder(now: Date): string {
  const iso = now.toISOString();
  return `${iso.slice(0, 10)}_${iso.slice(11, 13)}${iso.slice(14, 16)}`;
}

export function lastBackup(store: Store): LastBackup | null {
  const raw = store.getMeta("backup.last");
  return raw ? (JSON.parse(raw) as LastBackup) : null;
}

export interface BackupRunOptions {
  now?: Date;
  fetch?: typeof fetch;
  sleep?: (ms: number) => Promise<void>;
}

/** Exports the public data and uploads it to the item; records what was published. */
export async function runBackup(
  store: Store,
  filesDir: string,
  archiveOrg: ArchiveOrgConfig,
  options: BackupRunOptions = {},
): Promise<LastBackup> {
  const now = options.now ?? new Date();
  const folder = backupFolder(now);
  const filesArchive = `${folder}/files.tar.gz`;
  const published = JSON.parse(store.getMeta("backup.published") ?? "{}") as Record<string, string>;
  const exp = buildExport({ store, filesDir, secret: playersSecret(store), filesArchive, published, now });
  const upload = { metadata: ITEM_METADATA, fetch: options.fetch, sleep: options.sleep };

  // Files first: database.json never names an archive that is not uploaded.
  if (exp.files.length) {
    const archive = gzipSync(tar(exp.files.map((f) => ({ name: f.name, data: f.data, mtime: now }))));
    await uploadFile(archiveOrg, filesArchive, archive, { ...upload, contentType: "application/gzip" });
  }
  const database = gzipSync(JSON.stringify(exp.database));
  await uploadFile(archiveOrg, `${folder}/database.json.gz`, database, { ...upload, contentType: "application/gzip" });

  for (const f of exp.files) published[f.name] = filesArchive;
  const last: LastBackup = { at: now.toISOString(), folder, files: exp.files.length };
  store.transaction(() => {
    store.setMeta("backup.published", JSON.stringify(published));
    store.setMeta("backup.last", JSON.stringify(last));
  });
  return last;
}

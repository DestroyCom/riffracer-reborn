import { join } from "node:path";
import type { ServerModule } from "../module.js";
import { gameStore } from "../store.js";
import { itemUrl } from "./archive-org.js";
import { lastBackup, runBackup } from "./run.js";

/**
 * Public backups of the game data on the Internet Archive (see export.ts for what is
 * published). Enabled by IA_ACCESS_KEY and IA_SECRET_KEY; a backup is made every
 * BACKUP_INTERVAL_DAYS days at BACKUP_HOUR (server time).
 *
 * GET /api/backup: { enabled, item, url, last } for the website.
 */

const CHECK_EVERY_MS = 10 * 60 * 1000;
const HOUR_MS = 60 * 60 * 1000;

/** Whether a backup is due: the backup hour, and at least the interval since the last one (half a day of slack). */
export function backupDue(now: Date, last: Date | undefined, intervalDays: number, hour: number): boolean {
  if (now.getHours() !== hour) return false;
  return !last || now.getTime() - last.getTime() >= intervalDays * 24 * HOUR_MS - 12 * HOUR_MS;
}

export const backupModule: ServerModule = {
  name: "backup",

  register(app, config) {
    const store = gameStore(app, config);
    const { archiveOrg, intervalDays, hour } = config.backup;

    app.get("/api/backup", async (_req, reply) => {
      reply.header("cache-control", "no-store");
      if (!archiveOrg) return { enabled: false, item: null, url: null, last: null };
      return { enabled: true, item: archiveOrg.item, url: itemUrl(archiveOrg.item), last: lastBackup(store) };
    });

    if (!archiveOrg) return;
    const filesDir = join(config.parse.dataDir, "files");
    let running = false;
    const tick = async () => {
      const last = lastBackup(store);
      if (running || !backupDue(new Date(), last ? new Date(last.at) : undefined, intervalDays, hour)) return;
      running = true;
      try {
        const result = await runBackup(store, filesDir, archiveOrg);
        app.log.info({ backup: result, item: archiveOrg.item }, "backup published on archive.org");
      } catch (err) {
        app.log.error({ err }, "backup to archive.org failed");
      } finally {
        running = false;
      }
    };
    const timer = setInterval(() => void tick(), CHECK_EVERY_MS);
    timer.unref();
    app.addHook("onClose", async () => clearInterval(timer));
    app.log.info({ item: archiveOrg.item, intervalDays, hour }, "backups to archive.org enabled");
  },
};

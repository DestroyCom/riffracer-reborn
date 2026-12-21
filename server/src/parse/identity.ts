import { randomUUID } from "node:crypto";
import { linkSync, mkdirSync, readFileSync, unlinkSync, writeFileSync } from "node:fs";
import { join } from "node:path";

const UUID = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/;

/**
 * Stable identity of this server: a UUID created once in DATA_DIR/server-id.
 *
 * ReRiff clients (github.com/Aftonstjarna/ReRiff) read it from Version.ServerID
 * (their launcher keys its song cache by it) and from the X-ReRiff-Server-ID header.
 * It must never change, so an existing file is never replaced: an invalid one stops
 * the server until it is restored from a backup.
 */
export function serverId(dataDir: string): string {
  mkdirSync(dataDir, { recursive: true });
  const path = join(dataDir, "server-id");
  // Written to a temporary file then linked: another process never sees a partial file,
  // and linkSync fails instead of replacing an identity created in the meantime.
  const temporary = join(dataDir, `.server-id-${process.pid}-${randomUUID()}`);
  writeFileSync(temporary, `${randomUUID()}\n`);
  try {
    linkSync(temporary, path);
  } catch (err) {
    if ((err as NodeJS.ErrnoException).code !== "EEXIST") throw err;
  } finally {
    unlinkSync(temporary);
  }
  const value = readFileSync(path, "utf8").trim();
  if (!UUID.test(value)) throw new Error(`Invalid ${path}: restore it from a backup (expected a lowercase UUID)`);
  return value;
}

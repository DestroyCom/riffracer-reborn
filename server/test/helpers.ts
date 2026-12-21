import { mkdtempSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { loadConfig } from "../src/config.js";

/**
 * loadConfig with a fresh temporary DATA_DIR, so that tests never share or leave data,
 * and without the archive import, so that they never reach the network.
 */
export function testConfig(env: NodeJS.ProcessEnv = {}) {
  return loadConfig({ DATA_DIR: mkdtempSync(join(tmpdir(), "riffracer-test-")), ARCHIVE_IMPORT: "false", ...env });
}

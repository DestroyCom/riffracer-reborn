import { existsSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { opaquePlayerId, ownerOf } from "../leaderboards/stats.js";
import type { ParseObject, Store } from "../store.js";

/**
 * Public export of the game data (backup published on the Internet Archive).
 *
 * Only these classes are exported. Everything else stays private: accounts (`_User`:
 * password hashes, sessions, login names), server settings (`Configuration`), the meta
 * table (it holds the secret of the opaque player ids), and any class added later.
 *
 * Online account ids (Steam ids) are never published: wherever they appear, in fields,
 * file names or ghost files, they are replaced by the opaque player id shown on the
 * website (/players/<id>). Player names (in-game aliases) are public and kept.
 */
export const PUBLIC_CLASSES = ["Track", "Score", "Profile_Steam", "ghost_v18", "FileData"] as const;

/** Fields that hold an online account id, per class. */
const ACCOUNT_FIELDS: Record<string, string[]> = {
  Track: ["UploaderID"],
  Score: ["Owner"],
  Profile_Steam: ["SystemID"],
  ghost_v18: ["user"],
};

/** Private fields dropped from the export, per class (fields starting with "_" always are). */
const DROPPED_FIELDS: Record<string, string[]> = {
  // Login name of the account that uploaded the file.
  FileData: ["username"],
};
const DROPPED_EVERYWHERE = ["ACL"];

export const LICENSE = { id: "CC0-1.0", url: "https://creativecommons.org/publicdomain/zero/1.0/" };

export interface BackupFile {
  /** Name in the archive (the stored file name, account ids replaced). */
  name: string;
  data: Buffer;
}

export interface BackupExport {
  /** Contents of database.json. */
  database: Record<string, unknown>;
  /** Files not published by an earlier backup (ghosts and tracks uploaded by the game). */
  files: BackupFile[];
}

export interface ExportOptions {
  store: Store;
  /** Directory of the uploaded files (DATA_DIR/files). */
  filesDir: string;
  /** Secret of the opaque player ids. */
  secret: string;
  /** Archive (path in the item) that will hold the new files of this backup. */
  filesArchive: string;
  /** Files published by earlier backups: archive name -> archive path that holds it. */
  published: Record<string, string>;
  now?: Date;
}

const escapeRegExp = (s: string) => s.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");

/** Replaces every account id in strings, file names and ghost files by its opaque id. */
export class Anonymizer {
  private readonly ids = new Map<string, string>();
  private pattern: RegExp | undefined;

  constructor(private readonly secret: string) {}

  /** Registers an account id (ids shorter than 4 characters are not replaced inside strings). */
  add(id: string): void {
    if (!id || this.ids.has(id)) return;
    this.ids.set(id, opaquePlayerId(this.secret, id));
    this.pattern = undefined;
  }

  id(owner: string): string {
    return this.ids.get(owner) ?? opaquePlayerId(this.secret, owner);
  }

  text(value: string): string {
    if (this.ids.has(value)) return this.ids.get(value)!;
    if (!this.pattern) {
      const long = [...this.ids.keys()].filter((id) => id.length >= 4).sort((a, b) => b.length - a.length);
      this.pattern = long.length ? new RegExp(long.map(escapeRegExp).join("|"), "g") : /(?!)/g;
    }
    return value.replace(this.pattern, (m) => this.ids.get(m)!);
  }

  value(value: unknown): unknown {
    if (typeof value === "string") return this.text(value);
    if (Array.isArray(value)) return value.map((v) => this.value(v));
    if (value && typeof value === "object") {
      const out: Record<string, unknown> = {};
      for (const [k, v] of Object.entries(value)) out[k] = this.value(v);
      return out;
    }
    return value;
  }

  /**
   * Ghost files start with the account id as a length-prefixed string (32-bit little-endian
   * length, then the characters): each such string holding an account id is replaced by
   * the opaque id, with its new length.
   */
  binary(data: Buffer): Buffer {
    let out = data;
    for (const [id, opaque] of this.ids) {
      const raw = Buffer.from(id, "utf8");
      const needle = Buffer.concat([u32(raw.length), raw]);
      const replacement = Buffer.concat([u32(Buffer.byteLength(opaque)), Buffer.from(opaque, "utf8")]);
      let at = out.indexOf(needle);
      while (at !== -1) {
        out = Buffer.concat([out.subarray(0, at), replacement, out.subarray(at + needle.length)]);
        at = out.indexOf(needle, at + replacement.length);
      }
    }
    return out;
  }
}

function u32(n: number): Buffer {
  const b = Buffer.alloc(4);
  b.writeUInt32LE(n);
  return b;
}

/** File stored on disk for a FileData object (`data.name`), when it is a plain file name. */
function storedFile(object: ParseObject): string | undefined {
  const data = object.data as { name?: unknown } | undefined;
  const name = typeof data?.name === "string" ? data.name : "";
  return /^[\w.-]+$/.test(name) ? name : undefined;
}

export function buildExport(options: ExportOptions): BackupExport {
  const { store, filesDir, filesArchive, published } = options;
  const anonymizer = new Anonymizer(options.secret);

  const objects = new Map<string, ParseObject[]>();
  for (const cls of PUBLIC_CLASSES) objects.set(cls, store.all(cls));
  for (const [cls, fields] of Object.entries(ACCOUNT_FIELDS)) {
    for (const o of objects.get(cls) ?? []) for (const f of fields) anonymizer.add(ownerOf(o[f]));
  }

  const files: BackupFile[] = [];
  const archives: Record<string, string> = {};
  const classes: Record<string, unknown[]> = {};
  for (const cls of PUBLIC_CLASSES) {
    const dropped = new Set([...DROPPED_EVERYWHERE, ...(DROPPED_FIELDS[cls] ?? [])]);
    classes[cls] = (objects.get(cls) ?? []).map((o) => {
      const out: Record<string, unknown> = {};
      for (const [k, v] of Object.entries(o)) {
        if (k.startsWith("_") || dropped.has(k)) continue;
        out[k] = (ACCOUNT_FIELDS[cls] ?? []).includes(k) ? anonymizer.id(ownerOf(v)) : anonymizer.value(v);
      }
      if (cls === "FileData") {
        const stored = storedFile(o);
        const name = stored ? anonymizer.text(stored) : undefined;
        const archive = name ? (published[name] ?? (existsSync(join(filesDir, stored!)) ? filesArchive : undefined)) : undefined;
        if (name && archive === filesArchive && !archives[name]) {
          files.push({ name, data: anonymizer.binary(readFileSync(join(filesDir, stored!))) });
        }
        if (name && archive) archives[name] = archive;
        // The download address of the server is useless in an archive: the file is in `archive`.
        out.data = { __type: "File", name: name ?? null, archive: archive ?? null };
      }
      return out;
    });
  }

  return {
    database: {
      format: "riffracer-reborn-backup",
      version: 1,
      createdAt: (options.now ?? new Date()).toISOString(),
      license: LICENSE,
      about:
        "Public backup of a Riff Racer Reborn community server: tracks, scores, player profiles and ghosts. " +
        "Online account ids are replaced by opaque player ids; accounts and passwords are not included. " +
        "Files (ghosts, tracks) are stored once, in the archive named by each FileData `data.archive`.",
      classes,
    },
    files,
  };
}

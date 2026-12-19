import { randomBytes } from "node:crypto";
import { mkdirSync } from "node:fs";
import { join } from "node:path";
import { DatabaseSync } from "node:sqlite";
import type { FastifyInstance } from "fastify";
import type { Config } from "./config.js";

/**
 * Persistent storage of the objects sent by the game, one JSON document per object
 * (SQLite, DATA_DIR/parse.sqlite). Written through the Parse API (parse module),
 * read by other modules (leaderboards).
 *
 * Volumes are small (a game community): queries load the objects of a class and
 * filter them in memory (see query.ts), which keeps the full Parse query language
 * available without translating it to SQL.
 */

export type ParseValue = unknown;
export interface ParseObject {
  objectId: string;
  createdAt: string;
  updatedAt: string;
  [field: string]: ParseValue;
}

const ID_CHARS = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

export function newObjectId(): string {
  const bytes = randomBytes(10);
  let id = "";
  for (const b of bytes) id += ID_CHARS[b % ID_CHARS.length];
  return id;
}

export class Store {
  private readonly db: DatabaseSync;

  /** `file` is a SQLite database path, or ":memory:". */
  constructor(file: string) {
    this.db = new DatabaseSync(file);
    this.db.exec(`
      PRAGMA journal_mode = WAL;
      CREATE TABLE IF NOT EXISTS objects (
        class TEXT NOT NULL,
        id    TEXT NOT NULL,
        data  TEXT NOT NULL,
        PRIMARY KEY (class, id)
      );
      CREATE TABLE IF NOT EXISTS meta (
        key   TEXT PRIMARY KEY,
        value TEXT NOT NULL
      );
    `);
  }

  all(className: string): ParseObject[] {
    const rows = this.db.prepare("SELECT data FROM objects WHERE class = ? ORDER BY rowid").all(className) as { data: string }[];
    return rows.map((r) => JSON.parse(r.data) as ParseObject);
  }

  get(className: string, id: string): ParseObject | undefined {
    const row = this.db.prepare("SELECT data FROM objects WHERE class = ? AND id = ?").get(className, id) as
      | { data: string }
      | undefined;
    return row ? (JSON.parse(row.data) as ParseObject) : undefined;
  }

  /** Inserts a new object; createdAt/updatedAt/objectId are generated. */
  insert(className: string, fields: Record<string, ParseValue>): ParseObject {
    const now = new Date().toISOString();
    const object: ParseObject = { ...fields, objectId: newObjectId(), createdAt: now, updatedAt: now };
    this.db
      .prepare("INSERT INTO objects (class, id, data) VALUES (?, ?, ?)")
      .run(className, object.objectId, JSON.stringify(object));
    return object;
  }

  /**
   * Inserts an object that comes from another server, keeping its objectId and dates.
   * Returns false when an object with this id already exists (it is left unchanged).
   */
  importObject(className: string, object: ParseObject): boolean {
    const result = this.db
      .prepare("INSERT OR IGNORE INTO objects (class, id, data) VALUES (?, ?, ?)")
      .run(className, object.objectId, JSON.stringify(object));
    return Number(result.changes) > 0;
  }

  /** Replaces a stored object (updatedAt is refreshed). */
  save(className: string, object: ParseObject): ParseObject {
    const saved = { ...object, updatedAt: new Date().toISOString() };
    this.db
      .prepare("UPDATE objects SET data = ? WHERE class = ? AND id = ?")
      .run(JSON.stringify(saved), className, object.objectId);
    return saved;
  }

  delete(className: string, id: string): boolean {
    const result = this.db.prepare("DELETE FROM objects WHERE class = ? AND id = ?").run(className, id);
    return Number(result.changes) > 0;
  }

  /** Server bookkeeping values (not visible through the Parse API). */
  getMeta(key: string): string | undefined {
    const row = this.db.prepare("SELECT value FROM meta WHERE key = ?").get(key) as { value: string } | undefined;
    return row?.value;
  }

  setMeta(key: string, value: string): void {
    this.db
      .prepare("INSERT INTO meta (key, value) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value")
      .run(key, value);
  }

  /** Runs `fn` in a transaction (atomic increments, batches). */
  transaction<T>(fn: () => T): T {
    this.db.exec("BEGIN IMMEDIATE");
    try {
      const result = fn();
      this.db.exec("COMMIT");
      return result;
    } catch (err) {
      this.db.exec("ROLLBACK");
      throw err;
    }
  }

  close(): void {
    this.db.close();
  }
}

declare module "fastify" {
  interface FastifyInstance {
    gameStore: Store;
  }
}

/** The store of the server, opened by the first module that asks for it. */
export function gameStore(app: FastifyInstance, config: Config): Store {
  if (!app.hasDecorator("gameStore")) {
    mkdirSync(config.parse.dataDir, { recursive: true });
    const store = new Store(join(config.parse.dataDir, "parse.sqlite"));
    app.decorate("gameStore", store);
    app.addHook("onClose", async () => store.close());
  }
  return app.gameStore;
}

import { randomBytes } from "node:crypto";
import { DatabaseSync } from "node:sqlite";

/**
 * Persistent storage of Parse objects, one JSON document per object (SQLite).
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
    `);
  }

  all(className: string): ParseObject[] {
    const rows = this.db.prepare("SELECT data FROM objects WHERE class = ?").all(className) as { data: string }[];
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

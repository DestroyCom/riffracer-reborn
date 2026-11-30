import type { MusicEntry, MusicSource } from "./source.js";

/**
 * Turns music sources into a single tree addressed by Windows-compatible paths:
 *   ""                         -> one folder per source
 *   "Jellyfin/Albums/Some album/01 - Title.flac"
 *
 * Names are sanitised (characters forbidden by Windows, reserved names, length)
 * and made unique case-insensitively, as Windows paths are case-insensitive.
 * Listings are cached so that resolving a path does not query the source for
 * every request.
 */

const FORBIDDEN = /[<>:"/\\|?*\u0000-\u001f]/g;
const RESERVED = /^(con|prn|aux|nul|com[1-9]|lpt[1-9])$/i;
const MAX_NAME_LENGTH = 100;

export function sanitizeName(name: string, kind: MusicEntry["kind"]): string {
  let base = name;
  let ext = "";
  if (kind === "file") {
    const dot = name.lastIndexOf(".");
    if (dot > 0) {
      base = name.slice(0, dot);
      ext = name.slice(dot).replace(FORBIDDEN, "");
    }
  }
  base = base.replace(FORBIDDEN, "_").replace(/\s+/g, " ").trim();
  const max = MAX_NAME_LENGTH - ext.length;
  if (base.length > max) base = base.slice(0, max).trim();
  base = base.replace(/[. ]+$/, "");
  if (!base) base = "_";
  if (RESERVED.test(base)) base += "_";
  return base + ext;
}

/** Sanitises names and appends " (2)", " (3)"... to duplicates. */
export function uniqueNames(entries: MusicEntry[]): MusicEntry[] {
  const seen = new Set<string>();
  return entries.map((entry) => {
    const clean = sanitizeName(entry.name, entry.kind);
    let name = clean;
    for (let n = 2; seen.has(name.toLowerCase()); n++) {
      const dot = entry.kind === "file" ? clean.lastIndexOf(".") : -1;
      name = dot > 0 ? `${clean.slice(0, dot)} (${n})${clean.slice(dot)}` : `${clean} (${n})`;
    }
    seen.add(name.toLowerCase());
    return { ...entry, name };
  });
}

export class NotFoundError extends Error {}

interface Node {
  source?: MusicSource;
  entry: MusicEntry;
}

export class MusicTree {
  private readonly cache = new Map<string, { at: number; entries: MusicEntry[] }>();

  constructor(
    private readonly sources: MusicSource[],
    private readonly cacheTtlMs = 5 * 60_000,
  ) {}

  /** Lists a folder of the tree. */
  async list(path: string): Promise<MusicEntry[]> {
    const node = await this.resolve(path);
    if (node.entry.kind !== "folder") throw new NotFoundError(`not a folder: ${path}`);
    return this.children(node);
  }

  /** Opens a file of the tree. */
  async open(path: string) {
    const node = await this.resolve(path);
    if (node.entry.kind !== "file" || !node.source) throw new NotFoundError(`not a file: ${path}`);
    return node.source.open(node.entry.key);
  }

  private async resolve(path: string): Promise<Node> {
    const parts = splitPath(path);
    let node: Node = { entry: { name: "", kind: "folder", key: "" } };
    for (const part of parts) {
      if (node.entry.kind !== "folder") throw new NotFoundError(`not found: ${path}`);
      const children = await this.children(node);
      const match = children.find((c) => c.name.toLowerCase() === part.toLowerCase());
      if (!match) throw new NotFoundError(`not found: ${path}`);
      const source = node.source ?? this.sources.find((s) => s.name === match.key);
      node = { source, entry: node.source ? match : { ...match, key: "" } };
    }
    return node;
  }

  private async children(node: Node): Promise<MusicEntry[]> {
    if (!node.source) {
      return uniqueNames(this.sources.map((s) => ({ name: s.name, kind: "folder", key: s.name })));
    }
    const cacheKey = `${node.source.name}\u0000${node.entry.key}`;
    const cached = this.cache.get(cacheKey);
    if (cached && Date.now() - cached.at < this.cacheTtlMs) return cached.entries;
    const entries = uniqueNames(await node.source.list(node.entry.key));
    this.cache.set(cacheKey, { at: Date.now(), entries });
    return entries;
  }
}

export function splitPath(path: string): string[] {
  return path.split(/[\\/]+/).filter((p) => p !== "" && p !== ".");
}

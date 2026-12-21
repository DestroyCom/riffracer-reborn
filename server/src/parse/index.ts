import { randomBytes, scryptSync, timingSafeEqual } from "node:crypto";
import { createReadStream, existsSync, mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import type { FastifyReply, FastifyRequest } from "fastify";
import type { ServerModule } from "../module.js";
import { ArchiveImporter } from "./archive.js";
import { resetPlayCounters } from "./counters.js";
import { applyUpdate, find, QueryError } from "./query.js";
import { serverId } from "./identity.js";
import { buildClassResponses } from "./responses.js";
import { gameStore, newObjectId, type ParseObject } from "../store.js";

/**
 * Parse-compatible API called by the game (through ParseOctane.dll).
 *
 * Objects sent by the game are stored (SQLite in DATA_DIR) and returned by its queries,
 * so leaderboards, ranks, play counters and ghosts work as with the original servers.
 * Configuration, Version and News are answered by the server itself.
 *
 * Supported: /classes (find, get, create, update, delete), /batch, /users, /login,
 * /logout, /files, /events, with where/order/limit/skip/count/keys/include.
 * Object ACLs are not enforced.
 *
 * Unless ARCHIVE_IMPORT=false, a Track query or get that finds nothing imports the song and
 * its scores from the archive of the original servers first (archive.ts).
 */

/** Classes answered by the server configuration instead of the store. */
const FIXED_CLASSES = new Set(["Configuration", "Version", "News"]);
const USER_CLASS = "_User";
const TRACK_CLASS = "Track";

class ParseError extends Error {
  constructor(
    readonly status: number,
    readonly code: number,
    message: string,
  ) {
    super(message);
  }
}

const notFound = () => new ParseError(404, 101, "Object not found.");

function parseBody(body: unknown): Record<string, unknown> {
  if (body === undefined || body === null) return {};
  const text = Buffer.isBuffer(body) ? body.toString("utf8") : String(body);
  if (!text.trim()) return {};
  try {
    const value = JSON.parse(text);
    if (value && typeof value === "object" && !Array.isArray(value)) return value as Record<string, unknown>;
  } catch {
    // handled below
  }
  throw new ParseError(400, 107, "Invalid JSON.");
}

function parseJsonParam(value: unknown, name: string): Record<string, unknown> | undefined {
  if (value === undefined || value === "") return undefined;
  if (typeof value === "object") return value as Record<string, unknown>;
  try {
    return JSON.parse(String(value)) as Record<string, unknown>;
  } catch {
    throw new ParseError(400, 102, `Invalid ${name}.`);
  }
}

/** Removes internal fields (password hash, sessions) from an object sent to a client. */
function visible(object: ParseObject): ParseObject {
  const out: ParseObject = { objectId: object.objectId, createdAt: object.createdAt, updatedAt: object.updatedAt };
  for (const [k, v] of Object.entries(object)) if (!k.startsWith("_")) out[k] = v;
  return out;
}

/** Fields of a user that only its owner sees (login, signup, /users/me), as on Parse. */
const OWNER_ONLY_USER_FIELDS = ["authData", "email"];

/** An object as anyone may read it: users lose their owner-only fields. */
function publicView(cls: string, object: ParseObject): ParseObject {
  const out = visible(object);
  if (cls === USER_CLASS) for (const field of OWNER_ONLY_USER_FIELDS) delete out[field];
  return out;
}

function hashPassword(password: string): string {
  const salt = randomBytes(16).toString("hex");
  return `${salt}:${scryptSync(password, salt, 32).toString("hex")}`;
}

function checkPassword(password: string, stored: unknown): boolean {
  if (typeof stored !== "string" || !stored.includes(":")) return false;
  const [salt, hash] = stored.split(":");
  const actual = scryptSync(password, salt, 32);
  const expected = Buffer.from(hash, "hex");
  return actual.length === expected.length && timingSafeEqual(actual, expected);
}

function safeFileName(name: string): string {
  return name.replace(/[^A-Za-z0-9._-]/g, "_").slice(0, 100) || "file";
}

declare module "fastify" {
  interface FastifyInstance {
    archiveImporter?: ArchiveImporter;
  }
}

export const parseModule: ServerModule = {
  name: "parse",

  register(app, config) {
    const dataDir = config.parse.dataDir;
    const identity = serverId(dataDir);
    const fixed = buildClassResponses(config.parse, identity);
    // ReRiff clients record which server answered (legacy servers send no header).
    app.addHook("onSend", async (_req, reply) => {
      reply.header("X-ReRiff-Server-ID", identity);
    });
    const filesDir = join(dataDir, "files");
    mkdirSync(filesDir, { recursive: true });
    const store = gameStore(app, config);
    // Daily and weekly charts: counters are reset when their period ends (checked every minute).
    const resetCounters = () => {
      const reset = resetPlayCounters(store);
      if (reset.length) app.log.info({ counters: reset }, "play counters reset");
    };
    resetCounters();
    const timer = setInterval(resetCounters, 60_000);
    timer.unref();
    app.addHook("onClose", async () => clearInterval(timer));
    const archive = config.parse.archive.enabled ? new ArchiveImporter(store, config.parse.archive, app.log) : undefined;
    if (archive) {
      app.log.info({ archive: config.parse.archive.url }, "on-demand import from the archive enabled");
      app.decorate("archiveImporter", archive);
      // Imports still running write to the store: wait for them before it closes.
      app.addHook("onClose", async () => archive.idle());
    }

    const send = (reply: FastifyReply, status: number, payload: unknown) =>
      reply.code(status).type("application/json; charset=utf-8").send(payload);

    const handle =
      <R extends FastifyRequest>(fn: (req: R, reply: FastifyReply) => unknown) =>
      async (req: R, reply: FastifyReply) => {
        try {
          const result = await fn(req, reply);
          if (!reply.sent) return send(reply, 200, result);
        } catch (err) {
          if (err instanceof ParseError) return send(reply, err.status, { code: err.code, error: err.message });
          if (err instanceof QueryError) return send(reply, 400, { code: 102, error: err.message });
          throw err;
        }
      };

    // --- Users and sessions --------------------------------------------------

    const sessionUser = (req: FastifyRequest): ParseObject | undefined => {
      const token = req.headers["x-parse-session-token"];
      if (typeof token !== "string" || !token) return undefined;
      return store.all(USER_CLASS).find((u) => Array.isArray(u._sessions) && u._sessions.includes(token));
    };

    const withSession = (user: ParseObject) => {
      const token = `r:${randomBytes(16).toString("hex")}`;
      const sessions = Array.isArray(user._sessions) ? (user._sessions as string[]).slice(-9) : [];
      const saved = store.save(USER_CLASS, { ...user, _sessions: [...sessions, token] });
      return { ...visible(saved), sessionToken: token };
    };

    const signup = (body: Record<string, unknown>) => {
      const username = typeof body.username === "string" ? body.username : "";
      const password = typeof body.password === "string" ? body.password : "";
      if (!username) throw new ParseError(400, 200, "Missing username.");
      if (!password) throw new ParseError(400, 201, "Missing password.");
      return store.transaction(() => {
        if (store.all(USER_CLASS).some((u) => u.username === username)) {
          throw new ParseError(400, 202, "Account already exists for this username.");
        }
        const fields: Record<string, unknown> = {};
        applyUpdate(fields, body);
        delete fields.password;
        const user = store.insert(USER_CLASS, { ...fields, username, _hashed_password: hashPassword(password) });
        const withToken = withSession(user);
        return { objectId: user.objectId, createdAt: user.createdAt, sessionToken: withToken.sessionToken };
      });
    };

    // ReRiff clients log in with credentials derived from the Steam account and never sign up:
    // the first login of an unknown username creates the account, as on ReRiff's servers.
    const login = (username: unknown, password: unknown) => {
      if (typeof username !== "string" || !username || typeof password !== "string" || !password) {
        throw new ParseError(404, 101, "Invalid username/password.");
      }
      return store.transaction(() => {
        const user = store.all(USER_CLASS).find((u) => u.username === username);
        if (!user) {
          return withSession(store.insert(USER_CLASS, { username, _hashed_password: hashPassword(password) }));
        }
        if (!checkPassword(password, user._hashed_password)) {
          throw new ParseError(404, 101, "Invalid username/password.");
        }
        return withSession(user);
      });
    };

    app.post(
      "/users",
      handle(async (req, reply) => {
        const created = signup(parseBody(req.body));
        return send(reply, 201, created);
      }),
    );
    app.get<{ Querystring: Record<string, string> }>(
      "/login",
      handle(async (req) => login(req.query.username, req.query.password)),
    );
    app.post(
      "/login",
      handle(async (req) => {
        const body = parseBody(req.body);
        return login(body.username, body.password);
      }),
    );
    app.post(
      "/logout",
      handle(async (req) => {
        const user = sessionUser(req);
        const token = req.headers["x-parse-session-token"];
        if (user) {
          store.save(USER_CLASS, { ...user, _sessions: (user._sessions as string[]).filter((t) => t !== token) });
        }
        return {};
      }),
    );
    app.get(
      "/users/me",
      handle(async (req) => {
        const user = sessionUser(req);
        if (!user) throw new ParseError(400, 209, "Invalid session token.");
        return { ...visible(user), sessionToken: req.headers["x-parse-session-token"] };
      }),
    );

    // --- Objects -------------------------------------------------------------

    const className = (name: string) => (name === "_User" || name === "users" ? USER_CLASS : name);

    /**
     * Parse "include": pointers named by the comma-separated paths ("Track", "Profile.User")
     * are replaced by the objects they point to, as riffapi-local-extended does. Arrays of
     * pointers are expanded element by element. A pointer to a missing object is left as is.
     * Paths are bounded (MAX_INCLUDE_PATHS paths of MAX_INCLUDE_DEPTH fields at most), and a
     * request may resolve at most MAX_INCLUDE_LOOKUPS pointers in all (arrays of pointers fan out).
     */
    const MAX_INCLUDE_PATHS = 10;
    const MAX_INCLUDE_DEPTH = 5;
    const MAX_INCLUDE_LOOKUPS = 1000;
    type Budget = { lookups: number; seen: Map<string, ParseObject | undefined> };
    const includePaths = (include: unknown): string[][] => {
      if (typeof include !== "string" || !include) return [];
      const paths = include.split(",").map((p) => p.trim()).filter(Boolean).map((p) => p.split("."));
      if (paths.length > MAX_INCLUDE_PATHS || paths.some((p) => p.length > MAX_INCLUDE_DEPTH || p.some((f) => !f))) {
        throw new QueryError(`invalid include: at most ${MAX_INCLUDE_PATHS} paths of ${MAX_INCLUDE_DEPTH} fields`);
      }
      return paths;
    };
    const resolve = (value: unknown, budget: Budget): unknown => {
      if (!value || typeof value !== "object" || Array.isArray(value)) return value;
      const pointer = value as Record<string, unknown>;
      if (pointer.__type !== "Pointer" || typeof pointer.className !== "string" || typeof pointer.objectId !== "string") return value;
      if (++budget.lookups > MAX_INCLUDE_LOOKUPS) {
        throw new QueryError(`include resolves too many objects (at most ${MAX_INCLUDE_LOOKUPS})`);
      }
      // Each object is read once per request, however many pointers name it.
      const key = `${pointer.className}/${pointer.objectId}`;
      if (!budget.seen.has(key)) budget.seen.set(key, store.get(className(pointer.className), pointer.objectId));
      const referenced = budget.seen.get(key);
      return referenced ? { __type: "Object", className: pointer.className, ...publicView(className(pointer.className), referenced) } : value;
    };
    const expand = (value: unknown, path: string[], depth: number, budget: Budget): unknown => {
      if (Array.isArray(value)) {
        const items = value.map((item) => expand(item, path, depth, budget));
        return items.every((item, i) => item === value[i]) ? value : items;
      }
      if (!value || typeof value !== "object") return value;
      const record = value as Record<string, unknown>;
      const field = path[depth];
      const current = record[field];
      let target = Array.isArray(current) ? current.map((c) => resolve(c, budget)) : resolve(current, budget);
      if (Array.isArray(target) && Array.isArray(current) && target.every((t, i) => t === current[i])) target = current;
      if (depth + 1 < path.length) target = expand(target, path, depth + 1, budget);
      return target === current ? record : { ...record, [field]: target };
    };
    const includePointers = (object: ParseObject, paths: string[][], budget: Budget = { lookups: 0, seen: new Map() }): ParseObject => {
      let out: unknown = object;
      for (const path of paths) out = expand(out, path, 0, budget);
      return out as ParseObject;
    };

    const findObjects = async (cls: string, q: Record<string, unknown>) => {
      if (FIXED_CLASSES.has(cls)) return fixed[cls];
      const paths = includePaths(q.include);
      const budget: Budget = { lookups: 0, seen: new Map() };
      const where = parseJsonParam(q.where, "where");
      const options = {
        where,
        order: typeof q.order === "string" ? q.order : undefined,
        limit: q.limit !== undefined ? Number(q.limit) : undefined,
        skip: q.skip !== undefined ? Number(q.skip) : undefined,
        keys: typeof q.keys === "string" ? q.keys : undefined,
        count: q.count === 1 || q.count === "1" || q.count === true || q.count === "true",
      };
      let result = find(store.all(cls), options);
      const nothing = !(result.count ?? result.results.length);
      if (archive && cls === TRACK_CLASS && nothing && (await archive.lookup(where))) {
        result = find(store.all(cls), options);
      }
      return { ...result, results: result.results.map((o) => includePointers(publicView(cls, o), paths, budget)) };
    };

    const createObject = (cls: string, body: Record<string, unknown>, req: FastifyRequest) => {
      if (cls === USER_CLASS) return signup(body);
      const fields: Record<string, unknown> = {};
      applyUpdate(fields, body);
      const object = store.insert(cls, fields);
      req.log.info({ class: cls, objectId: object.objectId }, "object created");
      return { objectId: object.objectId, createdAt: object.createdAt };
    };

    const updateObject = (cls: string, id: string, body: Record<string, unknown>, req: FastifyRequest) =>
      store.transaction(() => {
        const object = store.get(cls, id);
        if (!object) throw notFound();
        if (cls === USER_CLASS) {
          const user = sessionUser(req);
          if (!user || user.objectId !== id) throw new ParseError(403, 206, "Cannot modify user.");
          // Login requires a non-empty unique username and a non-empty password: never save others.
          if ("username" in body) {
            if (typeof body.username !== "string" || !body.username) throw new ParseError(400, 200, "Invalid username.");
            if (store.all(USER_CLASS).some((u) => u.username === body.username && u.objectId !== id)) {
              throw new ParseError(400, 202, "Account already exists for this username.");
            }
          }
          if ("password" in body) {
            if (typeof body.password !== "string" || !body.password) throw new ParseError(400, 201, "Invalid password.");
            object._hashed_password = hashPassword(body.password);
          }
          delete body.password;
        }
        applyUpdate(object, body);
        const saved = store.save(cls, object);
        const response: Record<string, unknown> = { updatedAt: saved.updatedAt };
        // Return the new value of incremented fields, as Parse does.
        for (const [k, v] of Object.entries(body)) {
          if (v && typeof v === "object" && (v as Record<string, unknown>).__op === "Increment") response[k] = saved[k];
        }
        return response;
      });

    const deleteObject = (cls: string, id: string) => {
      if (cls === USER_CLASS) throw new ParseError(403, 206, "Cannot delete user.");
      if (!store.delete(cls, id)) throw notFound();
      return {};
    };

    type ClassReq = FastifyRequest<{ Params: { className: string; id: string }; Querystring: Record<string, string> }>;

    const findRoute = handle(async (req: ClassReq) => findObjects(className(req.params.className), req.query));
    app.get("/classes/:className", findRoute);
    app.get("/users", handle(async (req: ClassReq) => findObjects(USER_CLASS, req.query)));

    // POST is a create, or a query when the body carries "_method": "GET" (Parse SDK convention).
    app.post(
      "/classes/:className",
      handle(async (req: ClassReq, reply) => {
        const body = parseBody(req.body);
        const cls = className(req.params.className);
        if (body._method === "GET") return findObjects(cls, body);
        if (FIXED_CLASSES.has(cls)) return send(reply, 201, { objectId: newObjectId(), createdAt: new Date().toISOString() });
        return send(reply, 201, createObject(cls, body, req));
      }),
    );

    const getRoute = (cls: (req: ClassReq) => string) =>
      handle(async (req: ClassReq) => {
        const name = cls(req);
        let object = store.get(name, req.params.id);
        if (!object && archive && name === TRACK_CLASS && (await archive.lookup({ objectId: req.params.id }))) {
          object = store.get(name, req.params.id);
        }
        if (!object) throw notFound();
        return includePointers(publicView(name, object), includePaths(req.query.include));
      });
    app.get("/classes/:className/:id", getRoute((req) => className(req.params.className)));
    app.get("/users/:id", getRoute(() => USER_CLASS));

    const putRoute = (cls: (req: ClassReq) => string) =>
      handle(async (req: ClassReq) => updateObject(cls(req), req.params.id, parseBody(req.body), req));
    app.put("/classes/:className/:id", putRoute((req) => className(req.params.className)));
    app.put("/users/:id", putRoute(() => USER_CLASS));

    app.delete(
      "/classes/:className/:id",
      handle(async (req: ClassReq) => deleteObject(className(req.params.className), req.params.id)),
    );

    // Several operations in one request: { requests: [{ method, path, body }] }.
    app.post(
      "/batch",
      handle(async (req) => {
        const { requests } = parseBody(req.body);
        if (!Array.isArray(requests)) throw new ParseError(400, 107, "Invalid batch.");
        return requests.map((r: { method?: string; path?: string; body?: Record<string, unknown> }) => {
          try {
            const match = /classes\/([^/?]+)(?:\/([^/?]+))?/.exec(r.path ?? "");
            if (!match) throw new ParseError(400, 107, `Unsupported batch path ${r.path}`);
            const cls = className(match[1]);
            const body = r.body ?? {};
            const method = (r.method ?? "").toUpperCase();
            if (method === "POST" && !match[2]) return { success: createObject(cls, body, req) };
            if (method === "PUT" && match[2]) return { success: updateObject(cls, match[2], body, req) };
            if (method === "DELETE" && match[2]) return { success: deleteObject(cls, match[2]) };
            throw new ParseError(400, 107, `Unsupported batch operation ${method} ${r.path}`);
          } catch (err) {
            if (err instanceof ParseError || err instanceof QueryError) {
              return { error: { code: err instanceof ParseError ? err.code : 102, error: err.message } };
            }
            throw err;
          }
        });
      }),
    );

    // --- Files (ghosts) ----------------------------------------------------------

    app.post<{ Params: { name: string } }>(
      "/files/:name",
      handle(async (req, reply) => {
        const data = Buffer.isBuffer(req.body) ? req.body : Buffer.from(String(req.body ?? ""));
        const stored = `${newObjectId()}_${safeFileName(req.params.name)}`;
        writeFileSync(join(filesDir, stored), data);
        const base = config.web.publicUrl || `http://${req.headers.host}`;
        req.log.info({ file: stored, bytes: data.length }, "file stored");
        return send(reply, 201, { name: stored, url: `${base}/files/data/${stored}` });
      }),
    );

    app.get<{ Params: { name: string } }>("/files/data/:name", async (req, reply) => {
      const name = safeFileName(req.params.name);
      const path = join(filesDir, name);
      if (name !== req.params.name || !existsSync(path)) return send(reply, 404, { code: 101, error: "File not found." });
      return reply.type("application/octet-stream").send(createReadStream(path));
    });

    // --- Analytics -----------------------------------------------------------------
    app.post("/events/:name", async () => ({}));
    app.get("/events/:name", async () => ({}));
  },
};

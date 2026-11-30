import { timingSafeEqual } from "node:crypto";
import { Readable } from "node:stream";
import type { ReadableStream as WebReadableStream } from "node:stream/web";
import type { FastifyRequest } from "fastify";
import type { ServerModule } from "../module.js";
import type { MusicSource } from "./source.js";
import { createSources } from "./sources/index.js";
import { MusicTree, NotFoundError } from "./tree.js";

/**
 * Music sources for the game mod.
 *
 * Routes (all require `Authorization: Bearer <MUSIC_TOKEN>`):
 *   GET /music/list?path=<folder>  folder listing, plain text, one entry per line:
 *                                  "D\t<name>" for a folder, "F\t<name>\t<size>" for a file
 *   GET /music/file?path=<file>    audio file
 *
 * Paths use "/" or "\" as separator; "" is the root (one folder per source).
 * The text format keeps the C++ mod free of any JSON dependency.
 */
export function createMusicModule(sourcesFactory = createSources): ServerModule {
  return {
    name: "music",
    enabled: (config) => config.music.jellyfin !== undefined,

    async register(app, config) {
      const token = config.music.token;
      if (!token) {
        throw new Error("MUSIC_TOKEN is required when a music source is configured");
      }
      const sources: MusicSource[] = sourcesFactory(config);
      const tree = new MusicTree(sources);
      const expected = Buffer.from(`Bearer ${token}`);

      const authorized = (req: FastifyRequest) => {
        const given = Buffer.from(req.headers.authorization ?? "");
        return given.length === expected.length && timingSafeEqual(given, expected);
      };

      // Encapsulated scope: the hook and the error handler only apply to /music routes.
      await app.register(
        async (scope) => {
          scope.addHook("onRequest", async (req, reply) => {
            if (!authorized(req)) return reply.code(401).send("unauthorized\n");
          });

          scope.setErrorHandler(async (err: Error, req, reply) => {
            if (err instanceof NotFoundError) return reply.code(404).send("not found\n");
            req.log.error(err);
            return reply.code(502).send(`error: ${err.message}\n`);
          });

          scope.get<{ Querystring: { path?: string } }>("/list", async (req, reply) => {
            const entries = await tree.list(req.query.path ?? "");
            const lines = entries.map((e) =>
              e.kind === "folder" ? `D\t${e.name}` : `F\t${e.name}\t${Math.max(0, Math.round(e.size ?? 0))}`,
            );
            return reply.type("text/plain; charset=utf-8").send(lines.join("\n") + (lines.length ? "\n" : ""));
          });

          scope.get<{ Querystring: { path?: string } }>("/file", async (req, reply) => {
            const file = await tree.open(req.query.path ?? "");
            reply.type(file.contentType);
            if (file.size) reply.header("content-length", file.size);
            return reply.send(Readable.fromWeb(file.body as WebReadableStream));
          });
        },
        { prefix: "/music" },
      );

      app.log.info(`music sources: ${sources.map((s) => s.name).join(", ")}`);
    },
  };
}

export const musicModule = createMusicModule();

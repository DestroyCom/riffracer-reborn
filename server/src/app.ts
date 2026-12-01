import Fastify, { type FastifyInstance } from "fastify";
import type { Config } from "./config.js";
import type { ServerModule } from "./module.js";
import { modules as defaultModules } from "./modules.js";

export async function buildApp(
  config: Config,
  options: { logger?: boolean | object; modules?: ServerModule[] } = {},
): Promise<FastifyInstance> {
  const app = Fastify({ logger: options.logger ?? false });

  // The game's Parse client sometimes sends empty bodies or unexpected content types,
  // and uploads binary files (ghosts): every body is kept as a Buffer and decoded by
  // the route, so the server never answers 400/415.
  app.removeAllContentTypeParsers();
  app.addContentTypeParser("*", { parseAs: "buffer", bodyLimit: 20 * 1024 * 1024 }, (_req, body, done) =>
    done(null, body),
  );

  if (config.logBodies) {
    app.addHook("preHandler", async (req) => {
      if (!Buffer.isBuffer(req.body) || !req.body.length) return;
      const text = req.body.toString("utf8", 0, 4096);
      // Binary uploads (tracks, ghosts) are summarised: only their size is useful.
      const binary = text.includes("\uFFFD") || /[\u0000-\u0008\u000E-\u001F]/.test(text);
      req.log.info({ body: binary ? `<binary, ${req.body.length} bytes>` : text }, "request body");
    });
  }

  app.get("/health", async () => ({ ok: true }));

  for (const mod of options.modules ?? defaultModules) {
    if (mod.enabled && !mod.enabled(config)) continue;
    await mod.register(app, config);
    app.log.info(`module "${mod.name}" loaded`);
  }

  // Unhandled requests are logged: they document what the game expects
  // and are the starting point for future features (leaderboards, tracks...).
  app.setNotFoundHandler(async (req, reply) => {
    req.log.warn({ method: req.method, url: req.url, body: req.body }, "unhandled route");
    return reply.code(404).send({ code: 101, error: "not implemented" });
  });

  return app;
}

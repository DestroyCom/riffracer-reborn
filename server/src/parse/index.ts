import type { ServerModule } from "../module.js";
import { buildClassResponses, EMPTY_RESULTS, randomObjectId } from "./responses.js";

/**
 * API "Parse" appelée par le jeu (via ParseOctane.dll).
 * Reprend le comportement de riffapi-local : le jeu se croit en ligne
 * et débloque la conversion de musiques en circuits.
 */
export const parseModule: ServerModule = {
  name: "parse",

  register(app, config) {
    const classResponses = buildClassResponses(config.parse);

    app.route({
      method: ["GET", "POST"],
      url: "/events/AppOpened",
      handler: async () => ({}),
    });

    app.route({
      method: ["GET", "POST"],
      url: "/files/:file",
      handler: async () => ({ url: "http://127.0.0.1/file.bin", name: "file.bin" }),
    });

    app.get<{ Params: { className: string } }>("/classes/:className", async (req) => {
      return classResponses[req.params.className] ?? EMPTY_RESULTS;
    });

    app.route<{ Params: { className: string } }>({
      method: ["POST", "PUT"],
      url: "/classes/:className",
      handler: async () => ({ objectId: randomObjectId(), createdAt: "2000-01-01T00:00:00.000Z" }),
    });
  },
};

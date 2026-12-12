import { randomBytes } from "node:crypto";
import type { ServerModule } from "../module.js";
import { gameStore } from "../store.js";
import { buildProfile } from "./profile.js";
import { Leaderboards } from "./stats.js";

/**
 * Leaderboards API used by the website (`/leaderboards`), computed from the scores
 * and tracks stored by the game (see store.ts).
 *
 * - GET /api/leaderboards: tracks (most played first) and players (most first places);
 * - GET /api/leaderboards/tracks/:id: ranking of a track;
 * - GET /api/leaderboards/players/:id: best scores of a player;
 * - GET /api/players/:id: player profile shown by `/players/<id>` (profile.ts).
 */
export const leaderboardsModule: ServerModule = {
  name: "leaderboards",

  register(app, config) {
    const store = gameStore(app, config);
    let secret = store.getMeta("players.secret");
    if (!secret) {
      secret = randomBytes(32).toString("hex");
      store.setMeta("players.secret", secret);
    }
    const boards = () => new Leaderboards(store.all("Track"), store.all("Score"), secret);
    const json = { "cache-control": "no-store" };

    app.get("/api/leaderboards", async (_req, reply) => {
      const b = boards();
      return reply.headers(json).send({ tracks: b.trackList(), players: b.playerList() });
    });

    app.get<{ Params: { id: string } }>("/api/leaderboards/tracks/:id", async (req, reply) => {
      const result = boards().track(req.params.id);
      return result ? reply.headers(json).send(result) : reply.code(404).send({ error: "Track not found." });
    });

    app.get<{ Params: { id: string } }>("/api/leaderboards/players/:id", async (req, reply) => {
      const result = boards().player(req.params.id);
      return result ? reply.headers(json).send(result) : reply.code(404).send({ error: "Player not found." });
    });

    app.get<{ Params: { id: string } }>("/api/players/:id", async (req, reply) => {
      const result = buildProfile(
        boards(),
        { profiles: store.all("Profile_Steam"), ghosts: store.all("ghost_v18"), tracks: store.all("Track") },
        req.params.id,
      );
      return result ? reply.headers(json).send(result) : reply.code(404).headers(json).send({ error: "Player not found." });
    });
  },
};

import type { FastifyInstance } from "fastify";
import type { Config } from "./config.js";

/**
 * A module adds a feature to the server: the game API, the website, and later
 * music sources (Jellyfin, YouTube...), leaderboards...
 *
 * Adding a module: create `src/<name>/index.ts` exporting a ServerModule,
 * then add it to the list in `src/modules.ts`. See docs/architecture.md.
 */
export interface ServerModule {
  /** Short identifier, used in logs. */
  name: string;
  /** Whether the module is enabled for this configuration (default: true). */
  enabled?(config: Config): boolean;
  /** Registers the module routes. */
  register(app: FastifyInstance, config: Config): void | Promise<void>;
}

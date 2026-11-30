import type { FastifyInstance } from "fastify";
import type { Config } from "./config.js";

/**
 * Un module ajoute une fonctionnalité au serveur : l'API du jeu, le site web,
 * et plus tard une source de musique (Jellyfin, YouTube...), les classements...
 *
 * Pour en ajouter un : créer `src/<nom>/index.ts` qui exporte un ServerModule,
 * puis l'ajouter à la liste de `src/modules.ts`. Voir docs/architecture.md.
 */
export interface ServerModule {
  /** Identifiant court, utilisé dans les journaux. */
  name: string;
  /** Le module est-il actif avec cette configuration ? (par défaut : oui) */
  enabled?(config: Config): boolean;
  /** Déclare les routes du module. */
  register(app: FastifyInstance, config: Config): void | Promise<void>;
}

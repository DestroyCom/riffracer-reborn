/**
 * Configuration du serveur, lue depuis les variables d'environnement.
 * Chaque module a sa propre section : un nouveau module ajoute la sienne ici.
 */

export interface ParseConfig {
  newsTitle: string;
  newsMessage: string;
  username: string;
  trackConversionCost: number;
}

export interface WebConfig {
  /** Adresse proposée par défaut sur la page web (sinon déduite du navigateur). */
  publicUrl?: string;
}

export interface Config {
  port: number;
  host: string;
  logLevel: string;
  /** Journalise le corps des requêtes du jeu (utile pour comprendre le protocole). */
  logBodies: boolean;
  parse: ParseConfig;
  web: WebConfig;
}

export function loadConfig(env: NodeJS.ProcessEnv = process.env): Config {
  return {
    port: Number(env.PORT ?? 5144),
    host: env.HOST ?? "0.0.0.0",
    logLevel: env.LOG_LEVEL ?? "info",
    logBodies: env.LOG_BODIES === "true",
    parse: {
      newsTitle: env.NEWS_TITLE ?? "Riff Racer Reborn",
      newsMessage: env.NEWS_MESSAGE ?? "Connecte au serveur Riff Racer Reborn.",
      username: env.PLAYER_NAME ?? "RiffRacerReborn",
      trackConversionCost: Number(env.TRACK_CONVERSION_COST ?? 300),
    },
    web: {
      publicUrl: env.PUBLIC_URL || undefined,
    },
  };
}

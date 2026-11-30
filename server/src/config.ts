/**
 * Server configuration, read from environment variables.
 * Each module has its own section; a new module adds its section here.
 */

/** Languages supported by the in-game news panel. */
export const NEWS_LANGUAGES = ["en", "fr", "de", "es", "it", "ru"] as const;
export type NewsLanguage = (typeof NEWS_LANGUAGES)[number];

export interface LocalizedText {
  default: string;
  /** Per-language overrides (NEWS_TITLE_FR, NEWS_MESSAGE_DE...). */
  overrides: Partial<Record<NewsLanguage, string>>;
}

export interface ParseConfig {
  newsTitle: LocalizedText;
  newsMessage: LocalizedText;
  username: string;
  trackConversionCost: number;
}

export interface WebConfig {
  /** Address suggested by the web page (derived from the browser when empty). */
  publicUrl?: string;
}

export interface MusicConfig {
  /** Shared secret required by the /music routes (sent by the game mod). */
  token?: string;
  jellyfin?: { url: string; apiKey: string; user: string };
}

export interface Config {
  port: number;
  host: string;
  logLevel: string;
  /** Logs the body of game requests (useful to study the protocol). */
  logBodies: boolean;
  parse: ParseConfig;
  web: WebConfig;
  music: MusicConfig;
}

function localized(env: NodeJS.ProcessEnv, name: string, fallback: string): LocalizedText {
  const overrides: LocalizedText["overrides"] = {};
  for (const lang of NEWS_LANGUAGES) {
    const value = env[`${name}_${lang.toUpperCase()}`];
    if (value) overrides[lang] = value;
  }
  return { default: env[name] ?? fallback, overrides };
}

export function loadConfig(env: NodeJS.ProcessEnv = process.env): Config {
  return {
    port: Number(env.PORT ?? 5144),
    host: env.HOST ?? "0.0.0.0",
    logLevel: env.LOG_LEVEL ?? "info",
    logBodies: env.LOG_BODIES === "true",
    parse: {
      newsTitle: localized(env, "NEWS_TITLE", "Riff Racer Reborn"),
      newsMessage: localized(env, "NEWS_MESSAGE", "Connected to the Riff Racer Reborn server."),
      username: env.PLAYER_NAME ?? "RiffRacerReborn",
      trackConversionCost: Number(env.TRACK_CONVERSION_COST ?? 300),
    },
    web: {
      publicUrl: env.PUBLIC_URL || undefined,
    },
    music: {
      token: env.MUSIC_TOKEN || undefined,
      jellyfin: jellyfinConfig(env),
    },
  };
}

function jellyfinConfig(env: NodeJS.ProcessEnv): MusicConfig["jellyfin"] {
  const { JELLYFIN_URL: url, JELLYFIN_API_KEY: apiKey, JELLYFIN_USER: user } = env;
  if (!url && !apiKey && !user) return undefined;
  if (!url || !apiKey || !user) {
    throw new Error("JELLYFIN_URL, JELLYFIN_API_KEY and JELLYFIN_USER must be set together");
  }
  return { url, apiKey, user };
}

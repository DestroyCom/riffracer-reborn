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
  trackConversionCost: number;
  /** Directory of the database (parse.sqlite) and of the uploaded files (ghosts). */
  dataDir: string;
  archive: ArchiveConfig;
}

/**
 * On-demand import from a read-only archive of the original servers (rebane2001's
 * riffapi.hobune.stream): tracks unknown to this server and their scores.
 * On unless ARCHIVE_IMPORT=false.
 */
export interface ArchiveConfig {
  enabled: boolean;
  /** Base URL of the archive's Parse API. */
  url: string;
  /** Time the game waits for the archive before it gets the local answer. */
  timeoutMs: number;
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

/**
 * Built-in in-game news (docs/IN-GAME.md, "Default message"). ASCII only: the game font
 * may not render other characters. Languages without an entry use the English text.
 */
const DEFAULT_NEWS = {
  title: { en: "Community server", fr: "Serveur communautaire" },
  message: {
    en: "Connected to a Riff Racer Reborn server.\nNew songs can be converted into tracks.\nUnofficial community project.",
    fr: "Connecte a un serveur Riff Racer Reborn.\nLa conversion des morceaux fonctionne.\nProjet communautaire non officiel.",
  },
} as const;

/**
 * Text of `name` per language. NAME applies to every language and replaces the built-in
 * texts; NAME_<LANG> overrides one language.
 */
function localized(
  env: NodeJS.ProcessEnv,
  name: string,
  builtIn: { en: string } & Partial<Record<NewsLanguage, string>>,
): LocalizedText {
  const custom = env[name];
  const overrides: LocalizedText["overrides"] = {};
  for (const lang of NEWS_LANGUAGES) {
    const value = env[`${name}_${lang.toUpperCase()}`] ?? (custom === undefined ? builtIn[lang] : undefined);
    if (value) overrides[lang] = value;
  }
  return { default: custom ?? builtIn.en, overrides };
}

export function loadConfig(env: NodeJS.ProcessEnv = process.env): Config {
  return {
    port: Number(env.PORT ?? 5144),
    host: env.HOST ?? "0.0.0.0",
    logLevel: env.LOG_LEVEL ?? "info",
    logBodies: env.LOG_BODIES === "true",
    parse: {
      newsTitle: localized(env, "NEWS_TITLE", DEFAULT_NEWS.title),
      newsMessage: localized(env, "NEWS_MESSAGE", DEFAULT_NEWS.message),
      trackConversionCost: Number(env.TRACK_CONVERSION_COST ?? 300),
      dataDir: env.DATA_DIR ?? "data",
      archive: {
        enabled: env.ARCHIVE_IMPORT !== "false",
        url: (env.ARCHIVE_URL || "https://riffapi.hobune.stream").replace(/\/+$/, ""),
        timeoutMs: Number(env.ARCHIVE_TIMEOUT_MS ?? 4000),
      },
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

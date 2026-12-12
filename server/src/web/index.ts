import { createHash } from "node:crypto";
import { existsSync, readFileSync } from "node:fs";
import type { ServerModule } from "../module.js";

const publicDir = new URL("./public/", import.meta.url);
/** Files offered for download (the music mod archive is built into the Docker image). */
const downloadsDir = new URL("../../downloads/", import.meta.url);
export const MUSIC_MOD_ARCHIVE = "riffracer-reborn-music-mod.zip";

function read(file: string): string {
  return readFileSync(new URL(file, publicDir), "utf8");
}

/** Static assets referenced by the pages, with their content type. */
const ASSETS: Record<string, string> = {
  "/style.css": "text/css",
  "/i18n.js": "text/javascript",
  "/patch-dll.js": "text/javascript",
};

/**
 * Cache policy, so that a cache (browser, CDN such as Cloudflare) never serves an
 * asset from an older version with a page from a newer one:
 * - pages: `no-cache` (revalidated on every visit);
 * - assets: referenced as `/style.css?v=<content hash>` in the pages, cached for a year.
 *   A new version changes the hash, hence the URL.
 */
const PAGE_CACHE = "no-cache";
const ASSET_CACHE = "public, max-age=31536000, immutable";

function hash(body: string): string {
  return createHash("sha256").update(body).digest("hex").slice(0, 12);
}

/** Replaces `"/style.css"`-like references (HTML attributes and ES imports) with versioned URLs. */
function versionAssets(html: string, versions: Record<string, string>): string {
  let out = html;
  for (const [path, version] of Object.entries(versions)) {
    out = out.split(`"${path}"`).join(`"${path}?v=${version}"`);
  }
  return out;
}

/** JSON with "<" escaped: the value cannot break out of the <script> element. */
function scriptValue(value: unknown): string {
  return JSON.stringify(value).replace(/</g, "\\u003c");
}

function renderConnectPage(html: string, publicUrl: string | undefined): string {
  return html.replace('/*PUBLIC_URL*/""', scriptValue(publicUrl ?? ""));
}

function renderModsPage(html: string, info: { publicUrl: string; musicSources: string[]; modAvailable: boolean }) {
  return html.replace("/*SERVER_INFO*/null", scriptValue(info));
}

/**
 * Website:
 * - `/`: project presentation;
 * - `/connect`: tool that patches ParseOctane.dll. The DLL is patched in the
 *   browser and never sent to the server;
 * - `/mods`: mods and their installation; `/downloads/<archive>` serves the music mod
 *   when the archive is present (Docker image);
 * - `/tracks`: tracks converted by the players;
 * - `/leaderboards`: leaderboards, loaded from the leaderboards module API;
 * - `/ideas`: how to suggest ideas and report bugs (GitHub Discussions and Issues);
 * - `/players/<id>`: player profile, loaded from `/api/players/<id>` (one page for every id).
 */
export const webModule: ServerModule = {
  name: "web",

  register(app, config) {
    const assets = Object.entries(ASSETS).map(([path, type]) => ({ path, type, body: read(path.slice(1)) }));
    const versions = Object.fromEntries(assets.map((a) => [a.path, hash(a.body)]));

    const modArchive = new URL(MUSIC_MOD_ARCHIVE, downloadsDir);
    const modAvailable = existsSync(modArchive);
    const musicSources = config.music.jellyfin ? ["Jellyfin"] : [];

    const pages: Record<string, string> = {
      "/": versionAssets(read("index.html"), versions),
      "/connect": renderConnectPage(versionAssets(read("connect.html"), versions), config.web.publicUrl),
      "/mods": renderModsPage(versionAssets(read("mods.html"), versions), {
        publicUrl: config.web.publicUrl ?? "",
        musicSources,
        modAvailable,
      }),
      "/tracks": versionAssets(read("tracks.html"), versions),
      "/leaderboards": versionAssets(read("leaderboards.html"), versions),
      "/ideas": versionAssets(read("ideas.html"), versions),
    };

    for (const [url, body] of Object.entries(pages)) {
      app.get(url, async (_req, reply) =>
        reply.type("text/html; charset=utf-8").header("cache-control", PAGE_CACHE).send(body),
      );
    }
    const playerPage = versionAssets(read("players.html"), versions);
    app.get<{ Params: { id: string } }>("/players/:id", async (req, reply) => {
      if (!req.params.id) return reply.code(404).send({ error: "Not found." });
      return reply.type("text/html; charset=utf-8").header("cache-control", PAGE_CACHE).send(playerPage);
    });

    if (modAvailable) {
      const archive = readFileSync(modArchive);
      app.get(`/downloads/${MUSIC_MOD_ARCHIVE}`, async (_req, reply) =>
        reply
          .type("application/zip")
          .header("content-disposition", `attachment; filename="${MUSIC_MOD_ARCHIVE}"`)
          .header("cache-control", PAGE_CACHE)
          .send(archive),
      );
    }

    for (const { path, type, body } of assets) {
      app.get(path, async (_req, reply) =>
        reply.type(`${type}; charset=utf-8`).header("cache-control", ASSET_CACHE).send(body),
      );
    }
  },
};

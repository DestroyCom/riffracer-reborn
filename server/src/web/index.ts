import { createHash } from "node:crypto";
import { readFileSync } from "node:fs";
import type { FastifyRequest } from "fastify";
import type { ServerModule } from "../module.js";

const publicDir = new URL("./public/", import.meta.url);
/** Files offered for download (the music mod archive is built into the Docker image). */
const downloadsDir = new URL("../../downloads/", import.meta.url);
export const MUSIC_MOD_ARCHIVE = "riffracer-reborn-music-mod.zip";

function read(file: string): string {
  return readFileSync(new URL(file, publicDir), "utf8");
}

/** Static assets referenced by the pages, with their content type. Images are served as bytes. */
const ASSETS: Record<string, string> = {
  "/style.css": "text/css",
  "/i18n.js": "text/javascript",
  "/patch-dll.js": "text/javascript",
  // Official logo files, copied from brand/ at the root of the repository.
  // Not open source: excluded from the GPL-3.0 license (brand/LICENSE.md).
  "/brand/riff-racer-reborn-logo-dark.svg": "image/svg+xml",
  "/brand/riff-racer-reborn-logo-light.svg": "image/svg+xml",
  "/brand/riff-racer-reborn-monogram-dark.svg": "image/svg+xml",
  "/brand/riff-racer-reborn-app-icon.svg": "image/svg+xml",
  "/brand/riff-racer-reborn-app-icon-1024.png": "image/png",
  // Link preview image (1200 x 630), rendered from brand/social/og-image.html.
  "/brand/riff-racer-reborn-og.png": "image/png",
  // Last: the icon URLs it lists are versioned like the references of the pages.
  "/site.webmanifest": "application/manifest+json",
};

/** Types read and served as UTF-8 text (the others as bytes). */
const TEXT_TYPE = /^text\/|\+xml$|json$/;

/**
 * Cache policy, so that a cache (browser, CDN such as Cloudflare) never serves an
 * asset from an older version with a page from a newer one:
 * - pages: `no-cache` (revalidated on every visit);
 * - assets: referenced as `/style.css?v=<content hash>` in the pages, cached for a year.
 *   A new version changes the hash, hence the URL.
 */
const PAGE_CACHE = "no-cache";
const ASSET_CACHE = "public, max-age=31536000, immutable";

function hash(body: string | Buffer): string {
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

/**
 * Origin of the site for link previews (og:image and og:url must be absolute URLs):
 * PUBLIC_URL when set, otherwise the address used by the visitor, as forwarded by a
 * reverse proxy. Undefined when that address is not a plain host name.
 */
export function siteOrigin(
  publicUrl: string | undefined,
  headers: Record<string, string | string[] | undefined>,
  protocol: string,
  host: string,
): string | undefined {
  if (publicUrl) {
    try {
      const url = new URL(publicUrl);
      if (url.protocol === "http:" || url.protocol === "https:") return url.origin;
    } catch {
      // Invalid PUBLIC_URL: the request gives the address.
    }
  }
  const first = (v: string | string[] | undefined) => (Array.isArray(v) ? v[0] : v)?.split(",")[0]?.trim();
  const proto = first(headers["x-forwarded-proto"]) || protocol;
  const name = first(headers["x-forwarded-host"]) || host;
  if (proto !== "http" && proto !== "https") return undefined;
  if (!name || !/^([a-z0-9.-]+|\[[0-9a-f:]+\])(:\d{1,5})?$/i.test(name)) return undefined;
  return `${proto}://${name.toLowerCase()}`;
}

const OG_URL = `<meta property="og:url" content="">`;
const OG_IMAGE = `<meta property="og:image" content="/`;

/** Makes the link preview URLs of a page absolute: og:url (removed without origin) and og:image. */
export function withOrigin(html: string, origin: string | undefined, path: string): string {
  if (!origin) return html.replace(OG_URL, "");
  return html
    .replace(OG_URL, `<meta property="og:url" content="${origin}${path}">`)
    .replace(OG_IMAGE, `<meta property="og:image" content="${origin}/`);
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
 * Every page carries link preview tags (Open Graph, X) whose URLs are made absolute per request.
 */
export const webModule: ServerModule = {
  name: "web",

  register(app, config) {
    const versions: Record<string, string> = {};
    const assets = Object.entries(ASSETS).map(([path, type]) => {
      const file = new URL(path.slice(1), publicDir);
      const text = TEXT_TYPE.test(type);
      const body = text ? versionAssets(readFileSync(file, "utf8"), versions) : readFileSync(file);
      versions[path] = hash(body);
      return { path, type: text ? `${type}; charset=utf-8` : type, body };
    });
    const origin = (req: FastifyRequest) => siteOrigin(config.web.publicUrl, req.headers, req.protocol, req.host);

    const modArchive = new URL(MUSIC_MOD_ARCHIVE, downloadsDir);
    // Read once: checking for the file then reading it could fail if it is removed in between.
    let archive: Buffer | null = null;
    try {
      archive = readFileSync(modArchive);
    } catch {
      archive = null;
    }
    const modAvailable = archive !== null;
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
      app.get(url, async (req, reply) =>
        reply
          .type("text/html; charset=utf-8")
          .header("cache-control", PAGE_CACHE)
          .send(withOrigin(body, origin(req), url)),
      );
    }
    const playerPage = versionAssets(read("players.html"), versions);
    app.get<{ Params: { id: string } }>("/players/:id", async (req, reply) => {
      if (!req.params.id) return reply.code(404).send({ error: "Not found." });
      return reply
        .type("text/html; charset=utf-8")
        .header("cache-control", PAGE_CACHE)
        .send(withOrigin(playerPage, origin(req), `/players/${encodeURIComponent(req.params.id)}`));
    });

    if (archive) {
      const body = archive;
      app.get(`/downloads/${MUSIC_MOD_ARCHIVE}`, async (_req, reply) =>
        reply
          .type("application/zip")
          .header("content-disposition", `attachment; filename="${MUSIC_MOD_ARCHIVE}"`)
          .header("cache-control", PAGE_CACHE)
          .send(body),
      );
    }

    for (const { path, type, body } of assets) {
      app.get(path, async (_req, reply) => reply.type(type).header("cache-control", ASSET_CACHE).send(body));
    }
  },
};

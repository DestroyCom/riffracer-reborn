import { createHash } from "node:crypto";
import { readFileSync } from "node:fs";
import type { ServerModule } from "../module.js";

const publicDir = new URL("./public/", import.meta.url);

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

function renderConnectPage(html: string, publicUrl: string | undefined): string {
  // JSON with "<" escaped: the value cannot break out of the <script> element.
  const value = JSON.stringify(publicUrl ?? "").replace(/</g, "\\u003c");
  return html.replace('/*PUBLIC_URL*/""', value);
}

/**
 * Website:
 * - `/`: project presentation;
 * - `/connect`: tool that patches ParseOctane.dll. The DLL is patched in the
 *   browser and never sent to the server.
 */
export const webModule: ServerModule = {
  name: "web",

  register(app, config) {
    const assets = Object.entries(ASSETS).map(([path, type]) => ({ path, type, body: read(path.slice(1)) }));
    const versions = Object.fromEntries(assets.map((a) => [a.path, hash(a.body)]));

    const pages: Record<string, string> = {
      "/": versionAssets(read("index.html"), versions),
      "/connect": renderConnectPage(versionAssets(read("connect.html"), versions), config.web.publicUrl),
    };

    for (const [url, body] of Object.entries(pages)) {
      app.get(url, async (_req, reply) =>
        reply.type("text/html; charset=utf-8").header("cache-control", PAGE_CACHE).send(body),
      );
    }
    for (const { path, type, body } of assets) {
      app.get(path, async (_req, reply) =>
        reply.type(`${type}; charset=utf-8`).header("cache-control", ASSET_CACHE).send(body),
      );
    }
  },
};

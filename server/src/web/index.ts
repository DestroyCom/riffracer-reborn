import { readFileSync } from "node:fs";
import type { ServerModule } from "../module.js";

const publicDir = new URL("./public/", import.meta.url);

function read(file: string): string {
  return readFileSync(new URL(file, publicDir), "utf8");
}

function renderConnectPage(publicUrl: string | undefined): string {
  // JSON with "<" escaped: the value cannot break out of the <script> element.
  const value = JSON.stringify(publicUrl ?? "").replace(/</g, "\\u003c");
  return read("connect.html").replace('/*PUBLIC_URL*/""', value);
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
    const pages: Record<string, { type: string; body: string }> = {
      "/": { type: "text/html", body: read("index.html") },
      "/connect": { type: "text/html", body: renderConnectPage(config.web.publicUrl) },
      "/style.css": { type: "text/css", body: read("style.css") },
      "/i18n.js": { type: "text/javascript", body: read("i18n.js") },
      "/patch-dll.js": { type: "text/javascript", body: read("patch-dll.js") },
    };

    for (const [url, { type, body }] of Object.entries(pages)) {
      app.get(url, async (_req, reply) => reply.type(`${type}; charset=utf-8`).send(body));
    }
  },
};

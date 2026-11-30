import { readFileSync } from "node:fs";
import type { ServerModule } from "../module.js";

const publicDir = new URL("./public/", import.meta.url);

function renderIndex(publicUrl: string | undefined): string {
  const html = readFileSync(new URL("index.html", publicDir), "utf8");
  // JSON + échappement de "<" : la valeur ne peut pas sortir de la balise <script>.
  const value = JSON.stringify(publicUrl ?? "").replace(/</g, "\\u003c");
  return html.replace('/*PUBLIC_URL*/""', value);
}

/**
 * Site web : page pour générer son ParseOctane.dll.
 * La modification du DLL se fait dans le navigateur, jamais sur le serveur.
 */
export const webModule: ServerModule = {
  name: "web",

  register(app, config) {
    const indexHtml = renderIndex(config.web.publicUrl);
    const patchJs = readFileSync(new URL("patch-dll.js", publicDir), "utf8");

    app.get("/", async (_req, reply) => reply.type("text/html; charset=utf-8").send(indexHtml));
    app.get("/patch-dll.js", async (_req, reply) =>
      reply.type("text/javascript; charset=utf-8").send(patchJs),
    );
  },
};

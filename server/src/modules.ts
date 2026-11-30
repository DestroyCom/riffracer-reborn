import type { ServerModule } from "./module.js";
import { parseModule } from "./parse/index.js";
import { webModule } from "./web/index.js";

/** Modules chargés par le serveur. Ajoute ici les nouveaux modules. */
export const modules: ServerModule[] = [parseModule, webModule];

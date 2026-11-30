import type { ServerModule } from "./module.js";
import { parseModule } from "./parse/index.js";
import { webModule } from "./web/index.js";

/** Modules loaded by the server. New modules are added to this list. */
export const modules: ServerModule[] = [parseModule, webModule];

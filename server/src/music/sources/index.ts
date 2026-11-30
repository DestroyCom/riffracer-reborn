import type { Config } from "../../config.js";
import type { MusicSource } from "../source.js";
import { JellyfinSource } from "./jellyfin.js";

/** Creates the music sources enabled by the configuration. New sources are added here. */
export function createSources(config: Config): MusicSource[] {
  const sources: MusicSource[] = [];
  if (config.music.jellyfin) sources.push(new JellyfinSource(config.music.jellyfin));
  return sources;
}

/**
 * A music source exposes a tree of folders and audio files.
 * The game mod shows this tree as a drive in the in-game file browser.
 *
 * Adding a source: implement MusicSource in `sources/<name>.ts`
 * and register it in `sources/index.ts`.
 */

export interface MusicEntry {
  /** Display name. Files include their extension (".mp3", ".flac"...). */
  name: string;
  kind: "folder" | "file";
  /** Opaque key, passed back to `list` (folders) or `open` (files). */
  key: string;
  /** File size in bytes, exact or estimated. */
  size?: number;
}

export interface AudioFile {
  body: ReadableStream<Uint8Array>;
  contentType: string;
  /** Exact size in bytes, when known. */
  size?: number;
}

export interface MusicSource {
  /** Name of the top-level folder of this source on the drive (for example "Jellyfin"). */
  name: string;
  /** Lists a folder. The root folder of the source has the key "". */
  list(folderKey: string): Promise<MusicEntry[]>;
  /** Opens a file returned by `list`. The audio format must match the file extension. */
  open(fileKey: string): Promise<AudioFile>;
}

/** Audio formats decoded by the game. */
export const GAME_FORMATS = ["mp3", "ogg", "flac", "wav"] as const;

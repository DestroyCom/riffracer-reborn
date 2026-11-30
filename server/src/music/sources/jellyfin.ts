import { GAME_FORMATS, type AudioFile, type MusicEntry, type MusicSource } from "../source.js";

export interface JellyfinConfig {
  url: string;
  apiKey: string;
  /** Jellyfin user whose library and playlists are exposed. */
  user: string;
}

/** Bitrate used when a track has to be transcoded to MP3. */
const TRANSCODE_BITRATE = 320_000;
/** Jellyfin durations are expressed in ticks of 100 ns. */
const TICKS_PER_SECOND = 10_000_000;

interface Item {
  Id: string;
  Name: string;
  Type?: string;
  Container?: string;
  IndexNumber?: number;
  ParentIndexNumber?: number;
  ProductionYear?: number;
  AlbumArtist?: string;
  Artists?: string[];
  RunTimeTicks?: number;
  MediaSources?: { Container?: string; Size?: number; MediaStreams?: { Type: string; Codec?: string }[] }[];
}

/**
 * Exposes a Jellyfin music library:
 *   Artists/<artist>/<album>/<NN - title>.<ext>
 *   Albums/<artist - album>/<NN - title>.<ext>
 *   Playlists/<playlist>/<artist - title>.<ext>
 *   Recently added/<artist - title>.<ext>
 *
 * Tracks in a format decoded by the game are served as-is; other formats are
 * transcoded to MP3 by Jellyfin.
 */
export class JellyfinSource implements MusicSource {
  readonly name = "Jellyfin";
  private userId?: Promise<string>;

  constructor(
    private readonly config: JellyfinConfig,
    private readonly fetchImpl: typeof fetch = fetch,
  ) {}

  async list(key: string): Promise<MusicEntry[]> {
    const [kind, id] = splitKey(key);
    switch (kind) {
      case "":
        return [
          { name: "Artists", kind: "folder", key: "artists" },
          { name: "Albums", kind: "folder", key: "albums" },
          { name: "Playlists", kind: "folder", key: "playlists" },
          { name: "Recently added", kind: "folder", key: "recent" },
        ];
      case "artists": {
        const items = await this.items("/Artists/AlbumArtists", { SortBy: "SortName" });
        return items.map((a) => ({ name: a.Name, kind: "folder", key: `artist:${a.Id}` }));
      }
      case "artist": {
        const items = await this.items("/Items", {
          IncludeItemTypes: "MusicAlbum",
          Recursive: "true",
          AlbumArtistIds: id,
          SortBy: "ProductionYear,SortName",
        });
        return items.map((a) => ({
          name: a.ProductionYear ? `${a.Name} (${a.ProductionYear})` : a.Name,
          kind: "folder",
          key: `album:${a.Id}`,
        }));
      }
      case "albums": {
        const items = await this.items("/Items", {
          IncludeItemTypes: "MusicAlbum",
          Recursive: "true",
          SortBy: "AlbumArtist,SortName",
        });
        return items.map((a) => ({
          name: a.AlbumArtist ? `${a.AlbumArtist} - ${a.Name}` : a.Name,
          kind: "folder",
          key: `album:${a.Id}`,
        }));
      }
      case "album": {
        const tracks = await this.items("/Items", {
          ParentId: id,
          IncludeItemTypes: "Audio",
          Recursive: "true",
          SortBy: "ParentIndexNumber,IndexNumber,SortName",
          Fields: "MediaSources",
        });
        const multiDisc = new Set(tracks.map((t) => t.ParentIndexNumber ?? 1)).size > 1;
        return tracks.map((t) => this.trackEntry(t, albumTrackName(t, multiDisc)));
      }
      case "playlists": {
        const items = await this.items("/Items", {
          IncludeItemTypes: "Playlist",
          Recursive: "true",
          SortBy: "SortName",
        });
        return items.map((p) => ({ name: p.Name, kind: "folder", key: `playlist:${p.Id}` }));
      }
      case "playlist": {
        const tracks = await this.items(`/Playlists/${encodeURIComponent(id)}/Items`, { Fields: "MediaSources" });
        return tracks.filter((t) => t.Type === undefined || t.Type === "Audio").map((t) => this.trackEntry(t, artistTitle(t)));
      }
      case "recent": {
        const tracks = await this.items("/Items", {
          IncludeItemTypes: "Audio",
          Recursive: "true",
          SortBy: "DateCreated",
          SortOrder: "Descending",
          Limit: "200",
          Fields: "MediaSources",
        });
        return tracks.map((t) => this.trackEntry(t, artistTitle(t)));
      }
      default:
        throw new Error(`unknown Jellyfin folder key: ${key}`);
    }
  }

  async open(key: string): Promise<AudioFile> {
    const [kind, id, format] = splitKey(key);
    if (kind !== "track" || !format) throw new Error(`unknown Jellyfin file key: ${key}`);

    const direct = format !== "mp3-transcoded";
    const path = direct
      ? `/Audio/${encodeURIComponent(id)}/stream`
      : `/Audio/${encodeURIComponent(id)}/stream.mp3`;
    const query: Record<string, string> = direct
      ? { static: "true" }
      : { audioCodec: "mp3", audioBitRate: String(TRANSCODE_BITRATE) };

    const res = await this.request(path, query);
    if (!res.body) throw new Error(`empty response from Jellyfin for ${path}`);
    const length = Number(res.headers.get("content-length"));
    return {
      body: res.body,
      contentType: direct ? contentTypeOf(format) : "audio/mpeg",
      size: Number.isFinite(length) && length > 0 ? length : undefined,
    };
  }

  private trackEntry(track: Item, baseName: string): MusicEntry {
    const media = track.MediaSources?.[0];
    const container = (media?.Container ?? track.Container ?? "").toLowerCase();
    const codec = media?.MediaStreams?.find((s) => s.Type === "Audio")?.Codec?.toLowerCase();
    const playable =
      (GAME_FORMATS as readonly string[]).includes(container) && (container !== "ogg" || codec === "vorbis");

    if (playable) {
      return { name: `${baseName}.${container}`, kind: "file", key: `track:${track.Id}:${container}`, size: media?.Size };
    }
    const seconds = (track.RunTimeTicks ?? 0) / TICKS_PER_SECOND;
    return {
      name: `${baseName}.mp3`,
      kind: "file",
      key: `track:${track.Id}:mp3-transcoded`,
      size: seconds > 0 ? Math.round((seconds * TRANSCODE_BITRATE) / 8) : undefined,
    };
  }

  private async items(path: string, query: Record<string, string>): Promise<Item[]> {
    const userId = await this.getUserId();
    const res = await this.request(path, { ...query, UserId: userId });
    const data = (await res.json()) as { Items?: Item[] };
    return data.Items ?? [];
  }

  private getUserId(): Promise<string> {
    this.userId ??= (async () => {
      const res = await this.request("/Users", {});
      const users = (await res.json()) as { Id: string; Name: string }[];
      const user = users.find((u) => u.Name.toLowerCase() === this.config.user.toLowerCase());
      if (!user) throw new Error(`Jellyfin user "${this.config.user}" not found`);
      return user.Id;
    })().catch((err) => {
      this.userId = undefined; // retry on the next request
      throw err;
    });
    return this.userId;
  }

  private async request(path: string, query: Record<string, string>): Promise<Response> {
    const url = new URL(this.config.url.replace(/\/+$/, "") + path);
    for (const [k, v] of Object.entries(query)) url.searchParams.set(k, v);
    const res = await this.fetchImpl(url, {
      headers: {
        Authorization: `MediaBrowser Client="Riff Racer Reborn", Device="Server", DeviceId="riffracer-reborn", Version="1.0", Token="${this.config.apiKey}"`,
      },
    });
    if (!res.ok) throw new Error(`Jellyfin ${path} returned HTTP ${res.status}`);
    return res;
  }
}

function splitKey(key: string): [string, string, string] {
  const [kind = "", id = "", format = ""] = key.split(":");
  return [kind, id, format];
}

function artistTitle(track: Item): string {
  const artist = track.Artists?.[0] ?? track.AlbumArtist;
  return artist ? `${artist} - ${track.Name}` : track.Name;
}

function albumTrackName(track: Item, multiDisc: boolean): string {
  if (track.IndexNumber === undefined) return track.Name;
  const number = String(track.IndexNumber).padStart(2, "0");
  return multiDisc ? `${track.ParentIndexNumber ?? 1}-${number} - ${track.Name}` : `${number} - ${track.Name}`;
}

function contentTypeOf(format: string): string {
  switch (format) {
    case "mp3":
      return "audio/mpeg";
    case "flac":
      return "audio/flac";
    case "ogg":
      return "audio/ogg";
    case "wav":
      return "audio/wav";
    default:
      return "application/octet-stream";
  }
}

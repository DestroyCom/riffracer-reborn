/**
 * Uploads to the Internet Archive through its S3-like API (https://archive.org/developers/ias3.html):
 * PUT https://s3.us.archive.org/<item>/<path>, "LOW <access>:<secret>" authorization.
 * The item is created by the first upload (x-archive-auto-make-bucket); its metadata
 * headers only apply then.
 */

export interface ArchiveOrgConfig {
  accessKey: string;
  secretKey: string;
  /** Item identifier (unique on archive.org). */
  item: string;
  /** Collection of the item (default: chosen by archive.org from the media type). */
  collection?: string;
}

export type Metadata = Record<string, string | string[]>;

export interface UploadOptions {
  contentType?: string;
  metadata?: Metadata;
  fetch?: typeof fetch;
  /** Waits between retries (tests replace it). */
  sleep?: (ms: number) => Promise<void>;
  retries?: number;
}

export const S3_ENDPOINT = "https://s3.us.archive.org";

export function itemUrl(item: string): string {
  return `https://archive.org/details/${encodeURIComponent(item)}`;
}

/** x-archive-metaNN-<key> headers; non-ASCII values are sent as uri(<percent-encoded>). */
export function metadataHeaders(metadata: Metadata): Record<string, string> {
  const headers: Record<string, string> = {};
  for (const [key, value] of Object.entries(metadata)) {
    const values = Array.isArray(value) ? value : [value];
    values.forEach((v, i) => {
      const name = `x-archive-meta${String(i + 1).padStart(2, "0")}-${key.replace(/_/g, "--")}`;
      headers[name] = /^[\x20-\x7e]*$/.test(v) ? v : `uri(${encodeURIComponent(v)})`;
    });
  }
  return headers;
}

const defaultSleep = (ms: number) => new Promise<void>((resolve) => setTimeout(resolve, ms));

export async function uploadFile(config: ArchiveOrgConfig, path: string, body: Buffer, options: UploadOptions = {}) {
  const doFetch = options.fetch ?? fetch;
  const sleep = options.sleep ?? defaultSleep;
  const retries = options.retries ?? 5;
  const url = `${S3_ENDPOINT}/${encodeURIComponent(config.item)}/${path.split("/").map(encodeURIComponent).join("/")}`;
  const metadata: Metadata = { ...(options.metadata ?? {}) };
  if (config.collection) metadata.collection = config.collection;
  const headers = {
    authorization: `LOW ${config.accessKey}:${config.secretKey}`,
    "content-type": options.contentType ?? "application/octet-stream",
    "x-archive-auto-make-bucket": "1",
    "x-archive-queue-derive": "0",
    "x-archive-size-hint": String(body.length),
    ...metadataHeaders(metadata),
  };
  for (let attempt = 0; ; attempt++) {
    const res = await doFetch(url, { method: "PUT", headers, body: new Uint8Array(body) });
    if (res.ok) return;
    const text = (await res.text()).slice(0, 500);
    // 503 SlowDown: the archive asks to come back later.
    if (res.status === 503 && attempt < retries) {
      await sleep(30_000 * (attempt + 1));
      continue;
    }
    throw new Error(`archive.org upload of ${path} failed: HTTP ${res.status} ${text}`);
  }
}

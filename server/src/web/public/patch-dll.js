// @ts-check
/**
 * Points ParseOctane.dll (Riff Racer) to another server.
 *
 * Plain JavaScript with no dependencies and no Node Buffer: the same file is
 * used by the server, the command-line script and the web page.
 *
 * The server address is a C string stored in a fixed 32-byte slot:
 * 31 characters at most, with no path and no trailing "/".
 */

export const MAX_URL_LENGTH = 31;
const SLOT_SIZE = MAX_URL_LENGTH + 1;

const KNOWN_URLS = [
  "https://parseapi.back4app.com",
  "http://riffapi.hobune.stream.",
  "http://127.000000000.0.1:5144",
];
const MARKER_BEFORE = ascii("system\0\0");
const MARKER_AFTER = ascii("User\0");

/**
 * @typedef {"invalid-url" | "url-too-long" | "unknown-file" | "unexpected-structure"} PatchErrorCode
 */

/** Error raised by this module. `code` allows callers to show a translated message. */
export class PatchError extends Error {
  /**
   * @param {PatchErrorCode} code
   * @param {string} message
   */
  constructor(code, message) {
    super(message);
    this.name = "PatchError";
    this.code = code;
  }
}

/**
 * Checks a server address.
 * @param {string} url
 * @returns {PatchError | null} the problem, or null when the address is valid
 */
export function checkUrl(url) {
  if (!/^https?:\/\/[A-Za-z0-9.-]+(:\d{1,5})?$/.test(url)) {
    return new PatchError(
      "invalid-url",
      `Invalid address "${url}": expected http://host or http://host:port, with no path and no trailing "/"`,
    );
  }
  if (url.length > MAX_URL_LENGTH) {
    return new PatchError(
      "url-too-long",
      `Address too long (${url.length} characters, maximum ${MAX_URL_LENGTH})`,
    );
  }
  return null;
}

/**
 * Returns a copy of the DLL pointing to `url`.
 * @param {Uint8Array} dll
 * @param {string} url
 * @returns {Uint8Array}
 * @throws {PatchError}
 */
export function patchDll(dll, url) {
  const error = checkUrl(url);
  if (error) throw error;

  const start = findSlot(dll);
  const out = new Uint8Array(dll);
  out.fill(0, start, start + SLOT_SIZE);
  out.set(ascii(url), start);
  return out;
}

/**
 * Reads the server address currently stored in the DLL.
 * @param {Uint8Array} dll
 * @returns {string}
 * @throws {PatchError}
 */
export function readDllUrl(dll) {
  const start = findSlot(dll);
  let end = start;
  while (end < start + SLOT_SIZE && dll[end] !== 0) end++;
  return String.fromCharCode(...dll.subarray(start, end));
}

/** @param {Uint8Array} dll */
function findSlot(dll) {
  for (const known of KNOWN_URLS) {
    const i = indexOf(dll, ascii(known + "\0"));
    if (i !== -1) return checkSlot(dll, i);
  }
  // Already patched DLL: the slot is located from the neighbouring strings.
  let before = indexOf(dll, MARKER_BEFORE);
  while (before !== -1) {
    const start = before + MARKER_BEFORE.length;
    if (startsWith(dll, ascii("http"), start)) return checkSlot(dll, start);
    before = indexOf(dll, MARKER_BEFORE, before + 1);
  }
  throw new PatchError("unknown-file", "Server address not found: this file is not a Riff Racer ParseOctane.dll");
}

/** @param {Uint8Array} dll @param {number} start */
function checkSlot(dll, start) {
  if (!startsWith(dll, MARKER_AFTER, start + SLOT_SIZE)) {
    throw new PatchError("unexpected-structure", "Unexpected DLL layout around the server address, patch cancelled");
  }
  return start;
}

/** @param {string} s */
function ascii(s) {
  return Uint8Array.from(s, (c) => c.charCodeAt(0));
}

/** @param {Uint8Array} haystack @param {Uint8Array} needle @param {number} at */
function startsWith(haystack, needle, at) {
  if (at < 0 || at + needle.length > haystack.length) return false;
  for (let j = 0; j < needle.length; j++) if (haystack[at + j] !== needle[j]) return false;
  return true;
}

/** @param {Uint8Array} haystack @param {Uint8Array} needle @param {number} [from] */
function indexOf(haystack, needle, from = 0) {
  const first = needle[0];
  for (let i = haystack.indexOf(first, from); i !== -1; i = haystack.indexOf(first, i + 1)) {
    if (startsWith(haystack, needle, i)) return i;
  }
  return -1;
}

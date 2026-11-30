// @ts-check
/**
 * Fait pointer ParseOctane.dll (Riff Racer) vers un autre serveur.
 *
 * JavaScript pur (sans dépendance, sans Buffer) : le même fichier est utilisé
 * par le serveur, le script en ligne de commande et la page web.
 *
 * L'adresse est une chaîne C stockée dans un emplacement fixe de 32 octets :
 * 31 caractères au maximum, sans chemin ni "/" final.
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
 * Vérifie une adresse et renvoie un message d'erreur, ou null si elle est valide.
 * @param {string} url
 * @returns {string | null}
 */
export function validateUrl(url) {
  if (!/^https?:\/\/[A-Za-z0-9.-]+(:\d{1,5})?$/.test(url)) {
    return `Adresse invalide "${url}" : attendu http://hote ou http://hote:port, sans chemin ni "/" final`;
  }
  if (url.length > MAX_URL_LENGTH) {
    return `Adresse trop longue (${url.length} caractères, maximum ${MAX_URL_LENGTH})`;
  }
  return null;
}

/**
 * Renvoie une copie du DLL pointant vers `url`. Lève une erreur si c'est impossible.
 * @param {Uint8Array} dll
 * @param {string} url
 * @returns {Uint8Array}
 */
export function patchDll(dll, url) {
  const error = validateUrl(url);
  if (error) throw new Error(error);

  const start = findSlot(dll);
  const out = new Uint8Array(dll);
  out.fill(0, start, start + SLOT_SIZE);
  out.set(ascii(url), start);
  return out;
}

/**
 * Lit l'adresse actuellement configurée dans le DLL.
 * @param {Uint8Array} dll
 * @returns {string}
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
  // DLL déjà patché : on retrouve l'emplacement grâce aux chaînes voisines.
  let before = indexOf(dll, MARKER_BEFORE);
  while (before !== -1) {
    const start = before + MARKER_BEFORE.length;
    if (startsWith(dll, ascii("http"), start)) return checkSlot(dll, start);
    before = indexOf(dll, MARKER_BEFORE, before + 1);
  }
  throw new Error("Adresse du serveur introuvable : ce fichier n'est pas un ParseOctane.dll de Riff Racer");
}

/** @param {Uint8Array} dll @param {number} start */
function checkSlot(dll, start) {
  if (!startsWith(dll, MARKER_AFTER, start + SLOT_SIZE)) {
    throw new Error("Structure du DLL inattendue autour de l'adresse du serveur, modification annulée");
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

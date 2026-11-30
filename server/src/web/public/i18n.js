// Translation helper shared by every page.
//
// Each page declares `const STRINGS = { en: {...}, fr: {...} }` and calls
// `setupI18n(STRINGS, { onChange })`. Elements receive their text through:
//   data-i18n="key"            → textContent
//   data-i18n-html="key"       → innerHTML (trusted strings from STRINGS only)
//   data-i18n-attr="attr:key"  → attribute value; several pairs separated by ";"
// The key "page.title" sets document.title.
// Buttons with data-lang="en|fr" switch the language; the choice is stored in
// localStorage and shared by every page.

const STORAGE_KEY = "riffracer-reborn.lang";
const SUPPORTED = ["en", "fr"];
const FALLBACK = "en";

function readStored() {
  try {
    const value = localStorage.getItem(STORAGE_KEY);
    return SUPPORTED.includes(value) ? value : null;
  } catch {
    return null;
  }
}

function store(lang) {
  try {
    localStorage.setItem(STORAGE_KEY, lang);
  } catch {
    // Storage unavailable (private mode, blocked): the choice lasts for this page only.
  }
}

function detect() {
  const stored = readStored();
  if (stored) return stored;
  const candidates = navigator.languages?.length ? navigator.languages : [navigator.language || FALLBACK];
  for (const candidate of candidates) {
    const base = String(candidate).toLowerCase().split("-")[0];
    if (SUPPORTED.includes(base)) return base;
  }
  return FALLBACK;
}

/**
 * @param {Record<string, Record<string, string>>} strings
 * @param {{ onChange?: (lang: string, t: Function) => void }} [options]
 */
export function setupI18n(strings, { onChange } = {}) {
  let lang = detect();

  /** Translate a key; "{name}" placeholders are replaced by vars.name. */
  function t(key, vars) {
    let text = strings[lang]?.[key] ?? strings[FALLBACK]?.[key] ?? key;
    if (vars) {
      text = text.replace(/\{(\w+)\}/g, (match, name) => (name in vars ? String(vars[name]) : match));
    }
    return text;
  }

  function apply() {
    document.documentElement.lang = lang;

    for (const el of document.querySelectorAll("[data-i18n]")) {
      el.textContent = t(el.dataset.i18n);
    }
    for (const el of document.querySelectorAll("[data-i18n-html]")) {
      el.innerHTML = t(el.dataset.i18nHtml);
    }
    for (const el of document.querySelectorAll("[data-i18n-attr]")) {
      for (const pair of el.dataset.i18nAttr.split(";")) {
        const [attr, key] = pair.split(":").map((part) => part.trim());
        if (attr && key) el.setAttribute(attr, t(key));
      }
    }

    const title = strings[lang]?.["page.title"] ?? strings[FALLBACK]?.["page.title"];
    if (title) document.title = title;

    for (const button of document.querySelectorAll("[data-lang]")) {
      button.setAttribute("aria-pressed", String(button.dataset.lang === lang));
    }

    onChange?.(lang, t);
  }

  function setLang(next) {
    if (!SUPPORTED.includes(next) || next === lang) return;
    lang = next;
    store(next);
    apply();
  }

  for (const button of document.querySelectorAll("[data-lang]")) {
    button.addEventListener("click", () => setLang(button.dataset.lang));
  }

  // Another tab changed the language: follow it.
  window.addEventListener("storage", (event) => {
    if (event.key === STORAGE_KEY && SUPPORTED.includes(event.newValue) && event.newValue !== lang) {
      lang = event.newValue;
      apply();
    }
  });

  apply();

  return {
    t,
    setLang,
    get lang() {
      return lang;
    },
  };
}

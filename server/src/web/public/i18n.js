// @ts-check
/**
 * Minimal translation helper shared by the website pages.
 *
 * - `data-i18n="key"`: sets the element text.
 * - `data-i18n-html="key"`: sets the element HTML (trusted strings only).
 * - `[data-lang]` buttons switch the language.
 * The language is taken from localStorage, then from the browser, then defaults to English.
 */

/**
 * @template {Record<string, any>} T
 * @param {{ en: T } & Record<string, T>} strings
 * @param {(t: T, lang: string) => void} [onRender] called after each render
 * @returns {{ t: () => T, render: () => void }}
 */
export function initI18n(strings, onRender) {
  let saved = null;
  try {
    saved = localStorage.getItem("lang");
  } catch {}
  let lang =
    saved && strings[saved]
      ? saved
      : strings[navigator.language?.slice(0, 2).toLowerCase()]
        ? navigator.language.slice(0, 2).toLowerCase()
        : "en";

  const t = () => strings[lang];

  function render() {
    const s = t();
    document.documentElement.lang = lang;
    for (const el of document.querySelectorAll("[data-i18n]")) {
      el.textContent = s[/** @type {HTMLElement} */ (el).dataset.i18n ?? ""];
    }
    for (const el of document.querySelectorAll("[data-i18n-html]")) {
      el.innerHTML = s[/** @type {HTMLElement} */ (el).dataset.i18nHtml ?? ""];
    }
    for (const el of document.querySelectorAll("[data-lang]")) {
      el.setAttribute("aria-pressed", String(/** @type {HTMLElement} */ (el).dataset.lang === lang));
    }
    if (s.pageTitle) document.title = s.pageTitle;
    onRender?.(s, lang);
  }

  for (const el of document.querySelectorAll("[data-lang]")) {
    el.addEventListener("click", () => {
      lang = /** @type {HTMLElement} */ (el).dataset.lang ?? "en";
      try {
        localStorage.setItem("lang", lang);
      } catch {}
      render();
    });
  }

  render();
  return { t, render };
}

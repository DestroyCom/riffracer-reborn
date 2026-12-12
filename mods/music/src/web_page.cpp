// The settings page served by web.cpp: one HTML document, in English, or French with the
// EN/FR switch of the top bar (chosen from the browser language at first, then remembered).
// Its only outside resource is the Satoshi font from the Fontshare CDN (system-ui when
// offline). Top bar and title as on the project web site (server/src/web/public); controls
// after the design system (design-system/: tokens.css, shadcn/ui components, vouvoiement,
// infinitive button labels), in plain CSS. Kept ASCII: accents are \u escapes in the script.

namespace mod::web {

extern const char* const kPage;
const char* const kPage = R"PAGE(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="color-scheme" content="dark light">
<title>Riff Racer Reborn - Music settings</title>
<link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 28 28'%3E%3Crect width='28' height='28' rx='7' fill='%2314000C'/%3E%3Cpath d='M5 14h3l2-6 3 12 3-9 2 3h5' fill='none' stroke='%23FF3DFF' stroke-width='2.4' stroke-linecap='round' stroke-linejoin='round'/%3E%3C/svg%3E">
<link rel="stylesheet" href="https://api.fontshare.com/v2/css?f[]=satoshi@400,500,600,700,900&amp;display=swap">
<style>
:root{--background:#14000c;--foreground:#fff0fc;--card:#200014;--primary:#ff3dff;--primary-foreground:#14000c;--secondary:#3c0030;--secondary-foreground:#fff0fc;--muted:#2a001e;--muted-foreground:#c9a3bf;--accent:#3c0030;--destructive:#ff5a70;--success:#2fd08a;--warning:#ff6316;--border:#3c0030;--input:#9a4a8a;--ring:#32cdd5;--glow-magenta:0 0 0 1px rgb(255 61 255/.6),0 0 24px 0 rgb(255 61 255/.45);--shadow-xs:0 1px 2px 0 rgb(0 0 0/.05);--shadow-sm:0 1px 3px 0 rgb(0 0 0/.1),0 1px 2px -1px rgb(0 0 0/.1);--radius-md:6px;--radius-lg:8px;--radius-xl:12px;--font:"Satoshi",system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
@media (prefers-color-scheme:light){:root{--background:#fff7fd;--foreground:#200014;--card:#fff;--primary:#a200a2;--primary-foreground:#fff;--secondary:#f7ddf0;--secondary-foreground:#3c0030;--muted:#f6e6f1;--muted-foreground:#7a3a6c;--accent:#f7ddf0;--destructive:#c8102e;--success:#0e7a4a;--warning:#b23c00;--border:#eed3e7;--input:#a0628f;--ring:#0b7c84;--glow-magenta:0 0 0 1px rgb(162 0 162/.5),0 0 16px 0 rgb(162 0 162/.25)}}
*{box-sizing:border-box}
body{margin:0;background:var(--background);color:var(--foreground);font:400 16px/1.5 var(--font)}
h1,h2,h3,p{margin:0}
.container{width:100%;max-width:1120px;margin-inline:auto;padding-inline:1.5rem}
.topbar{border-bottom:1px solid var(--border)}
.topbar__inner{display:flex;flex-wrap:wrap;align-items:center;column-gap:1.5rem;row-gap:.5rem;min-height:64px;padding-block:.75rem}
.brand{display:inline-flex;align-items:center;gap:10px;min-height:44px;margin-right:auto;font-weight:700}
.brand svg{flex-shrink:0}
.brand .frame{stroke:var(--input)}
.brand .wave{stroke:var(--primary)}
.lang{display:inline-flex;gap:2px;padding:3px;border:1px solid var(--border);border-radius:var(--radius-lg)}
.lang button{min-width:44px;height:36px;border:0;border-radius:5px;background:transparent;color:var(--muted-foreground);font:600 13px/1 var(--font);cursor:pointer}
.lang button:hover{color:var(--foreground)}
.lang button[aria-pressed="true"]{background:var(--foreground);color:var(--background)}
main{display:grid;gap:2rem;padding-block:4rem 5rem}
.hero{display:flex;flex-direction:column;gap:1.25rem}
.eyebrow{font-size:12px;line-height:1rem;font-weight:600;letter-spacing:.08em;text-transform:uppercase;color:var(--muted-foreground)}
.hero__title{font-size:2.75rem;line-height:1.06;font-weight:800;letter-spacing:-.01em}
.lead{font-size:1.25rem;line-height:1.5;color:var(--muted-foreground);max-width:36em}
.card{background:var(--card);border:1px solid var(--border);border-radius:var(--radius-xl);box-shadow:var(--shadow-sm);padding:1.5rem;display:grid;gap:1rem;font-size:14px;line-height:20px}
.card h2{font:700 20px/28px var(--font)}
.card h3{font:600 16px/24px var(--font);margin-top:.5rem}
.desc{color:var(--muted-foreground);margin-top:-.5rem}
.label{display:block;font:500 14px/14px var(--font);margin:0 0 .5rem}
.input{width:100%;height:2.25rem;font:400 14px/20px var(--font);color:var(--foreground);background:transparent;border:1px solid var(--input);border-radius:var(--radius-md);box-shadow:var(--shadow-xs);padding:.25rem .75rem}
.input::placeholder{color:var(--muted-foreground)}
.input:disabled{opacity:.5;cursor:not-allowed}
.row{display:flex;gap:.5rem;align-items:center;flex-wrap:wrap}
.row .input{flex:1 1 16rem;width:auto}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(15rem,1fr));gap:1rem}
.btn{display:inline-flex;align-items:center;justify-content:center;gap:.5rem;height:2.25rem;padding:0 1rem;font:500 14px/14px var(--font);border-radius:var(--radius-md);border:1px solid var(--input);background:var(--background);color:var(--foreground);box-shadow:var(--shadow-xs);cursor:pointer;white-space:nowrap}
.btn:hover{background:var(--accent)}
.btn--default{background:var(--primary);border-color:var(--primary);color:var(--primary-foreground)}
.btn--default:hover{background:var(--primary);opacity:.9}
.btn--glow{box-shadow:var(--glow-magenta)}
.btn--ghost{border-color:transparent;background:transparent;box-shadow:none}
.btn--sm{height:2rem;padding:0 .75rem}
.btn:disabled{opacity:.5;cursor:not-allowed;box-shadow:none}
:focus-visible{outline:3px solid color-mix(in srgb,var(--ring) 70%,transparent);outline-offset:2px}
.switch-row{display:flex;align-items:center;gap:.75rem;font:500 14px/14px var(--font);cursor:pointer}
.switch{appearance:none;flex:none;width:2rem;height:1.15rem;border-radius:9999px;background:var(--input);position:relative;cursor:pointer;margin:0;transition:background .15s}
.switch::after{content:"";position:absolute;top:2px;left:2px;width:calc(1.15rem - 4px);height:calc(1.15rem - 4px);border-radius:9999px;background:var(--background);transition:transform .15s}
.switch:checked{background:var(--primary)}
.switch:checked::after{transform:translateX(calc(2rem - 1.15rem))}
.msg{border-radius:var(--radius-lg);padding:.75rem 1rem;border:1px solid var(--border);white-space:pre-line}
.msg:empty{display:none}
.msg--ok{border-color:var(--success);color:var(--success)}
.msg--error{border-color:var(--destructive);color:var(--destructive)}
.msg--info{border-color:var(--ring);color:var(--ring)}
.msg--warning{border-color:var(--warning);color:var(--warning)}
ul.list{list-style:none;margin:0;padding:0}
ul.list li{display:flex;gap:.75rem;align-items:center;justify-content:space-between;padding:.5rem 0;border-top:1px solid var(--border)}
ul.list li:first-child{border-top:0}
ul.list li>span:first-child{overflow-wrap:anywhere}
.empty{border:1px dashed var(--border);border-radius:var(--radius-lg);padding:1.5rem;text-align:center;color:var(--muted-foreground)}
ol.results{margin:0;padding:0;list-style:none;display:grid;gap:.25rem}
ol.results li{display:flex;justify-content:space-between;gap:1rem;padding:.5rem .75rem;border-radius:var(--radius-md);background:var(--muted)}
ol.results .meta{font-size:12px;line-height:16px;color:var(--muted-foreground);white-space:nowrap;font-variant-numeric:tabular-nums}
.muted{color:var(--muted-foreground)}
.footer{border-top:1px solid var(--border);color:var(--muted-foreground);font-size:14px;line-height:1.43}
.footer__inner{padding-block:2rem 2.5rem}
.footer a{color:var(--foreground);text-decoration:underline;text-underline-offset:3px}
.footer a:hover{color:var(--primary)}
[hidden]{display:none!important}
@media (max-width:640px){.container{padding-inline:1.25rem}main{padding-block:2.5rem 4rem}.hero__title{font-size:2.25rem}}
@media (prefers-reduced-motion:reduce){*{transition:none!important}}
</style>
</head>
<body>
<header class="topbar">
<div class="container topbar__inner">
<span class="brand"><svg width="28" height="28" viewBox="0 0 28 28" fill="none" aria-hidden="true"><rect class="frame" x="0.5" y="0.5" width="27" height="27" rx="7"/><path class="wave" d="M5 14h3l2-6 3 12 3-9 2 3h5" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/></svg><span>Riff Racer Reborn</span></span>
<div class="lang" role="group" id="lang" aria-label="Language">
<button type="button" data-lang="en" lang="en" aria-pressed="true">EN</button>
<button type="button" data-lang="fr" lang="fr" aria-pressed="false">FR</button>
</div>
</div>
</header>
<main class="container" id="main">
<section class="hero" aria-labelledby="page-title">
<p class="eyebrow" data-t="eyebrow"></p>
<h1 class="hero__title" id="page-title" data-t="title"></h1>
<p class="lead" data-t="lead"></p>
</section>

<section class="card" id="search-card" aria-labelledby="search-title">
<h2 id="search-title" data-t="searchTitle"></h2>
<p class="desc" data-t="searchHint"></p>
<p class="msg msg--warning" id="search-off" data-t="searchOff" hidden></p>
<form class="row" id="search-form">
<input class="input" type="search" id="query" autocomplete="off" required aria-labelledby="search-title">
<button class="btn btn--default btn--glow" type="submit" id="search-go" data-t="search"></button>
</form>
<p class="msg" id="search-status" role="status"></p>
<ol class="results" id="search-results"></ol>
</section>

<section class="card" aria-labelledby="yt-title">
<h2 id="yt-title">YouTube</h2>
<p class="desc" data-t="ytHint"></p>
<label class="switch-row"><input class="switch" type="checkbox" role="switch" id="yt-enabled"> <span data-t="ytEnable"></span></label>
<div class="row"><span id="tools-line" class="muted"></span><button class="btn btn--sm" type="button" id="tools-btn"></button></div>
<p class="msg" id="tools-status" role="status"></p>
<h3 data-t="saved"></h3>
<ul class="list" id="searches"></ul>
<p class="empty" id="no-searches" data-t="noSearches"></p>
<h3 data-t="playlists"></h3>
<ul class="list" id="playlists"></ul>
<form class="row" id="playlist-form">
<input class="input" type="url" id="playlist-url" autocomplete="off" aria-labelledby="playlist-label" placeholder="https://www.youtube.com/playlist?list=...">
<button class="btn" type="submit" data-t="add"></button>
</form>
<span id="playlist-label" hidden data-t="playlistUrl"></span>
<p class="msg" id="yt-status" role="status"></p>
</section>

<section class="card" aria-labelledby="jf-title">
<h2 id="jf-title" data-t="jfTitle"></h2>
<p class="desc" data-t="jfHint"></p>
<div class="grid">
<div><label class="label" for="jf-url" data-t="address"></label><input class="input" type="url" id="jf-url" placeholder="http://192.168.1.20:8096" autocomplete="off"></div>
<div><label class="label" for="jf-user" data-t="user"></label><input class="input" type="text" id="jf-user" autocomplete="off"></div>
<div><label class="label" for="jf-password" data-t="password"></label><input class="input" type="password" id="jf-password" autocomplete="off"></div>
<div><label class="label" for="jf-key" data-t="apiKey"></label><input class="input" type="password" id="jf-key" autocomplete="off"></div>
</div>
<h3 data-t="srvTitle"></h3>
<p class="desc" data-t="srvHint"></p>
<div class="grid">
<div><label class="label" for="srv-url" data-t="address"></label><input class="input" type="url" id="srv-url" placeholder="http://riff.example.com" autocomplete="off"></div>
<div><label class="label" for="srv-token" data-t="token"></label><input class="input" type="password" id="srv-token" autocomplete="off"></div>
</div>
<div class="row">
<button class="btn btn--default" type="button" id="sources-save" data-t="save"></button>
<button class="btn" type="button" id="sources-test" data-t="test"></button>
</div>
<p class="msg" id="sources-status" role="status"></p>
</section>
</main>
<footer class="footer">
<div class="container footer__inner">
<p><span data-t="madeBy"></span> <a href="http://portfolio.stroyco.eu/" target="_blank" rel="noopener noreferrer">StroyCo</a> &middot; <a href="https://github.com/DestroyCom/riffracer-reborn" target="_blank" rel="noopener noreferrer" data-t="sourceCode"></a></p>
</div>
</footer>
<script>
"use strict";
const STRINGS = {
  en: {
    pageTitle: "Riff Racer Reborn - Music settings",
    eyebrow: "Music mod \u00b7 this PC only", title: "Music settings",
    lead: "Settings apply to the game without a restart. This page can stay open while you play.",
    searchTitle: "Search YouTube",
    searchHint: "Type words, or paste the link of a YouTube video or playlist. Every search is saved and shows up in the game as a folder of R:\\YouTube\\Search, with the first 20 videos; a playlist goes to R:\\YouTube\\Playlists.",
    queryPlaceholder: "Words or YouTube link",
    search: "Search", searching: "Searching\u2026",
    inGame: "In the game: ", noResult: "No result.",
    searchOff: "YouTube is off. Turn on \u201cShow R:\\YouTube in the game\u201d below.",
    notYoutube: "This link is not a YouTube address.",
    ytHint: "Fetches songs from YouTube with yt-dlp, against YouTube's terms of service. Off by default: your choice.",
    ytEnable: "Show R:\\YouTube in the game",
    toolsNone: "Tools: not installed (about 100 MB)", toolsVersion: "Tools: yt-dlp ", toolsBusy: "Installing or updating\u2026",
    install: "Install", update: "Update",
    saved: "Saved searches", noSearches: "No saved search yet.",
    playlists: "Playlists", playlistUrl: "Playlist address", add: "Add", remove: "Remove", show: "Show",
    badPlaylist: "Not a playlist address: it must contain \u201clist=\u201d.",
    video: "Video ",
    jfTitle: "Jellyfin server", jfHint: "Shown as R:\\Jellyfin. Fill in the password or an API key.",
    address: "Address", user: "User", password: "Password", apiKey: "API key (optional)",
    srvTitle: "Riff Racer Reborn server (optional)", srvHint: "Music shared by the server, if it offers some.", token: "Music token",
    save: "Save", test: "Test", testing: "Testing\u2026", savedOk: "Settings saved.",
    nothing: "Nothing to test: fill in an address and a user, or a server address and a token.",
    artists: "artists", folders: "folders", ok: "OK", server: "Server", fetched: "Downloaded", colon: ": ",
    offline: "The game does not answer: this page only works while Riff Racer is running.",
    madeBy: "Made by", sourceCode: "Source code on GitHub"
  },
  fr: {
    pageTitle: "Riff Racer Reborn - R\u00e9glages musique",
    eyebrow: "Mod musique \u00b7 sur ce PC uniquement", title: "R\u00e9glages musique",
    lead: "Les r\u00e9glages s'appliquent au jeu sans le red\u00e9marrer. Vous pouvez garder cette page ouverte pendant la partie.",
    searchTitle: "Rechercher sur YouTube",
    searchHint: "Saisissez des mots-cl\u00e9s, ou collez le lien d'une vid\u00e9o ou d'une playlist YouTube. Chaque recherche est enregistr\u00e9e et appara\u00eet dans le jeu comme dossier de R:\\YouTube\\Search, avec les 20 premi\u00e8res vid\u00e9os ; une playlist va dans R:\\YouTube\\Playlists.",
    queryPlaceholder: "Mots-cl\u00e9s ou lien YouTube",
    search: "Rechercher", searching: "Recherche en cours\u2026",
    inGame: "Dans le jeu : ", noResult: "Aucun r\u00e9sultat.",
    searchOff: "YouTube est d\u00e9sactiv\u00e9. Activez \u00ab Afficher R:\\YouTube dans le jeu \u00bb ci-dessous.",
    notYoutube: "Ce lien n'est pas une adresse YouTube.",
    ytHint: "R\u00e9cup\u00e8re des morceaux sur YouTube avec yt-dlp, contre les conditions d'utilisation de YouTube. D\u00e9sactiv\u00e9 par d\u00e9faut : \u00e0 vous de choisir.",
    ytEnable: "Afficher R:\\YouTube dans le jeu",
    toolsNone: "Outils : non install\u00e9s (environ 100 Mo)", toolsVersion: "Outils : yt-dlp ", toolsBusy: "Installation ou mise \u00e0 jour en cours\u2026",
    install: "Installer", update: "Mettre \u00e0 jour",
    saved: "Recherches enregistr\u00e9es", noSearches: "Aucune recherche enregistr\u00e9e pour l'instant.",
    playlists: "Playlists", playlistUrl: "Adresse de playlist", add: "Ajouter", remove: "Retirer", show: "Afficher",
    badPlaylist: "Ce n'est pas une adresse de playlist : elle doit contenir \u00ab list= \u00bb.",
    video: "Video ",
    jfTitle: "Serveur Jellyfin", jfHint: "Affich\u00e9 dans R:\\Jellyfin. Renseignez le mot de passe ou une cl\u00e9 d'API.",
    address: "Adresse", user: "Utilisateur", password: "Mot de passe", apiKey: "Cl\u00e9 d'API (facultatif)",
    srvTitle: "Serveur Riff Racer Reborn (facultatif)", srvHint: "Musique partag\u00e9e par le serveur, s'il en propose.", token: "Jeton musique",
    save: "Enregistrer", test: "Tester", testing: "Test en cours\u2026", savedOk: "R\u00e9glages enregistr\u00e9s.",
    nothing: "Rien \u00e0 tester : renseignez une adresse et un utilisateur, ou une adresse de serveur et un jeton.",
    artists: "artistes", folders: "dossiers", ok: "OK", server: "Serveur", fetched: "T\u00e9l\u00e9charg\u00e9", colon: " : ",
    offline: "Le jeu ne r\u00e9pond pas : cette page fonctionne uniquement pendant que Riff Racer est lanc\u00e9.",
    madeBy: "R\u00e9alis\u00e9 par", sourceCode: "Code source sur GitHub"
  }
};
// Same storage key as the project web site; English unless French is chosen or preferred.
const LANG_KEY = "riffracer-reborn.lang";
function detectLang() {
  try { const v = localStorage.getItem(LANG_KEY); if (v === "en" || v === "fr") return v; } catch (e) { }
  for (const c of (navigator.languages && navigator.languages.length ? navigator.languages : [navigator.language || "en"])) {
    const base = String(c).toLowerCase().split("-")[0];
    if (base === "en" || base === "fr") return base;
  }
  return "en";
}
let lang = detectLang(), T = STRINGS[lang];
const $ = id => document.getElementById(id);
let state = null, drive = "R", polling = null, shown = null;

function applyLang() {
  T = STRINGS[lang];
  document.documentElement.lang = lang;
  document.title = T.pageTitle;
  document.querySelectorAll("[data-t]").forEach(e => { e.textContent = T[e.dataset.t]; });
  $("query").placeholder = T.queryPlaceholder;
  $("lang").setAttribute("aria-label", lang === "fr" ? "Langue" : "Language");
  document.querySelectorAll("[data-lang]").forEach(b => b.setAttribute("aria-pressed", String(b.dataset.lang === lang)));
  for (const id of ["search-status", "tools-status", "yt-status", "sources-status"]) show($(id), "", "");
  if (state) render(false);
  if (shown) showResults(shown.key, shown.r);
}
document.querySelectorAll("[data-lang]").forEach(b => b.addEventListener("click", () => {
  if (b.dataset.lang === lang) return;
  lang = b.dataset.lang;
  try { localStorage.setItem(LANG_KEY, lang); } catch (e) { }
  applyLang();
}));

function show(el, text, kind) {
  el.textContent = text || "";
  el.className = "msg" + (kind ? " msg--" + kind : "");
}

const ERRORS = { "not a playlist address": "badPlaylist", "not a YouTube address": "notYoutube" };
async function api(method, path, body) {
  const headers = { "X-Riff-Reborn": "1" };
  if (body !== undefined) headers["Content-Type"] = "application/json";
  let r;
  try {
    r = await fetch(path, { method, headers, body: body === undefined ? undefined : JSON.stringify(body) });
  } catch (e) {
    throw new Error(T.offline);
  }
  let data = {};
  try { data = await r.json(); } catch (e) { }
  if (!r.ok) throw new Error(ERRORS[data.error] ? T[ERRORS[data.error]] : (data.error || ("HTTP " + r.status)));
  return data;
}

function li(text, buttons) {
  const item = document.createElement("li");
  const span = document.createElement("span");
  span.textContent = text;
  item.appendChild(span);
  const group = document.createElement("span");
  group.className = "row";
  for (const [label, action, ghost] of buttons) {
    const b = document.createElement("button");
    b.type = "button";
    b.className = "btn btn--sm" + (ghost ? " btn--ghost" : "");
    b.textContent = label;
    b.addEventListener("click", action);
    group.appendChild(b);
  }
  item.appendChild(group);
  return item;
}

function render(fields) {
  drive = state.drive;
  if (fields) {
    $("jf-url").value = state.jellyfin.url; $("jf-user").value = state.jellyfin.user;
    $("jf-password").value = state.jellyfin.password; $("jf-key").value = state.jellyfin.apiKey;
    $("srv-url").value = state.server.url; $("srv-token").value = state.server.token;
  }
  const yt = state.youtube;
  $("yt-enabled").checked = yt.enabled;
  $("search-off").hidden = yt.enabled;
  $("search-go").disabled = !yt.enabled;
  $("query").disabled = !yt.enabled;
  const searches = $("searches");
  searches.textContent = "";
  for (const q of yt.searches) {
    searches.appendChild(li(q, [[T.show, () => results("s/q/" + q)],
      [T.remove, () => saveYoutube({ searches: yt.searches.filter(x => x !== q) }), true]]));
  }
  $("no-searches").hidden = yt.searches.length > 0;
  const playlists = $("playlists");
  playlists.textContent = "";
  for (const url of yt.playlists) {
    playlists.appendChild(li(url, [[T.show, () => results("p/" + url)],
      [T.remove, () => saveYoutube({ playlists: yt.playlists.filter(x => x !== url) }), true]]));
  }
  const tools = state.tools;
  $("tools-line").textContent = tools.installed ? T.toolsVersion + tools.version : T.toolsNone;
  $("tools-btn").textContent = tools.installed ? T.update : T.install;
  $("tools-btn").disabled = tools.busy;
  if (tools.busy) show($("tools-status"), T.toolsBusy, "info");
  else show($("tools-status"), tools.message, tools.message ? "error" : "");
}

async function load(fields) {
  state = await api("GET", "/api/state");
  render(fields);
  if (state.tools.busy) setTimeout(() => load(false).catch(() => { }), 1500);
}

async function saveYoutube(change) {
  const yt = Object.assign({ enabled: state.youtube.enabled, searches: state.youtube.searches, playlists: state.youtube.playlists }, change);
  try {
    state = await api("POST", "/api/youtube", yt);
    render(false);
    show($("yt-status"), "", "");
    return true;
  } catch (e) {
    show($("yt-status"), e.message, "error");
    return false;
  }
}

function duration(s) {
  return s > 0 ? Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0") : "";
}

// Folder of the game where a search, video link or playlist shows up.
function folderOf(key, r) {
  if (key.startsWith("p/")) return drive + ":\\YouTube\\Playlists\\" + (r.title || key.slice(2));
  const query = key.slice(4);
  const video = /^(https?:\/\/)?([a-z]+\.)?(youtube\.com|youtu\.be)\//i.test(query);
  const id = video ? (query.match(/[?&]v=([\w-]+)/) || [])[1] : "";
  return drive + ":\\YouTube\\Search\\" + (video ? (r.title || T.video + id) : query);
}

function showResults(key, r) {
  shown = { key, r };
  const status = $("search-status"), list = $("search-results");
  show(status, (r.videos.length ? "" : T.noResult + "\n") + T.inGame + folderOf(key, r), r.videos.length ? "ok" : "info");
  list.textContent = "";
  for (const v of r.videos) {
    const item = document.createElement("li");
    const name = document.createElement("span");
    name.textContent = (v.channel ? v.channel + " - " : "") + v.title;
    item.appendChild(name);
    const meta = document.createElement("span");
    meta.className = "meta";
    meta.textContent = (v.fetched ? T.fetched + " \u00b7 " : "") + duration(v.duration);
    item.appendChild(meta);
    list.appendChild(item);
  }
}

// Shows the results of a search or playlist, asking again while they are fetched.
async function results(key, first) {
  clearTimeout(polling);
  shown = null;
  const status = $("search-status"), list = $("search-results");
  if (!first) { list.textContent = ""; show(status, T.searching, "info"); }
  let r = first;
  try {
    if (!r) r = await api("GET", "/api/youtube/results?key=" + encodeURIComponent(key));
  } catch (e) { show(status, e.message, "error"); return; }
  if (r.state === "pending") {
    show(status, T.searching, "info");
    polling = setTimeout(() => results(key), 1000);
    return;
  }
  if (r.state === "failed") { show(status, r.error, "error"); return; }
  showResults(key, r);
  $("search-card").scrollIntoView({ block: "nearest" });
}

$("search-form").addEventListener("submit", async ev => {
  ev.preventDefault();
  const query = $("query").value.trim();
  if (!query) return;
  clearTimeout(polling);
  shown = null;
  $("search-go").disabled = true;
  $("search-results").textContent = "";
  show($("search-status"), T.searching, "info");
  try {
    const r = await api("POST", "/api/youtube/search", { query });
    await load(false);
    results(r.key, r);
  } catch (e) {
    show($("search-status"), e.message, "error");
  } finally {
    $("search-go").disabled = !(state && state.youtube.enabled);
  }
});

$("yt-enabled").addEventListener("change", () => saveYoutube({ enabled: $("yt-enabled").checked }));

$("playlist-form").addEventListener("submit", async ev => {
  ev.preventDefault();
  const url = $("playlist-url").value.trim();
  if (!url) return;
  if (!url.includes("list=")) { show($("yt-status"), T.badPlaylist, "error"); return; }
  if (await saveYoutube({ playlists: state.youtube.playlists.concat([url]) })) $("playlist-url").value = "";
});

$("tools-btn").addEventListener("click", async () => {
  try {
    await api("POST", state.tools.installed ? "/api/tools/update" : "/api/tools/install");
    await load(false);
  } catch (e) { show($("tools-status"), e.message, "error"); }
});

function sourcesBody() {
  return {
    jellyfin: { url: $("jf-url").value, user: $("jf-user").value, password: $("jf-password").value, apiKey: $("jf-key").value },
    server: { url: $("srv-url").value, token: $("srv-token").value }
  };
}

$("sources-save").addEventListener("click", async () => {
  try {
    state = await api("POST", "/api/sources", sourcesBody());
    render(true);
    show($("sources-status"), T.savedOk, "ok");
  } catch (e) { show($("sources-status"), e.message, "error"); }
});

$("sources-test").addEventListener("click", async () => {
  const status = $("sources-status");
  show(status, T.testing, "info");
  try {
    const r = await api("POST", "/api/test", sourcesBody());
    if (!r.results.length) { show(status, T.nothing, "info"); return; }
    const lines = r.results.map(x => (x.name === "Server" ? T.server : x.name) + T.colon +
      (x.ok ? T.ok + " (" + x.count + " " + T[x.unit] + ")" : x.error));
    show(status, lines.join("\n"), r.results.every(x => x.ok) ? "ok" : "error");
  } catch (e) { show(status, e.message, "error"); }
});

applyLang();
load(true).then(() => {
  if (location.hash === "#search") $("query").focus();
}).catch(e => show($("sources-status"), e.message, "error"));
</script>
</body>
</html>
)PAGE";

}  // namespace mod::web

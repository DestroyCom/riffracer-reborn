// The settings page served by web.cpp: one HTML document, French or English after the
// browser language. Its only outside resource is the Satoshi font from the Fontshare CDN
// (system-ui when offline). Look and copy follow the project design system
// (design-system/: tokens.css, shadcn/ui components, vouvoiement, infinitive button
// labels), rebuilt in plain CSS. Kept ASCII: accents are \u escapes in the script.

namespace mod::web {

extern const char* const kPage;
const char* const kPage = R"PAGE(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="color-scheme" content="dark light">
<title>Riff Racer Reborn - Music</title>
<link rel="stylesheet" href="https://api.fontshare.com/v2/css?f[]=satoshi@400,500,600,700,900&amp;display=swap">
<style>
:root{--background:#14000c;--foreground:#fff0fc;--card:#200014;--primary:#ff3dff;--primary-foreground:#14000c;--secondary:#3c0030;--secondary-foreground:#fff0fc;--muted:#2a001e;--muted-foreground:#c9a3bf;--accent:#3c0030;--destructive:#e8304a;--success:#2fd08a;--warning:#ff6316;--border:#3c0030;--input:#9a4a8a;--ring:#32cdd5;--glow-magenta:0 0 0 1px rgb(255 61 255/.6),0 0 24px 0 rgb(255 61 255/.45);--shadow-xs:0 1px 2px 0 rgb(0 0 0/.05);--shadow-sm:0 1px 3px 0 rgb(0 0 0/.1),0 1px 2px -1px rgb(0 0 0/.1);--radius-md:6px;--radius-lg:8px;--radius-xl:12px;--font:"Satoshi",system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
@media (prefers-color-scheme:light){:root{--background:#fff7fd;--foreground:#200014;--card:#fff;--primary:#a200a2;--primary-foreground:#fff;--secondary:#f7ddf0;--secondary-foreground:#3c0030;--muted:#f6e6f1;--muted-foreground:#7a3a6c;--accent:#f7ddf0;--destructive:#c8102e;--success:#0e7a4a;--warning:#b23c00;--border:#eed3e7;--input:#a0628f;--ring:#0b7c84;--glow-magenta:0 0 0 1px rgb(162 0 162/.5),0 0 16px 0 rgb(162 0 162/.25)}}
*{box-sizing:border-box}
body{margin:0;background:var(--background);color:var(--foreground);font:400 14px/20px var(--font)}
main{max-width:64rem;margin:0 auto;padding:2.5rem 1rem 4rem;display:grid;gap:2rem}
header .display{font:900 36px/1 var(--font);letter-spacing:.12em;text-transform:uppercase;margin:0}
header .tagline{font:500 14px/20px var(--font);letter-spacing:.4em;text-transform:uppercase;color:var(--muted-foreground);margin:.75rem 0 0}
header p.lead{font:400 16px/24px var(--font);color:var(--muted-foreground);margin:1rem 0 0;max-width:42rem}
.card{background:var(--card);border:1px solid var(--border);border-radius:var(--radius-xl);box-shadow:var(--shadow-sm);padding:1.5rem;display:grid;gap:1rem}
.card h2{font:600 20px/28px var(--font);margin:0}
.card h3{font:600 16px/24px var(--font);margin:.5rem 0 0}
.desc{color:var(--muted-foreground);margin:-.5rem 0 0}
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
:focus-visible{outline:3px solid color-mix(in srgb,var(--ring) 50%,transparent);outline-offset:1px}
.switch-row{display:flex;align-items:center;gap:.75rem;font:500 14px/14px var(--font);cursor:pointer}
.switch{appearance:none;flex:none;width:2rem;height:1.15rem;border-radius:9999px;background:var(--input);position:relative;cursor:pointer;margin:0;transition:background .15s}
.switch::after{content:"";position:absolute;top:2px;left:2px;width:calc(1.15rem - 4px);height:calc(1.15rem - 4px);border-radius:9999px;background:var(--background);transition:transform .15s}
.switch:checked{background:var(--primary)}
.switch:checked::after{transform:translateX(calc(2rem - 1.15rem))}
.msg{border-radius:var(--radius-lg);padding:.75rem 1rem;border:1px solid var(--border);white-space:pre-line;margin:0}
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
ol.results .meta{font:italic 400 12px/16px var(--font);color:var(--muted-foreground);white-space:nowrap;font-variant-numeric:tabular-nums}
.badge{display:inline-flex;align-items:center;height:1.25rem;padding:0 .5rem;border-radius:var(--radius-md);font:500 12px/16px var(--font);background:var(--secondary);color:var(--secondary-foreground)}
.muted{color:var(--muted-foreground)}
code{font-family:ui-monospace,Consolas,monospace;background:var(--muted);border-radius:4px;padding:1px 4px;overflow-wrap:anywhere}
[hidden]{display:none!important}
@media (prefers-reduced-motion:reduce){*{transition:none!important}}
</style>
</head>
<body>
<main id="main">
<header>
<h1 class="display">Riff Racer Reborn</h1>
<p class="tagline" data-t="tagline"></p>
<p class="lead" data-t="lead"></p>
</header>

<section class="card" id="search-card" aria-labelledby="search-title">
<h2 id="search-title" data-t="searchTitle"></h2>
<p class="desc" data-t="searchHint"></p>
<p class="msg msg--warning" id="search-off" hidden></p>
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
<script>
"use strict";
const FR = (navigator.language || "").toLowerCase().startsWith("fr");
const T = FR ? {
  tagline: "Mod musique",
  lead: "Les r\u00e9glages s'appliquent au jeu sans le red\u00e9marrer. Vous pouvez garder cette page ouverte pendant la partie.",
  searchTitle: "Rechercher sur YouTube",
  searchHint: "Chaque recherche est enregistr\u00e9e et appara\u00eet dans le jeu comme dossier de R:\\YouTube\\Search, avec les 20 premi\u00e8res vid\u00e9os.",
  search: "Rechercher", searching: "Recherche en cours\u2026",
  inGame: "Dans le jeu : ", noResult: "Aucun r\u00e9sultat.",
  searchOff: "YouTube est d\u00e9sactiv\u00e9. Activez \u00ab Afficher R:\\YouTube dans le jeu \u00bb ci-dessous.",
  ytHint: "R\u00e9cup\u00e8re des morceaux sur YouTube avec yt-dlp, contre les conditions d'utilisation de YouTube. D\u00e9sactiv\u00e9 par d\u00e9faut : \u00e0 vous de choisir.",
  ytEnable: "Afficher R:\\YouTube dans le jeu",
  toolsNone: "Outils : non install\u00e9s (environ 100 Mo)", toolsVersion: "Outils : yt-dlp ", toolsBusy: "Installation ou mise \u00e0 jour en cours\u2026",
  install: "Installer", update: "Mettre \u00e0 jour",
  saved: "Recherches enregistr\u00e9es", noSearches: "Aucune recherche enregistr\u00e9e pour l'instant.",
  playlists: "Playlists", playlistUrl: "Adresse de playlist", add: "Ajouter", remove: "Retirer", show: "Afficher",
  badPlaylist: "Ce n'est pas une adresse de playlist : elle doit contenir \u00ab list= \u00bb.",
  jfTitle: "Serveur Jellyfin", jfHint: "Affich\u00e9 dans R:\\Jellyfin. Renseignez le mot de passe ou une cl\u00e9 d'API.",
  address: "Adresse", user: "Utilisateur", password: "Mot de passe", apiKey: "Cl\u00e9 d'API (facultatif)",
  srvTitle: "Serveur Riff Racer Reborn (facultatif)", srvHint: "Musique partag\u00e9e par le serveur, s'il en propose.", token: "Jeton musique",
  save: "Enregistrer", test: "Tester", testing: "Test en cours\u2026", savedOk: "R\u00e9glages enregistr\u00e9s.",
  nothing: "Rien \u00e0 tester : renseignez une adresse et un utilisateur, ou une adresse de serveur et un jeton.",
  artists: "artistes", folders: "dossiers", ok: "OK", server: "Serveur", fetched: "T\u00e9l\u00e9charg\u00e9",
  offline: "Le jeu ne r\u00e9pond pas : cette page fonctionne uniquement pendant que Riff Racer est lanc\u00e9."
} : {
  tagline: "Music mod",
  lead: "Settings apply to the game without a restart. This page can stay open while you play.",
  searchTitle: "Search YouTube",
  searchHint: "Every search is saved and shows up in the game as a folder of R:\\YouTube\\Search, with the first 20 videos.",
  search: "Search", searching: "Searching\u2026",
  inGame: "In the game: ", noResult: "No result.",
  searchOff: "YouTube is off. Turn on \u201cShow R:\\YouTube in the game\u201d below.",
  ytHint: "Fetches songs from YouTube with yt-dlp, against YouTube's terms of service. Off by default: your choice.",
  ytEnable: "Show R:\\YouTube in the game",
  toolsNone: "Tools: not installed (about 100 MB)", toolsVersion: "Tools: yt-dlp ", toolsBusy: "Installing or updating\u2026",
  install: "Install", update: "Update",
  saved: "Saved searches", noSearches: "No saved search yet.",
  playlists: "Playlists", playlistUrl: "Playlist address", add: "Add", remove: "Remove", show: "Show",
  badPlaylist: "Not a playlist address: it must contain \u201clist=\u201d.",
  jfTitle: "Jellyfin server", jfHint: "Shown as R:\\Jellyfin. Fill in the password or an API key.",
  address: "Address", user: "User", password: "Password", apiKey: "API key (optional)",
  srvTitle: "Riff Racer Reborn server (optional)", srvHint: "Music shared by the server, if it offers some.", token: "Music token",
  save: "Save", test: "Test", testing: "Testing\u2026", savedOk: "Settings saved.",
  nothing: "Nothing to test: fill in an address and a user, or a server address and a token.",
  artists: "artists", folders: "folders", ok: "OK", server: "Server", fetched: "Downloaded",
  offline: "The game does not answer: this page only works while Riff Racer is running."
};
document.documentElement.lang = FR ? "fr" : "en";
document.querySelectorAll("[data-t]").forEach(e => { e.textContent = T[e.dataset.t]; });
const $ = id => document.getElementById(id);
let state = null, drive = "R", polling = null;

function show(el, text, kind) {
  el.textContent = text || "";
  el.className = "msg" + (kind ? " msg--" + kind : "");
}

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
  if (!r.ok) throw new Error(data.error || ("HTTP " + r.status));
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
  $("search-off").textContent = T.searchOff;
  $("search-go").disabled = !yt.enabled;
  $("query").disabled = !yt.enabled;
  const searches = $("searches");
  searches.textContent = "";
  for (const q of yt.searches) {
    searches.appendChild(li(q, [[T.show, () => results("s/q/" + q, q)],
      [T.remove, () => saveYoutube({ searches: yt.searches.filter(x => x !== q) }), true]]));
  }
  $("no-searches").hidden = yt.searches.length > 0;
  const playlists = $("playlists");
  playlists.textContent = "";
  for (const url of yt.playlists) {
    playlists.appendChild(li(url, [[T.show, () => results("p/" + url, null)],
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
    show($("yt-status"), e.message === "not a playlist address" ? T.badPlaylist : e.message, "error");
    return false;
  }
}

function duration(s) {
  return s > 0 ? Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0") : "";
}

// Shows the results of a search or playlist, asking again while they are fetched.
async function results(key, query, first) {
  clearTimeout(polling);
  const status = $("search-status"), list = $("search-results");
  if (!first) { list.textContent = ""; show(status, T.searching, "info"); }
  let r = first;
  try {
    if (!r) r = await api("GET", "/api/youtube/results?key=" + encodeURIComponent(key));
  } catch (e) { show(status, e.message, "error"); return; }
  if (r.state === "pending") {
    show(status, T.searching, "info");
    polling = setTimeout(() => results(key, query), 1000);
    return;
  }
  if (r.state === "failed") { show(status, r.error, "error"); return; }
  const folder = query !== null ? drive + ":\\YouTube\\Search\\" + query : drive + ":\\YouTube\\Playlists\\" + (r.title || key.slice(2));
  show(status, (r.videos.length ? "" : T.noResult + "\n") + T.inGame + folder, r.videos.length ? "ok" : "info");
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
  $("search-card").scrollIntoView({ block: "nearest" });
}

$("search-form").addEventListener("submit", async ev => {
  ev.preventDefault();
  const query = $("query").value.trim();
  if (!query) return;
  $("search-go").disabled = true;
  $("search-results").textContent = "";
  show($("search-status"), T.searching, "info");
  try {
    const r = await api("POST", "/api/youtube/search", { query });
    await load(false);
    results(r.key, r.key.slice(4), r);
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
    const lines = r.results.map(x => (x.name === "Server" ? T.server : x.name) + (FR ? " : " : ": ") +
      (x.ok ? T.ok + " (" + x.count + " " + T[x.unit] + ")" : x.error));
    show(status, lines.join("\n"), r.results.every(x => x.ok) ? "ok" : "error");
  } catch (e) { show(status, e.message, "error"); }
});

load(true).then(() => {
  if (location.hash === "#search") $("query").focus();
}).catch(e => show($("sources-status"), e.message, "error"));
</script>
</body>
</html>
)PAGE";

}  // namespace mod::web

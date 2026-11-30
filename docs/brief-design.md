# Design brief: Riff Racer Reborn

This brief describes every interface of the project: the website (project page and connection page), the text shown inside the game, and planned pages. The goal is a clean redesign built on a small, consistent design system.

## Project context

**Riff Racer** is a racing game released on PC (Steam) in 2015. The player selects a song from their computer; the game analyses it and generates a track that follows the music: curves, jumps and speed match the rhythm.

The official servers have been shut down, and the community server that replaced them is offline. Without a server, the game refuses to generate new tracks and is nearly unplayable.

**Riff Racer Reborn** is an unofficial, open-source community project that brings the game back online:
- a server that anyone can host (Docker image) and that answers the game in place of the official servers;
- a website, served by the same server, that explains the project and helps players connect their game;
- planned: mods that add music sources to the game (Jellyfin library, YouTube), leaderboards, shared tracks and player profiles.

**Audience**: PC players returning to a game they used to play, often from Steam or a forum. Most of them are not technical: they do not know what a DLL or a server is. A second, smaller audience: people who self-host the server (technical).

**Languages**: English is the primary language. French is supported. Every text must be translatable (no text baked into images).

## Identity and tone

- **Tone of the copy**: neutral, factual, purely informational. No direct address to the reader ("you", "tu"), no jokes, no marketing language. Short declarative sentences; imperative only for procedural steps if unavoidable. Example: "The file is patched in the browser and is never uploaded." rather than "Don't worry, your file stays with you!".
- **Visual mood**: music and speed. The game builds tracks from music: waveforms, rhythm, roads following a signal, night lighting are possible directions, not requirements. The result must stay sober and readable.
- **Forbidden**: reusing the logo, artwork, characters or visual identity of Riff Racer. The project is unofficial: it needs its own identity and must never look like an official publisher site. "Riff Racer" may appear as text, never as an imitation of the official logo.
- **Light and dark themes**, following the system preference.
- **Responsive**: usable from 375 px wide, without horizontal scrolling. The main action (patching a file) happens on a desktop computer, but the pages are often read on a phone.

The deliverable includes a small **design system** (colour tokens, typography scale, spacing, components) reused by every page listed below.

---

## Shared layout

Every page has:
- **Top bar**: project name (link to `/`), links "Connect the game" (`/connect`) and "GitHub" (https://github.com/DestroyCom/riffracer-reborn), language switch EN / FR (current language visibly selected, choice remembered between pages).
- **Footer**: "Unofficial community project, not affiliated with the publisher of Riff Racer. No game file is distributed by this site." and "Based on riffapi-local by rebane2001." (link to https://github.com/rebane2001/riffapi-local).

---

## Page 1: project page (`/`)

Purpose: explain what the project is, why it exists, what is available and what is planned, and lead players to the connection page.

### Content, in order

1. **Hero**
   - Name: Riff Racer Reborn.
   - Tagline: "Community server and mods that bring Riff Racer back online."
   - Primary action: "Connect the game" → `/connect`.
   - Secondary action: "Source code" → GitHub repository.
2. **Riff Racer**: "Riff Racer is a racing game released on PC in 2015. The game analyses a song from the player's library and generates a track that follows its rhythm: curves, jumps and speed match the music."
3. **Why this project**: "The official servers have been shut down. Without a server, the game refuses to convert new songs into tracks, which makes it nearly unplayable." / "Riff Racer Reborn provides a replacement server that anyone can host, and tools to connect the game to it."
4. **How it works**, three steps (a simple diagram is welcome: game → patched file → server):
   1. The game reads the address of its server from `ParseOctane.dll`.
   2. The connection page patches this file in the browser so that it points to a Riff Racer Reborn server.
   3. The server answers the game in place of the official servers. Song analysis and track generation still run inside the game: no audio file is sent to the server.
5. **Features**, each with a status (**Available** or **Planned**), title and one-line description:

   | Status | Title | Description |
   |---|---|---|
   | Available | Game server | Answers the game in place of the official servers and enables track conversion. |
   | Available | Connection page | Patches ParseOctane.dll in the browser. The file is never uploaded. |
   | Available | Docker image | Public image for amd64 and arm64, published on GitHub Container Registry. |
   | Planned | Jellyfin library in game | Browse and play songs from a Jellyfin server directly from the in-game file browser. |
   | Planned | YouTube in game | Play songs from YouTube directly in the game. |
   | Planned | Leaderboards | Best times per track, shared between the players of a server. |
   | Planned | Shared tracks | Tracks created by players, searchable by song or artist. |
   | Planned | Player profiles | Favourite car and genre, level, created tracks and best scores. |

   The list will grow and statuses will change: the component must handle any number of items and possibly a third status ("In progress").
6. **Self-hosting** (secondary audience): "The server is distributed as a Docker image and requires no database.", a copyable command block:
   ```
   docker run -d --name riffracer-reborn --restart unless-stopped \
     -p 5144:5144 ghcr.io/destroycom/riffracer-reborn:latest
   ```
   and "Configuration and reverse proxy setup are documented in the README." (link to the repository README).

---

## Page 2: connection page (`/connect`)

Purpose: the player leaves with a patched `ParseOctane.dll` and knows what to do with it. One task, no distraction.

### Content

- **Introduction**: "The official Riff Racer servers are closed. Without a server, the game no longer converts songs into tracks. This page patches `ParseOctane.dll` so that the game connects to this server instead."
- **Steps**:
  1. **Locate the file**: "In Steam: right-click Riff Racer → Manage → Browse local files. The file is named `ParseOctane.dll`. Keeping a copy of the original file is recommended."
  2. **Select the file** (drag and drop, or click to browse): "The file is patched in the browser and is never uploaded."
  3. **Check the server address**: pre-filled field; most players never change it, so it may be visually secondary. "The suggested address is normally correct. Maximum 31 characters, `http://` only: the game does not support modern HTTPS."
  4. **Download and replace**: "Replace the original `ParseOctane.dll` in the game folder with the downloaded file, then start the game."
- **Questions** (collapsible):
  - "The game connects to the old server again": "Steam file verification and game updates restore the original `ParseOctane.dll`. The procedure has to be repeated."
  - "Reverting the change": "Restore the copy of the original file, or patch the file again with another address."

### States to design

| Element | States |
|---|---|
| Drop zone | empty ("Click or drop ParseOctane.dll here" / "Original file, or a file already patched for another server"); drag hover; file recognised (file name + "Currently points to *address*"); file already pointing to this server ("Already points to this server: no change required."); file rejected |
| Address field | valid, with counter "23 / 31 characters"; invalid ("Invalid address: expected http://host or http://host:port, with no path and no trailing "/"."); too long ("Address too long: 34 characters, maximum 31.") |
| Download button | disabled (no file, or invalid address); enabled; success message ("Done. The game will connect to *address*.") |
| Error messages | "This file is not a Riff Racer ParseOctane.dll."; "Unexpected file layout: the file was not modified." |

---

## In-game text: news panel

The game main menu shows a news panel. The server sets its **title** and **message**, per language (English, French, German, Spanish, Italian, Russian). It is the only in-game content the project controls.

Constraints: plain text only (no formatting, image or link), **no accented or special characters** (the game font may not render them), line breaks allowed, short (a few words for the title, two or three lines for the message).

Expected: copy proposals (English and French, without accents) for:
- the default message ("connected to the community server");
- an announcement (example: the Jellyfin mod is available);
- a maintenance notice.

## In-game: Jellyfin and YouTube mods (planned)

The music source mod will add a **drive** to the game's built-in file browser, next to `C:` and `D:`. No custom interface can be created: the game only displays **folder and file names** in its own list. Names are the only design lever.

Expected: a **naming convention** that reads well in a plain list:
- drive name;
- top-level folders per source (example: Jellyfin → Artists, Albums, Playlists, Recently added; YouTube → Search, Playlists);
- song file name format (example: "Artist - Title"; track number and duration: yes or no);
- how to signal a state through a folder or file name only, for example "Jellyfin server unreachable" or "configuration missing".

A **"Mods" page** on the website is also planned: purpose of each mod, download, installation (copy one file into the game folder, fill a configuration file), uninstallation (delete the file).

## Planned pages (outline only)

No detailed mock-ups required, but the design system must support them:
- **Leaderboards**: best times per track; a track corresponds to a song (title, artist, album cover when available).
- **Shared tracks**: list of tracks created by players, search by song or artist.
- **Player profile**: name, favourite car, favourite genre, level, created tracks, best scores.
- **Administration** (server host only): server status, connected players, log of game requests not handled yet. Technical, dense.

---

## Technical constraints (required for integration)

The website is made of static files in `server/src/web/public/`, served as-is by the server:

| File | Role |
|---|---|
| `index.html` | Project page (`/`) |
| `connect.html` | Connection page (`/connect`) |
| `style.css` | Shared styles (design system) |
| `i18n.js` | Translation helper, may be modified |
| `patch-dll.js` | Patch logic, **must not be modified** |

- **No framework, no build step.** Plain HTML, CSS and JavaScript modules.
- **No external resource**: no CDN, no Google Fonts, no analytics. Any self-hosted instance must work offline from the internet. System fonts, or a font embedded in `style.css` (base64) if really required.
- **Translations**: every visible text lives in a per-page `STRINGS = { en: {...}, fr: {...} }` object. Elements receive their text through `data-i18n="key"` (text) or `data-i18n-html="key"` (trusted HTML). The language is detected from the browser, can be switched with the EN / FR buttons, and is remembered between pages.
- **Patch API** (connection page):
  ```js
  import { patchDll, readDllUrl, checkUrl, MAX_URL_LENGTH } from "/patch-dll.js";
  // checkUrl(url)            → null if valid, otherwise an error with a `code`:
  //                            "invalid-url" | "url-too-long"
  // readDllUrl(dll)          → current address stored in the file (Uint8Array input);
  //                            throws an error with code "unknown-file" or "unexpected-structure"
  // patchDll(dll, url)       → patched file (Uint8Array); throws the errors above
  // MAX_URL_LENGTH           → 31
  ```
  Messages are chosen from the error `code`, in the current language.
- **Default address**: the server injects it at this exact place in `connect.html`, which must be kept unchanged:
  ```js
  const configuredUrl = /*PUBLIC_URL*/"";
  // empty: use `http://${location.host}`
  ```
- The downloaded file must be named exactly `ParseOctane.dll`.
- **Accessibility**: sufficient contrast in both themes, full keyboard navigation (the drop zone must be operable with the keyboard), status messages announced to screen readers (`role="status"`), visible focus.

## Expected deliverables

1. The design system: colour tokens (light and dark), typography scale, spacing, components (top bar, buttons, cards, status badges, steps, drop zone, text field, messages, code block, collapsible questions, footer).
2. The project page (`/`), complete, desktop and mobile, light and dark.
3. The connection page (`/connect`) with **every state** listed above, desktop and mobile, light and dark.
4. `index.html`, `connect.html` and `style.css` that follow the technical constraints above.
5. In-game news copy (English and French, no accents).
6. The naming convention for the music source mod, and an outline of the "Mods" page.
7. Outlines showing how the design system applies to the planned pages.

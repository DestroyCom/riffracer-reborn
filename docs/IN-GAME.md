# In-game content and mods

> **Status of the music mod section:** design proposal. The current implementation ([mods/music](../mods/music)) differs: drive letter `R:` without label, Windows-safe names that keep non-ASCII characters, no `! ` state entries, and source credentials (Jellyfin API key) stored on the server, not in the mod configuration. Aligning the implementation with this proposal is tracked separately.

## News panel

Plain text sent by the server, shown in the game main menu.

Rules:
- ASCII only: no accents, no apostrophes, no typographic quotes or dashes.
- Title: 24 characters at most. Message: 3 lines at most, 40 characters per line, lines separated by `\n`.
- `[BRACKETS]` are placeholders filled by the host.
- German, Spanish, Italian: translate under the same rules. Russian: English text (Cyrillic counts as special characters).

### Default message

| | Title | Message |
|---|---|---|
| EN | `Community server` | `Connected to a Riff Racer Reborn server.`<br>`New songs can be converted into tracks.`<br>`Unofficial community project.` |
| FR | `Serveur communautaire` | `Connecte a un serveur Riff Racer Reborn.`<br>`La conversion des morceaux fonctionne.`<br>`Projet communautaire non officiel.` |

### Announcement (example: Jellyfin mod)

| | Title | Message |
|---|---|---|
| EN | `Jellyfin mod available` | `Songs from a Jellyfin server can now be`<br>`played from the in-game file browser.`<br>`Download: Mods page of the website.` |
| FR | `Mod Jellyfin disponible` | `Les morceaux de Jellyfin sont lisibles`<br>`depuis le navigateur de fichiers du jeu.`<br>`Telechargement : page Mods du site.` |

### Maintenance notice

| | Title | Message |
|---|---|---|
| EN | `Maintenance` | `Server maintenance on [DATE],`<br>`from [HH:MM] to [HH:MM] UTC.`<br>`Track conversion may be unavailable.` |
| FR | `Maintenance` | `Maintenance du serveur le [DATE],`<br>`de [HH:MM] a [HH:MM] UTC.`<br>`La conversion peut etre indisponible.` |

## Music source mod: naming convention (planned)

The game file browser shows folder and file names only. Assumptions to verify in game: entries are sorted alphabetically, and the font renders ASCII only.

### Drive

`Reborn`, next to `C:` and `D:`. If a letter is required: `R:` with the volume label `Reborn`. One drive for every source; each configured source is a top-level folder.

### Tree

```
Reborn\
  Jellyfin\
    Albums\
    Artists\
      <Artist>\
        <Album> (<Year>)\
          01 - <Title>.mp3
    Playlists\
      <Playlist>\
        01 - <Artist> - <Title>.mp3
    Recently added\
      <Artist> - <Title>.mp3
  YouTube\                  only when enabled (off by default)
    Search\
      New search\           opens the search window, then shows the last results
      <saved query>\          one folder per search saved in the configuration file
        <Channel> - <Title>.mp3
    Playlists\
      <Playlist>\
        01 - <Channel> - <Title>.mp3
    Downloaded\
      <Channel> - <Title>.mp3
```

### File names

- Flat lists: `Artist - Title.ext`.
- Inside an album (artist already in the path): `NN - Title.ext`.
- Inside a playlist: `NN - Artist - Title.ext`.
- Track number only where order matters (albums, playlists), zero-padded to 2 digits, 3 above 99.
- No duration: `:` is forbidden in Windows file names, and the game measures the song itself.
- Album folders: `Album (Year)`, year omitted when unknown.
- Extension: the one the game browser accepts (for example `.mp3`).

### Cleaning

- Transliterate to ASCII (`Beyoncé` → `Beyonce`, `Motörhead` → `Motorhead`, `ß` → `ss`). Non-Latin scripts: romanised name from the source when available, else the item ID.
- Replace `\ / : * ? " < > |` with `-`, collapse repeated spaces and dashes, trim.
- 60 characters before the extension; cut at a word boundary and end with `...`.
- Duplicates in one folder: ` (2)`, ` (3)`.

### States

A state replaces the folder content with a single entry starting with `! ` (sorts first). Opening the folder again retries.

| Situation | Entry |
|---|---|
| Server unreachable | `! Jellyfin server unreachable - open again to retry` |
| Configuration missing | `! Configuration missing - see reborn-music.ini` |
| Authentication refused | `! Sign-in refused - check the API key` |
| Still loading | `! Loading - open again in a few seconds` |
| Empty result | `! No results` |
| Song cannot be played | `! Song unavailable` (file entry) |

## "Mods" page outline (`/mods`, planned)

1. Title "Mods" and introduction: "Mods add music sources to the in-game file browser. Each mod is a single file copied into the game folder and configured through a text file. Removing the file removes the mod."
2. One card per mod (feature-card component): name, status badge, one-line purpose, requirements, file name, version, Download button (disabled while Planned).
   - Jellyfin library: requires a Jellyfin server address and API key.
   - YouTube: requires internet access on the game computer; searches are saved in the configuration file and appear as folders.
3. Installation (ordered steps): download the mod file; copy it into the game folder (Steam: right-click Riff Racer → Manage → Browse local files), next to `ParseOctane.dll`; fill the configuration file, created at the first start next to the mod file; start the game, the drive "Reborn" appears.
4. Configuration example (code block):
   ```ini
   [jellyfin]
   url = http://jellyfin.example:8096
   api_key = [API KEY]

   [youtube]
   search = synthwave
   search = lofi
   ```
5. Uninstallation: delete the mod file from the game folder; the configuration file can be deleted too.
6. Same top bar and footer as the other pages; add a "Mods" link to the top bar when the page exists.

Names `reborn-music.ini`, `[MOD FILE NAME]` and `[VERSION]` are proposals.

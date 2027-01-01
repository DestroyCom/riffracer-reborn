# Riff Racer Reborn: design system

Reference for every page served from `server/src/web/public/`. All values live as CSS custom properties in `style.css`; pages never hard-code colours.

## Principles

- Unofficial project: no logo, artwork, characters or logotype imitation of Riff Racer. "Riff Racer" appears as plain text only.
- Copy is neutral and factual: no "you"/"tu", no jokes, no marketing. Short declarative sentences; imperative only in procedural steps.
- Dark and light themes follow `prefers-color-scheme` (dark is the base, light overrides it).
- No external resource: system fonts, inline SVG icons, no CDN, no analytics.
- No gradients. One glow per page, on the primary action.
- Usable from 375 px wide without horizontal scrolling.

## Logo

The project logo comes only from [`brand/`](../brand), whose [README](../brand/README.md) holds the rules: never redrawn, retyped or recoloured.

- Pages use the copies in `server/src/web/public/brand/`, served as `/brand/<file>.svg` (versioned like the other assets). A new logo file used by a page must be copied there and added to `ASSETS` in `server/src/web/index.ts`.
- Top bar: horizontal logo, `-dark` by default and `-light` through `<picture>` + `prefers-color-scheme: light`, 40 px high, `alt="Riff Racer Reborn"`. Home page title: the same logo, up to 481 px wide.
- Favicon: `riff-racer-reborn-monogram-dark.svg`.
- No halo on the logo: the single glow of a page stays on the primary action.
- Link previews (every page): Open Graph and `twitter:card` tags, with the title and description of the page. Image: `brand/riff-racer-reborn-og.png`, 1200 × 630, the horizontal logo on `#14000C` with its neon halo (the only element of that image). It is rendered from `brand/social/og-image.html` by `node brand/social/render.mjs` (headless Edge or Chrome), then copied to `server/src/web/public/brand/`. The server makes `og:image` and `og:url` absolute for each request.
- Home screen and app icons: `apple-touch-icon` and `site.webmanifest` use `riff-racer-reborn-app-icon.svg` / `-1024.png`. `theme-color` follows the theme (`#14000C` / `#FFF7FD`).
- The music mod settings page (`mods/music/src/web_page.cpp`) embeds the same files as base64 data URIs.

## Colour tokens

| Token | Dark | Light | Use |
|---|---|---|---|
| `--bg` | `#14000C` | `#FFF7FD` | Page background |
| `--fg` | `#FFF0FC` | `#200014` | Main text |
| `--card` | `#200014` | `#FFFFFF` | Cards, steps |
| `--muted` | `#2A001E` | `#F6E6F1` | Inline code, hover fill of the drop zone |
| `--muted-fg` | `#C9A3BF` | `#7A3A6C` | Secondary text, Planned status |
| `--secondary` | `#3C0030` | `#F7DDF0` | Hover of ghost/outline controls, current nav link |
| `--border` | `#3C0030` | `#EED3E7` | Decorative borders, separators |
| `--border-strong` | `#6A2A5C` | `#D9A9CB` | Dashed border of planned features |
| `--input` | `#9A4A8A` | `#A0628F` | Field and drop zone borders (≥ 3:1) |
| `--primary` | `#FF3DFF` | `#A200A2` | Primary button |
| `--primary-fg` | `#14000C` | `#FFFFFF` | Text on primary |
| `--ring` | `#32CDD5` | `#0B7C84` | Focus ring, In progress status, info messages |
| `--success` | `#2FD08A` | `#0E7A4A` | Available status, success messages |
| `--warning` | `#FF6316` | `#B23C00` | Warnings |
| `--destructive` | `#FF5A70` | `#C8102E` | Errors (text-safe in both themes) |
| `--code-bg` | `#0C0007` | `#F6E6F1` | Code blocks |
| `--glow` | magenta halo | darker magenta halo | Primary action only |

Text contrast is at least 4.5:1 in both themes; field borders at least 3:1.

## Typography

System stack: `system-ui, -apple-system, "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif`. Code: `ui-monospace, "SF Mono", Menlo, Consolas, "Liberation Mono", monospace`.

| Style | Desktop | ≤ 640 px | Weight |
|---|---|---|---|
| Display (hero name) | 64 px / 1.06 | 40 px | 800 |
| Page title (h1, /connect) | 44 px / 1.12 | 32 px | 800 |
| Section title (h2) | 30 px / 1.2 | 24 px | 700 |
| Step title | 20 px / 1.4 | 20 px | 600 |
| Lead | 20 px / 1.5 | 20 px | 400 |
| Prose | 17 px / 1.6 | 17 px | 400 |
| Body | 16 px / 1.5 | 16 px | 400 |
| Small | 14 px / 1.43 | 14 px | 400 |
| Eyebrow / label | 12 px, caps, 0.08em | 12 px | 600 |

## Spacing and radius

Spacing on a 4 px base: 4, 8, 12, 16, 20, 24, 32, 40, 48, 64, 88 (`--space-1` to `--space-22`).
Radius: 4 (inline code), 6 (buttons, fields), 8 (drop zone, messages, code blocks), 12 (cards), full (badges, step numbers).

## Components (classes in style.css)

| Component | Classes | Notes |
|---|---|---|
| Top bar | `.topbar`, `.brand`, `.nav`, `.nav__link`, `.lang` | `.brand` holds the official logo (`.brand__logo`, 40 px high). Current page link: `aria-current="page"`. Language buttons: `data-lang`, `aria-pressed`. Wraps on small screens; targets ≥ 44 px. |
| Buttons | `.btn` + `--primary` / `--outline` / `--ghost` / `--sm` | `:disabled` = 45 % opacity, no glow. |
| Status badge | `.badge` + `--available` / `--progress` / `--planned` | Status is readable from text and shape (full, half, dashed dot), not colour alone. Adding a status = one modifier class. |
| Origin tag | `.tag` | Small neutral label ("Archive") next to data imported from the original servers. Always text, with a `title`; a note under the table explains it. |
| Card | `.card` | |
| Feature | `.features` > `.feature` (+ `--planned`) | Grid `auto-fill, minmax(240px, 1fr)`: any number of items. |
| Flow diagram | `.flow`, `.flow__step`, `.flow__arrow` | Row on desktop, column under 760 px (arrows rotate). |
| Steps | `.steps` > `.step.card`, `.num`, `.step__body` | Ordered list. |
| Drop zone | `.dropzone[data-state]` | States: `empty`, `hover`, `recognised`, `same`, `rejected`. A real `<input type="file">` covers the zone: Tab focuses it, Enter/Space opens the picker. |
| Text field | `.field`, `.field__input`, `.field__count`, `.field__error` | `aria-invalid="true"` draws the error border. |
| Message | `.msg` + `--success` / `--error` | Hidden when empty. |
| Code block | `.code`, `.code__bar` | Scrolls horizontally inside its box. Copy button falls back to `execCommand` on plain http. |
| Questions | `.faq` > `details` / `summary` | Native disclosure. |
| Footer | `.footer` | |
| Tabs (tablist) | `.tabs` + `role="tablist"` > `button[role="tab"]`, `.tabs__count`, `.tabs--fill` | `aria-selected` styled like `aria-pressed`. Arrow keys / Home / End move between tabs (roving `tabindex`), panels are `role="tabpanel"`. `.tabs--fill`: three equal columns under 640 px, count on its own line. |
| Section heading (small) | `.section__head`, `.section-title--sm` | 20 px / 600 heading with an optional `.small` note under it. |
| Avatar | `.avatar` | Initials only (first grapheme of the first two words, any script), never an image. 88 px, 64 px under 640 px. `aria-hidden`: the name is next to it. |
| Profile header | `.profile`, `.profile-head`, `.profile-head__id`, `__text`, `__name`, `__meta` | Name wraps anywhere (long names, any script, `dir="auto"`). Level card on the right, full width under 640 px. |
| Level | `.level`, `.level__row`, `__value`, `__pct`, `__next` | Driver level card. At the maximum level the bar is replaced by `.badge--max`. |
| Progress bar | `.progress` > `.progress__fill` | `role="progressbar"`, `aria-valuemin/max/now`, `aria-valuetext` with the percentage and XP left. Fill `--primary` on `--secondary`. |
| Highlight tile | `.features.features--fit` > `.feature` + `.feature__value` | Reuses Feature. `--fit` stretches 1–3 tiles over the row. Values computed from history: the section note says so. Tiles are omitted, never empty. |
| Key figures | `.stats.stats--grid` | `<dl>` of `.stat`; card grid, 6 per row on desktop, 2 under 640 px. Values 30 px tabular. |
| Paint swatch | `.swatch` (+ `--lg`) | Slanted chip with the paint's three colours (first stripe double width). 2 px gaps and a 1 px `--input` outline keep it legible on both themes whatever the colours. Always `aria-hidden`, paint name given as text. Never game artwork. |
| Ordinal rank | `.rank` in `.rank-of`, `.ord` | "2nd of 5" / "2e sur 5". Podium without colour alone: 1st filled pill, 2nd–3rd outlined pill, 4th+ plain text. `.ord` raises the French suffix. |
| Table extras | `.board .show-sm`, `.board .car`, `.board-more` | Under 640 px `.hide-sm` cells hide and their data moves into a `.sub.show-sm` line of the song cell. `.board-more`: "Show all" button under the first 10 rows. |
| Empty state | `.empty` | Dashed `--border-strong` box, icon + one sentence. |
| Loading placeholder | `.skeleton` (+ `--round`) | `--secondary` blocks, pulse only without `prefers-reduced-motion`; container gets `aria-busy="true"` and a visually hidden "Loading…" text. |

## Accessibility

- Visible focus on every control: 3 px ring in `--ring`, offset 2 px.
- Skip link to `#main`.
- State changes announced through `role="status"` regions (`#announce`, `#result`, `#copy-status`).
- Decorative SVG: `aria-hidden="true"`.

## Player profile (`/players/<id>`)

`<id>` is an opaque 12-character id (never a Steam id). Data: `GET /api/players/<id>` (shape documented at the top of `players.html`'s script). Every player name on the site links here.

- Order: header (avatar, name, "Racing since", "Last race", level card) → highlights (3 tiles) → key figures (6) → tabs Records / Best scores / Created tracks (tab kept in the URL hash).
- New player (no game profile): level card and highlights are removed, not shown empty.
- Empty tab: `.empty` with one sentence. Unknown id: "Player not found" page with a link to `/leaderboards`.
- Small screens: Records keeps Song + Score (players and date move under the artist); Best scores keeps Song + Score + Rank (car and paint move under the artist, date hidden); Created tracks keeps Song + Plays + Record (genre, duration, BPM move under the artist).
- No glow on this page (no primary action).

## Planned pages (outline)

- **Leaderboards** (`/tracks/[id]`): track header (cover 72 px or dashed placeholder, title, artist · album in italics), table Rank / Player / Time with tabular figures and right-aligned times. Personal best row: cyan outline.
- **Shared tracks** (`/tracks`): search field "Search by song or artist", track rows (cover 48 px, title, artist · creator, race count), empty state in a dashed box.
- **Administration** (`/admin`, host only): dense mode (12–13 px, 6 px row padding, monospace data). Status tiles (status, players connected, version), table of requests not handled yet (last seen, method, path, count). No glow on this page.

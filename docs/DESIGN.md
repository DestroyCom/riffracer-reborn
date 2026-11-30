# Riff Racer Reborn: design system

Reference for every page served from `server/src/web/public/`. All values live as CSS custom properties in `style.css`; pages never hard-code colours.

## Principles

- Unofficial project: no logo, artwork, characters or logotype imitation of Riff Racer. "Riff Racer" appears as plain text only.
- Copy is neutral and factual: no "you"/"tu", no jokes, no marketing. Short declarative sentences; imperative only in procedural steps.
- Dark and light themes follow `prefers-color-scheme` (dark is the base, light overrides it).
- No external resource: system fonts, inline SVG icons, no CDN, no analytics.
- No gradients. One glow per page, on the primary action.
- Usable from 375 px wide without horizontal scrolling.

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
| Top bar | `.topbar`, `.brand`, `.nav`, `.nav__link`, `.lang` | Current page link: `aria-current="page"`. Language buttons: `data-lang`, `aria-pressed`. Wraps on small screens; targets ≥ 44 px. |
| Buttons | `.btn` + `--primary` / `--outline` / `--ghost` / `--sm` | `:disabled` = 45 % opacity, no glow. |
| Status badge | `.badge` + `--available` / `--progress` / `--planned` | Status is readable from text and shape (full, half, dashed dot), not colour alone. Adding a status = one modifier class. |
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

## Accessibility

- Visible focus on every control: 3 px ring in `--ring`, offset 2 px.
- Skip link to `#main`.
- State changes announced through `role="status"` regions (`#announce`, `#result`, `#copy-status`).
- Decorative SVG: `aria-hidden="true"`.

## Planned pages (outline)

- **Leaderboards** (`/tracks/[id]`): track header (cover 72 px or dashed placeholder, title, artist · album in italics), table Rank / Player / Time with tabular figures and right-aligned times. Personal best row: cyan outline.
- **Shared tracks** (`/tracks`): search field "Search by song or artist", track rows (cover 48 px, title, artist · creator, race count), empty state in a dashed box.
- **Player profile** (`/players/[name]`): avatar with initials, name, level badge, favourite car and genre as two tiles, tabs "Created tracks" / "Best scores" reusing the track row and the leaderboard table.
- **Administration** (`/admin`, host only): dense mode (12–13 px, 6 px row padding, monospace data). Status tiles (status, players connected, version), table of requests not handled yet (last seen, method, path, count). No glow on this page.

# Riff Racer Reborn logo: instructions for agents

> **Not open source.** © StroyCo, all rights reserved: these files are excluded from the GPL-3.0 license of the repository. See [LICENSE.md](LICENSE.md).

You are working on **Riff Racer Reborn** (StroyCo brand). Whenever a screen, page, README, icon, social image or document must show the logo, use **only the files in this folder**. Do not redraw the logo, do not retype it as text and do not generate it.

## Files

| File | Use |
| --- | --- |
| `riff-racer-reborn-logo-dark.svg` | Horizontal logo (monogram + name) **on a dark background**. This is the default version: header, title screen, web site, README. |
| `riff-racer-reborn-logo-light.svg` | Horizontal logo **on a light background** (light-theme menus, printed documents). |
| `riff-racer-reborn-logo-vertical-dark.svg` / `-light.svg` | Stacked version, for square or narrow formats (loading screen, card, splash). |
| `riff-racer-reborn-monogram-dark.svg` / `-light.svg` | Monogram alone: favicon, avatar, small sizes, interface corner. |
| `riff-racer-reborn-app-icon.svg` + `-1024.png` | App icon: monogram on the night background `#14000C`, square. |
| `*@2x.png` | Transparent PNG versions, for places where SVG is not accepted. |
| `riff-racer-reborn-og.png` | Link preview image (1200 × 630): horizontal logo on `#14000C` with its neon halo. Rendered from `social/og-image.html` by `node brand/social/render.mjs`. |

In the SVG files the text is **outlined**: no font needs to be loaded to display the logo.

## Anatomy

- **Monogram**: an « S » in two pieces. Top piece magenta, bottom piece cyan.
- **Name**: « Riff Racer Reborn » in **Satoshi Bold**, normal case (only the three R are capitals), normal letter spacing. « Riff Racer » in the text colour, « Reborn » in cyan.

## Colours

| | Dark background | Light background |
| --- | --- | --- |
| Top piece | `#FF3DFF` (riff-magenta) | `#A200A2` |
| Bottom piece + « Reborn » | `#32CDD5` (riff-cyan) | `#0B7C84` |
| « Riff Racer » | `#FFF0FC` | `#200014` |
| Recommended background | `#14000C` (riff-night) | `#FFF7FD` |

## Rules

1. Choose the version from the background: `-dark` on a dark background, `-light` on a light one. The dark theme is the game's default theme.
2. Do not change the colours, do not distort the logo (keep its proportions: fixed `height`, `width: auto`), do not rotate it, do not add an outline, a drop shadow or a gradient.
3. Do not recompose it: do not change the monogram / name order, the gap between them or the font of the name. For another layout, use the vertical version or the monogram alone.
4. Leave clear space around the logo of at least half the width of the monogram.
5. Minimum sizes: horizontal logo 120 px wide, monogram 16 px high (favicon). Below 200 px wide, prefer the monogram alone.
6. Neon halo (optional, dark background only, a single glowing element per screen): `filter: drop-shadow(0 0 24px rgb(255 61 255 / 0.45));` on the logo. Never on a light background.
7. Alternative text: `alt="Riff Racer Reborn"`. If the logo is purely decorative next to the written name, `alt=""`.
8. To write the game's name in running text, write « Riff Racer Reborn »; do not use the logo in place of a word in a sentence.

## Examples

```html
<!-- Header (dark background) -->
<img src="/brand/riff-racer-reborn-logo-dark.svg" alt="Riff Racer Reborn" height="40">

<!-- Favicon -->
<link rel="icon" type="image/svg+xml" href="/brand/riff-racer-reborn-monogram-dark.svg">
```

```tsx
// React / Next.js
import Image from "next/image";
<Image src="/brand/riff-racer-reborn-logo-dark.svg" alt="Riff Racer Reborn" width={246} height={45} priority />
```

```md
<!-- README -->
<p align="center"><img src="./brand/riff-racer-reborn-logo-dark.svg" alt="Riff Racer Reborn" width="420"></p>
```

Put the files in a `brand/` folder of the project (for example `public/brand/` for a web app) and reference them from there. If a file is missing, ask for it instead of recreating it.

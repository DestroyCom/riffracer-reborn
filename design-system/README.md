Riff Racer Reborn is the revival of **Riff Racer** (the racing game whose track is generated from your music) under the **StroyCo** brand. This design system keeps the **Stroy structure** (shadcn/ui, Satoshi, Tailwind scales, tone and rules of StroyBot / StroyGetter) and recolours it with the **neon palette of the original key art**: magenta and cyan of the « R », pink and crimson of the track, orange of the flames, on a plum night. The project's **official logo** is in [`brand/`](../brand): read its [README](../brand/README.md) before displaying it.

## Where everything comes from

| Taken from | What |
| --- | --- |
| **StroyBot** | The shadcn/ui component bundle (Radix + Tailwind v4, React 19), radii, shadows, spacing, the Satoshi font, the `dark` (default) / `light` theme pair. |
| **StroyGetter** | The "result card" anatomy (thumbnail on the left, details on the right, action at the bottom), italic metadata, the dashed border as the sign of an empty slot, restraint (no glassmorphism, no decorative illustration in the UI). |
| **Riff Racer (key art)** | All the colour: every `riff-*` is sampled pixel by pixel from the banner provided. Nothing else: this is an unofficial project, so neither the « R » monogram, nor the logotype, nor the tagline of the original game is reused. |
| **Riff Racer Reborn (`brand/`)** | The official logo: an « S » monogram in two pieces (magenta on top, cyan below) and the name in Satoshi Bold, « Reborn » in cyan. Horizontal, vertical and monogram-only versions, each in `-dark` and `-light`. |

## Component library

- **shadcn/ui, nothing else.** The 24 components of the bundle are StroyBot's, exposed as `window.RiffRacer`. In the game code: `npx shadcn@latest add <component>`, then paste the variables of `tokens.css`.
- **Why nothing else**: shadcn is already the Stroy standard (StroyBot, StroyGetter), the components are copied into the repository (so they can be modified for a "game" look), and everything goes through CSS variables, which is exactly what recolouring needs. It depends on React: the game UI (menus, library, results) is built in React, while the 3D rendering of the race stays separate (canvas / engine).
- StroyBot's own components included in the bundle: `ColorPicker`, `DateTimePicker`, `Sortable`. Inherited variants that do not apply here: `Button variant="twitch" | "discord"` (no colour, do not use).

## Tone and content

- **French**, formal **« vous »** in the interface, as on StroyBot (« Choisissez votre morceau », « Importez vos fichiers audio »).
- Button labels in the **infinitive**, short: « Lancer la course », « Rejouer », « Importer des fichiers audio ».
- Sentence case everywhere, the game's name included: « Riff Racer Reborn », never in capitals. Where the name acts as a title (header, title screen), the logo is shown, not text. The `display` and `tagline` styles remain for screen titles and eyebrows.
- **No emoji** in the interface (StroyGetter rule). The lucide icons do the job.
- French number formatting: `1 248 530` points, `4:12.08`, `128 BPM`. Scores and times always in tabular figures (`tabular-nums`).
- Tone: direct, a little playful, never hype (« Nouveau record », not « INCROYABLE !!! »).

## Colours

- **Dark by default.** The game is set at night: design in `dark`, then check in `light` (menus outside the race, web site).
- **`primary` = the logo's magenta** (`riff-magenta` #FF3DFF, top piece of the monogram) in dark; in light, darkened magenta #A200A2 (pure magenta is only 2.85:1 on white). Always go through `primary`, never through the hard-coded value.
- **`ring` = the logo's cyan** (`riff-cyan`, bottom piece and « Reborn »). Magenta for action, cyan for focus and speed: the two inks of the logo, each with its own role.
- Surfaces: `background` (plum night `riff-night`) < `card` / `popover` (#200014) < `secondary` / `accent` (`riff-plum`). Unlike StroyBot, the card is one step lighter than the background.
- `riff-pink`, `riff-crimson`, `riff-teal` are **decorative** (illustrations, covers, charts). `riff-orange` also serves as `warning` in dark.
- `destructive` is a pinkish red, distinct from the neon pink: an error must never look like the track.
- **No gradients** (Stroy rule): the key art has some, the interface does not. The neon energy comes from the `glow-magenta` / `glow-cyan` **halos**, with **one glowing element per screen** (the main call to action, the selected song, or the logo when it carries its neon halo).
- Contrast checked: text ≥ 6.6:1 everywhere (`foreground`, `muted-foreground`); `input` ≥ 3:1; `primary` 7.1:1 on the night. Accepted weak point: white on `destructive` is 4.2:1 in dark (fine for button labels).

## Typography

- **Satoshi** only (local files, 300 to 900 + italics), as in StroyBot and StroyGetter.
- `display` (**Satoshi Black in capitals, 0.12em tracking**) is for screen titles. It is never used to write the game's name: the name is shown with the logo, whose text is already outlined (no font to load).
- Interface: `body` (14/20) and `caption` (12/16), labels in `font-medium`. Screen titles in bold `h1`.
- `score` (48px Black) for end-of-race figures. Metadata (artist, album) in **italic** `caption`, inherited from StroyGetter.

## Spacing, radii, shadows

- Tailwind scale (4px step): `space-2` icon + text, `space-4` popovers, `space-6` inside cards.
- StroyBot radii: `radius-md` (6px) controls, `radius-xl` (12px) cards, `radius-full` avatars and switches.
- Light Tailwind shadows + the two neon halos.

## States and interaction

- Focus: `ring` (cyan), 3px at 50 %, on every control.
- Selection: `primary` border + `glow-magenta` (TrackCard).
- Error: `aria-invalid` → `destructive` border. Disabled: `opacity-50`.
- Loading / audio analysis: `Progress` (`secondary` track, `primary` fill); lucide `LoaderCircle` spinner in `text-primary`.
- Animations: shadcn's (fade + 95 % zoom) for the UI; spectacular motion is kept for the race itself.

## Iconography

- **lucide-react** only, 2px stroke, `size-4` in buttons, 24px elsewhere. No filled icons, no emoji.

## Logo

The files and the rules are in [`brand/`](../brand) ([README](../brand/README.md)). The logo is **not open source**: © StroyCo, all rights reserved, excluded from the GPL-3.0 license of the repository ([LICENSE.md](../brand/LICENSE.md)). In short:

- Only these files: do not redraw the logo, retype it as text or generate it.
- Dark background → `-dark` (default), light background → `-light`. Horizontal by default; vertical for square or narrow formats; monogram alone for favicons, avatars and anything under 200 px wide; app icon: `riff-racer-reborn-app-icon`.
- No recolouring, no distortion (fixed height, auto width), no rotation, no outline, shadow or gradient; the monogram and the name are never recomposed.
- Clear space around it: at least half the width of the monogram.
- Optional neon halo, on a dark background only, and it counts as the glowing element of the screen: `filter: drop-shadow(0 0 24px rgb(255 61 255 / 0.45))`.
- `alt="Riff Racer Reborn"`.
- The **Logos** group holds a capture of the original game's « R »: a colour reference only, never displayed.

## Components

The 24 shadcn/ui components of the bundle (groups Actions, Forms, Display, Layout, Overlays, Data) plus two hand-built **Patterns**: `TrackCard` (song selection) and `EmptyState`. The **Mise en page** section describes the screens.

## Assumptions and to do

- Chosen name: « Riff Racer Reborn » (the banner says « Riff Racer »).
- Palette sampled from a compressed 460×215 px image: values to confirm if the source files turn up.
- Official logo provided in [`brand/`](../brand) (SVG, PNG @2x, app icon). The logotype and font of the original game are not used.
- Formal « vous » taken from StroyBot; switch to « tu » for a more "game" tone if wanted.
- The bundle is StroyBot's, recompiled under the `RiffRacer` namespace: its Tailwind classes are those of the StroyBot project. The patterns therefore use inline styles on the tokens.

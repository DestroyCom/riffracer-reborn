# Logo Riff Racer Reborn — consignes pour agents

> **Not open source.** © StroyCo, all rights reserved: these files are excluded from the GPL-3.0 license of the repository. See [LICENSE.md](LICENSE.md).

Tu travailles sur **Riff Racer Reborn** (marque StroyCo). Chaque fois qu'un écran, une page, un README, une icône, une image sociale ou un document doit afficher le logo, utilise **uniquement les fichiers de ce dossier**. Ne redessine pas le logo, ne le retape pas en texte et ne le génère pas.

## Fichiers

| Fichier | Usage |
| --- | --- |
| `riff-racer-reborn-logo-dark.svg` | Logo horizontal (monogramme + nom) **sur fond sombre**. C'est la version par défaut : header, écran titre, site, README. |
| `riff-racer-reborn-logo-light.svg` | Logo horizontal **sur fond clair** (menus en thème clair, documents imprimés). |
| `riff-racer-reborn-logo-vertical-dark.svg` / `-light.svg` | Version empilée, pour les formats carrés ou étroits (écran de chargement, carte, splash). |
| `riff-racer-reborn-monogram-dark.svg` / `-light.svg` | Monogramme seul : favicon, avatar, petites tailles, coin d'interface. |
| `riff-racer-reborn-app-icon.svg` + `-1024.png` | Icône d'app : monogramme sur fond nuit `#14000C`, carré. |
| `*@2x.png` | Versions PNG transparentes, pour les cas où le SVG n'est pas accepté. |

Les SVG ont le texte **vectorisé** : aucune police à charger pour afficher le logo.

## Anatomie

- **Monogramme** : un « S » en deux pièces. Pièce du haut magenta, pièce du bas cyan.
- **Nom** : « Riff Racer Reborn » en **Satoshi Bold**, casse normale (R, R et R majuscules seulement), espacement des lettres normal. « Riff Racer » dans la couleur du texte, « Reborn » en cyan.

## Couleurs

| | Fond sombre | Fond clair |
| --- | --- | --- |
| Pièce du haut | `#FF3DFF` (riff-magenta) | `#A200A2` |
| Pièce du bas + « Reborn » | `#32CDD5` (riff-cyan) | `#0B7C84` |
| « Riff Racer » | `#FFF0FC` | `#200014` |
| Fond conseillé | `#14000C` (riff-night) | `#FFF7FD` |

## Règles

1. Choisis la version selon le fond : `-dark` sur fond sombre, `-light` sur fond clair. Le thème sombre est le thème par défaut du jeu.
2. Ne change pas les couleurs, ne déforme pas le logo (garde ses proportions : `height` fixe, `width: auto`), ne le fais pas pivoter, n'ajoute pas de contour, d'ombre portée ni de dégradé.
3. Ne recompose pas : ne change pas l'ordre monogramme / nom, l'écart entre eux, ni la police du nom. Pour une autre disposition, utilise la version verticale ou le monogramme seul.
4. Laisse un espace libre autour du logo d'au moins la moitié de la largeur du monogramme.
5. Tailles minimales : logo horizontal 120 px de large, monogramme 16 px de haut (favicon). En dessous de 200 px de large, préfère le monogramme seul.
6. Halo néon (optionnel, fond sombre uniquement, un seul élément lumineux par écran) : `filter: drop-shadow(0 0 24px rgb(255 61 255 / 0.45));` sur le logo. Jamais sur fond clair.
7. Texte alternatif : `alt="Riff Racer Reborn"`. Si le logo est purement décoratif à côté du nom écrit, `alt=""`.
8. Pour écrire le nom du jeu en texte courant, écris « Riff Racer Reborn » ; n'utilise pas le logo à la place d'un mot dans une phrase.

## Exemples

```html
<!-- Header (fond sombre) -->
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

Place les fichiers dans un dossier `brand/` du projet (par exemple `public/brand/` pour une app web) et référence-les depuis là. Si un fichier manque, demande-le au lieu de le recréer.

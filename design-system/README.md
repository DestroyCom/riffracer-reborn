Riff Racer Reborn est la refonte de **Riff Racer** (le jeu de course où la piste est générée à partir de votre musique) sous la marque **StroyCo**. Ce design system garde la **structure Stroy** — shadcn/ui, Satoshi, échelles Tailwind, ton et règles de StroyBot / StroyGetter — et la recolore avec la **palette néon de la key art d'origine** : magenta et cyan du « R », rose et cramoisi de la piste, orange des flammes, sur une nuit prune. Le **logo officiel** du projet est dans [`brand/`](../brand) : lisez son [README](../brand/README.md) avant de l'afficher.

## D'où vient quoi

| Repris de | Quoi |
| --- | --- |
| **StroyBot** | Le bundle de composants shadcn/ui (Radix + Tailwind v4, React 19), les rayons, ombres, espacements, la police Satoshi, la paire de thèmes `dark` (défaut) / `light`. |
| **StroyGetter** | L'anatomie « carte résultat » (vignette à gauche, infos à droite, action en bas), les métadonnées en italique, la bordure pointillée comme signal d'emplacement vide, la sobriété (pas de glassmorphism, pas d'illustration décorative dans l'UI). |
| **Riff Racer (key art)** | Toute la couleur : chaque `riff-*` est échantillonné au pixel sur la bannière fournie. Rien d'autre : projet non officiel, ni le monogramme « R », ni le logotype, ni l'accroche du jeu d'origine ne sont repris. |
| **Riff Racer Reborn (`brand/`)** | Le logo officiel : monogramme « S » en deux pièces (magenta en haut, cyan en bas) et le nom en Satoshi Bold, « Reborn » en cyan. Versions horizontale, verticale et monogramme seul, chacune en `-dark` et `-light`. |

## Bibliothèque de composants

- **shadcn/ui, rien d'autre.** Les 24 composants du bundle sont ceux de StroyBot, exposés sous `window.RiffRacer`. Dans le code du jeu : `npx shadcn@latest add <composant>` puis coller les variables de `tokens.css`.
- **Pourquoi pas autre chose** : shadcn est déjà le standard Stroy (StroyBot, StroyGetter), les composants sont copiés dans le repo (donc modifiables pour un look « jeu »), et tout passe par des variables CSS — exactement ce qu'il faut pour recolorer. Il dépend de React : l'UI du jeu (menus, bibliothèque, résultats) se fait en React, le rendu 3D de la course reste à part (canvas / moteur).
- Composants maison StroyBot inclus dans le bundle : `ColorPicker`, `DateTimePicker`, `Sortable`. Variantes héritées sans objet ici : `Button variant="twitch" | "discord"` (pas de couleur, ne pas utiliser).

## Ton et contenu

- **Français**, **vouvoiement** dans l'interface comme sur StroyBot (« Choisissez votre morceau », « Importez vos fichiers audio »).
- Libellés de boutons à l'**infinitif**, courts : « Lancer la course », « Rejouer », « Importer des fichiers audio ».
- Casse de phrase partout, nom du jeu compris : « Riff Racer Reborn », jamais en capitales. Là où le nom fait office de titre (header, écran titre), c'est le logo qui s'affiche, pas du texte. Les styles `display` et `tagline` restent pour les titres et surtitres d'écran.
- **Pas d'emoji** dans l'interface (règle StroyGetter). Les icônes lucide font le travail.
- Nombres à la française : `1 248 530` points, `4:12.08`, `128 BPM`. Scores et temps toujours en chiffres tabulaires (`tabular-nums`).
- Ton : direct, un peu joueur, jamais hype (« Nouveau record », pas « INCROYABLE !!! »).

## Couleurs

- **Sombre par défaut.** Le jeu est nocturne ; concevez en `dark`, vérifiez ensuite en `light` (menus hors jeu, site).
- **`primary` = magenta du logo** (`riff-magenta` #FF3DFF, pièce du haut du monogramme) en sombre ; en clair, magenta assombri #A200A2 (le magenta pur ne fait que 2,85:1 sur blanc). Passez toujours par `primary`, jamais par la valeur en dur.
- **`ring` = cyan du logo** (`riff-cyan`, pièce du bas et « Reborn »). Magenta pour l'action, cyan pour le focus et la vitesse : les deux encres du logo, chacune avec un rôle.
- Surfaces : `background` (nuit prune `riff-night`) < `card` / `popover` (#200014) < `secondary` / `accent` (`riff-plum`). Contrairement à StroyBot, la carte est un cran plus claire que le fond.
- `riff-pink`, `riff-crimson`, `riff-teal` sont **décoratifs** (illustrations, cover, graphiques). `riff-orange` sert aussi de `warning` en sombre.
- `destructive` est un rouge rosé distinct du rose néon : une erreur ne doit jamais ressembler à la piste.
- **Pas de dégradés** (règle Stroy) : la key art en a, l'interface non. L'énergie néon passe par les **halos** `glow-magenta` / `glow-cyan`, à raison d'**un élément lumineux par écran** (le CTA principal, le morceau sélectionné, ou le logo s'il porte son halo néon).
- Contrastes vérifiés : texte ≥ 6,6:1 partout (`foreground`, `muted-foreground`) ; `input` ≥ 3:1 ; `primary` 7,1:1 sur la nuit. Point faible assumé : blanc sur `destructive` 4,2:1 en sombre (OK pour le libellé des boutons).

## Typographie

- **Satoshi** seule (fichiers locaux, 300 à 900 + italiques), comme StroyBot et StroyGetter.
- `display` (**Satoshi Black en capitales, approche 0,12em**) sert aux titres d'écran. Il ne sert jamais à écrire le nom du jeu : le nom s'affiche avec le logo, dont le texte est déjà vectorisé (aucune police à charger).
- Interface : `body` (14/20) et `caption` (12/16), labels en `font-medium`. Titres d'écran en `h1` bold.
- `score` (48px Black) pour les chiffres de fin de course. Métadonnées (artiste, album) en `caption` **italique**, héritage StroyGetter.

## Espacements, rayons, ombres

- Échelle Tailwind (pas de 4px) : `space-2` icône + texte, `space-4` popovers, `space-6` intérieur des cartes.
- Rayons StroyBot : `radius-md` (6px) contrôles, `radius-xl` (12px) cartes, `radius-full` avatars et switchs.
- Ombres Tailwind légères + les deux halos néon.

## États et interaction

- Focus : anneau `ring` (cyan) 3px à 50 %, sur tous les contrôles.
- Sélection : bordure `primary` + `glow-magenta` (TrackCard).
- Erreur : `aria-invalid` → bordure `destructive`. Désactivé : `opacity-50`.
- Chargement / analyse audio : `Progress` (piste `secondary`, remplissage `primary`) ; spinner lucide `LoaderCircle` en `text-primary`.
- Animations : celles de shadcn (fade + zoom 95 %) pour l'UI ; le mouvement spectaculaire est réservé à la course elle-même.

## Iconographie

- **lucide-react** uniquement, trait 2px, `size-4` dans les boutons, 24px ailleurs. Pas d'icônes pleines, pas d'emoji.

## Logo

Les fichiers et les règles sont dans [`brand/`](../brand) ([README](../brand/README.md)). En bref :

- Uniquement ces fichiers : ne pas redessiner le logo, ne pas le retaper en texte, ne pas le générer.
- Fond sombre → `-dark` (par défaut), fond clair → `-light`. Horizontal par défaut ; vertical pour les formats carrés ou étroits ; monogramme seul pour les favicons, avatars et tout ce qui fait moins de 200 px de large ; icône d'app : `riff-racer-reborn-app-icon`.
- Ni recoloration, ni déformation (hauteur fixe, largeur auto), ni rotation, ni contour, ombre ou dégradé ; monogramme et nom ne se recomposent pas.
- Espace libre autour : au moins la moitié de la largeur du monogramme.
- Halo néon facultatif, sur fond sombre seulement, et il compte comme l'élément lumineux de l'écran : `filter: drop-shadow(0 0 24px rgb(255 61 255 / 0.45))`.
- `alt="Riff Racer Reborn"`.
- Le groupe **Logos** contient une capture du « R » du jeu d'origine : référence de couleur seulement, jamais affichée.

## Composants

Les 24 composants shadcn/ui du bundle (groupes Actions, Forms, Display, Layout, Overlays, Data) plus deux **Patterns** composés à la main : `TrackCard` (sélection du morceau) et `EmptyState`. La section **Mise en page** décrit les écrans.

## Hypothèses et reste à faire

- Nom retenu : « Riff Racer Reborn » (la bannière dit « Riff Racer »).
- Palette échantillonnée sur une image de 460×215 px compressée : valeurs à confirmer si vous avez les fichiers sources.
- Logo officiel fourni dans [`brand/`](../brand) (SVG, PNG @2x, icône d'app). Le logotype et la police du jeu d'origine ne sont pas utilisés.
- Vouvoiement repris de StroyBot ; à basculer en tutoiement si vous voulez un ton plus « jeu ».
- Le bundle est celui de StroyBot recompilé sous l'espace de noms `RiffRacer` : ses classes Tailwind sont celles du projet StroyBot. Les patterns utilisent donc des styles en ligne sur les tokens.

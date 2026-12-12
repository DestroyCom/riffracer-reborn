Riff Racer Reborn est la refonte de **Riff Racer** (le jeu de course où la piste est générée à partir de votre musique) sous la marque **StroyCo**. Ce design system garde la **structure Stroy** — shadcn/ui, Satoshi, échelles Tailwind, ton et règles de StroyBot / StroyGetter — et la recolore avec la **palette néon de la key art d'origine** : magenta et cyan du « R », rose et cramoisi de la piste, orange des flammes, sur une nuit prune.

## D'où vient quoi

| Repris de | Quoi |
| --- | --- |
| **StroyBot** | Le bundle de composants shadcn/ui (Radix + Tailwind v4, React 19), les rayons, ombres, espacements, la police Satoshi, la paire de thèmes `dark` (défaut) / `light`. |
| **StroyGetter** | L'anatomie « carte résultat » (vignette à gauche, infos à droite, action en bas), les métadonnées en italique, la bordure pointillée comme signal d'emplacement vide, la sobriété (pas de glassmorphism, pas d'illustration décorative dans l'UI). |
| **Riff Racer (key art)** | Toute la couleur : chaque `riff-*` est échantillonné au pixel sur la bannière fournie. Le monogramme « R » (deux chevrons + R), le logotype en capitales très espacées, l'accroche « RACE YOUR MUSIC ». |

## Bibliothèque de composants

- **shadcn/ui, rien d'autre.** Les 24 composants du bundle sont ceux de StroyBot, exposés sous `window.RiffRacer`. Dans le code du jeu : `npx shadcn@latest add <composant>` puis coller les variables de `tokens.css`.
- **Pourquoi pas autre chose** : shadcn est déjà le standard Stroy (StroyBot, StroyGetter), les composants sont copiés dans le repo (donc modifiables pour un look « jeu »), et tout passe par des variables CSS — exactement ce qu'il faut pour recolorer. Il dépend de React : l'UI du jeu (menus, bibliothèque, résultats) se fait en React, le rendu 3D de la course reste à part (canvas / moteur).
- Composants maison StroyBot inclus dans le bundle : `ColorPicker`, `DateTimePicker`, `Sortable`. Variantes héritées sans objet ici : `Button variant="twitch" | "discord"` (pas de couleur, ne pas utiliser).

## Ton et contenu

- **Français**, **vouvoiement** dans l'interface comme sur StroyBot (« Choisissez votre morceau », « Importez vos fichiers audio »).
- Libellés de boutons à l'**infinitif**, courts : « Lancer la course », « Rejouer », « Importer des fichiers audio ».
- Casse de phrase partout. Seuls le nom du jeu et l'accroche passent en **CAPITALES ESPACÉES** (styles `display` et `tagline`), en écho au logotype d'origine. L'accroche reste en anglais : « RACE YOUR MUSIC ».
- **Pas d'emoji** dans l'interface (règle StroyGetter). Les icônes lucide font le travail.
- Nombres à la française : `1 248 530` points, `4:12.08`, `128 BPM`. Scores et temps toujours en chiffres tabulaires (`tabular-nums`).
- Ton : direct, un peu joueur, jamais hype (« Nouveau record », pas « INCROYABLE !!! »).

## Couleurs

- **Sombre par défaut.** Le jeu est nocturne ; concevez en `dark`, vérifiez ensuite en `light` (menus hors jeu, site).
- **`primary` = magenta du « R »** (`riff-magenta` #FF3DFF) en sombre ; en clair, magenta assombri #A200A2 (le magenta pur ne fait que 2,85:1 sur blanc). Passez toujours par `primary`, jamais par la valeur en dur.
- **`ring` = cyan du « R »** (`riff-cyan`). Magenta pour l'action, cyan pour le focus et la vitesse : les deux encres du logo, chacune avec un rôle.
- Surfaces : `background` (nuit prune `riff-night`) < `card` / `popover` (#200014) < `secondary` / `accent` (`riff-plum`). Contrairement à StroyBot, la carte est un cran plus claire que le fond.
- `riff-pink`, `riff-crimson`, `riff-teal` sont **décoratifs** (illustrations, cover, graphiques). `riff-orange` sert aussi de `warning` en sombre.
- `destructive` est un rouge rosé distinct du rose néon : une erreur ne doit jamais ressembler à la piste.
- **Pas de dégradés** (règle Stroy) : la key art en a, l'interface non. L'énergie néon passe par les **halos** `glow-magenta` / `glow-cyan`, à raison d'**un élément lumineux par écran** (le CTA principal ou le morceau sélectionné).
- Contrastes vérifiés : texte ≥ 6,6:1 partout (`foreground`, `muted-foreground`) ; `input` ≥ 3:1 ; `primary` 7,1:1 sur la nuit. Point faible assumé : blanc sur `destructive` 4,2:1 en sombre (OK pour le libellé des boutons).

## Typographie

- **Satoshi** seule (fichiers locaux, 300 à 900 + italiques), comme StroyBot et StroyGetter.
- Le logotype d'origine est une police display très large qui n'est pas fournie : on l'évoque avec **Satoshi Black en capitales, approche 0,12em** (`display`). Si vous retrouvez la police d'origine, elle remplacera `display` uniquement.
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
- Le monogramme « R » est dans le groupe **Logos** sous forme de **capture basse définition** issue de la bannière : c'est une référence, pas un fichier de production. Il faut la version vectorielle d'origine (ou la retracer) avant toute mise en prod.
- Logo : deux chevrons pleins (magenta puis cyan) emboîtés dans un R magenta. Ne pas le recolorer ; il ne se pose que sur un fond sombre (`riff-night`).

## Composants

Les 24 composants shadcn/ui du bundle (groupes Actions, Forms, Display, Layout, Overlays, Data) plus deux **Patterns** composés à la main : `TrackCard` (sélection du morceau) et `EmptyState`. La section **Mise en page** décrit les écrans.

## Hypothèses et reste à faire

- Nom retenu : « Riff Racer Reborn » (la bannière dit « Riff Racer »).
- Palette échantillonnée sur une image de 460×215 px compressée : valeurs à confirmer si vous avez les fichiers sources.
- Pas de logo vectoriel ni de police du logotype : à fournir.
- Vouvoiement repris de StroyBot ; à basculer en tutoiement si vous voulez un ton plus « jeu ».
- Le bundle est celui de StroyBot recompilé sous l'espace de noms `RiffRacer` : ses classes Tailwind sont celles du projet StroyBot. Les patterns utilisent donc des styles en ligne sur les tokens.

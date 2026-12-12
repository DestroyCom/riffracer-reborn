Carte morceau : pochette, titre, artiste, métadonnées et action « Lancer la course ».

**Quand l'utiliser** : bibliothèque, sélection avant course. Reprend l'anatomie de la carte résultat de StroyGetter (vignette à gauche, infos à droite, action en bas à droite).

**Ce que fournit le consommateur** : pochette (carrée, `radius-md` ; repli : carré `secondary` + icône lucide `music`), titre (`title`, 2 lignes max), artiste (`caption` italique, comme les métadonnées StroyGetter), badges (BPM, durée, difficulté), record perso en `tabular-nums`.

**États** : par défaut bordure `border` ; survol `accent` ; **sélectionné** bordure `primary` + `glow-magenta` (un seul morceau à la fois) ; en analyse : Progress à la place des badges.

Pattern composé à la main (pas un export du bundle) à partir de Card, Badge, Button.

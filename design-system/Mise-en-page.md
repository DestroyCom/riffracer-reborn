# Mise en page

- **Écran titre** : fond `background` (nuit), monogramme à gauche, « RIFF RACER » en `display` + « RACE YOUR MUSIC » en `tagline` (`muted-foreground`), un seul bouton `lg` « Jouer » avec `glow-magenta`, liens secondaires en `ghost` (Bibliothèque, Options, Quitter).
- **Bibliothèque** : `h1` + barre (Input de recherche, Select de tri, Button outline « Importer »), puis grille de `TrackCard` (1 colonne mobile, 2 dès `md`). Navigation `Tabs line` : Bibliothèque · Playlists · Records.
- **Sélection** : un seul morceau sélectionné à la fois (bordure `primary` + halo) ; le CTA « Lancer la course » vit dans sa carte, pas dans une barre flottante.
- **Avant la course** : Dialog ou panneau avec Select difficulté, véhicule (ColorPicker pour la couleur), Switch fantôme.
- **En course (HUD)** : hors shadcn, dessiné dans le moteur ; reprendre uniquement les tokens (`riff-magenta` score, `riff-cyan` boost, `riff-orange` combo) et Satoshi `score` en `tabular-nums`.
- **Résultats** : score en `score`, rang et temps, Badge « Nouveau record » ; `Table` du classement ; boutons « Rejouer » (default) et « Changer de morceau » (outline).
- **Vides et chargements** : `EmptyState` à bordure pointillée ; analyse audio en `Progress`.
- **Options** : `Accordion` par catégorie (Audio, Génération de piste, Contrôles), réglages en `Switch` + `Label`.
- Largeurs : contenus centrés, `max-w-5xl` pour la bibliothèque, `max-w-md` pour les dialogues et l'écran titre.

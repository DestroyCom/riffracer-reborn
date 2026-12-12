Bouton d'action shadcn/ui.

**Quand l'utiliser** : Toute action ; une seule `default` (primary) par écran — c'est elle qui peut porter `glow-magenta`.

**Ce que fournit le consommateur** : `variant` : default · secondary · outline · ghost · destructive · link ; `size` : default (h-9) · sm (h-8) · lg (h-10) · icon (size-9) ; `asChild` pour envelopper un lien.

Source : shadcn/ui, `components/ui/button.tsx` (repris tel quel du bundle StroyBot). Utilisation : `window.RiffRacer.Button`.

> Le bundle hérite de StroyBot les variantes `twitch` et `discord` : elles n'ont pas de couleur ici (tokens retirés), ne les utilisez pas. Pour le halo du CTA principal : `style={{boxShadow:'var(--glow-magenta)'}}`.
